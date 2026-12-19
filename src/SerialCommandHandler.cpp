#include "SerialCommandHandler.h"
#include "WiFiManager.h"
#include "GameStats.h"
#include "Helper/EffectsManager.h"
#include <WiFi.h>
#include <SerialForwarder.h> 
#include "Scenes/SceneMain/Weather/WeatherManager.h" 
#include "Scenes/SceneMain/Weather/Effects/BirdManager.h"
#include "SceneManager.h"
#include "Scene.h"          
#include "Scenes/SceneMain/MainScene.h" 
#include "Scenes/SceneMain/Weather/WeatherTypes.h" 
#include "Character/CharacterManager.h" 
#include "DialogBox/DialogBox.h" 
#include "System/DeepSleepController.h" 
#include <sys/time.h> 
#include "esp_heap_caps.h" 
#include <freertos/FreeRTOS.h> 
#include "DebugUtils.h" 
#include <freertos/task.h>     
#include "GlobalMappings.h" 
#include "HeapDiagnostics.h" 
#include "System/GameContext.h" 
#include "esp_wifi.h"
#include <array>
#include <algorithm>
#include <charconv>
#include <cstdlib>

extern unsigned long lastActivityTime;

#define PROMPT_STR TAMA_SHELL_PROMPT

SerialCommandHandler::SerialCommandHandler(GameContext& context)
    : _context(context)
{
}

void SerialCommandHandler::redrawPromptCallback(void* ctx, HardwareSerial& out) {
    SerialCommandHandler* self = static_cast<SerialCommandHandler*>(ctx);
    if (!self) return;
    char snapshot[COMMAND_BUF_SIZE];
    portENTER_CRITICAL(&self->_promptMux);
    const size_t len = self->_lineEditor.copySnapshot(snapshot, sizeof(snapshot));
    portEXIT_CRITICAL(&self->_promptMux);

    out.write(reinterpret_cast<const uint8_t*>(PROMPT_STR), sizeof(PROMPT_STR) - 1);
    if (len > 0) {
        out.write(reinterpret_cast<const uint8_t*>(snapshot), len);
    }
}

void SerialCommandHandler::init() {
    portENTER_CRITICAL(&_promptMux);
    _lineEditor.reset();
    portEXIT_CRITICAL(&_promptMux);
    if (_context.serialForwarder) {
        _context.serialForwarder->setPromptRedraw(&SerialCommandHandler::redrawPromptCallback, this);
        _context.serialForwarder->setPromptActive(true);
        _context.serialForwarder->writeInteractive(PROMPT_STR);
    }
}

void SerialCommandHandler::handleSerialInput() {
    char echoBuf[32];
    size_t echoLen = 0;
    auto flushEcho = [&]() {
        if (echoLen > 0 && _context.serialForwarder) {
            _context.serialForwarder->writeInteractive(reinterpret_cast<const uint8_t*>(echoBuf), echoLen);
            echoLen = 0;
        }
    };

    while (Serial.available() > 0) {
        char receivedChar = Serial.read();

        portENTER_CRITICAL(&_promptMux);
        LineEditor<COMMAND_BUF_SIZE>::Event ev = _lineEditor.feedChar(receivedChar, false);
        portEXIT_CRITICAL(&_promptMux);

        if (ev == LineEditor<COMMAND_BUF_SIZE>::Event::SUBMIT) {
            flushEcho();
            if (_context.serialForwarder) {
                _context.serialForwarder->setPromptActive(false);
                _context.serialForwarder->writeInteractive("\r\n");
            }
            char execBuf[COMMAND_BUF_SIZE];
            portENTER_CRITICAL(&_promptMux);
            const size_t execLen = _lineEditor.takeLine(execBuf, sizeof(execBuf));
            portEXIT_CRITICAL(&_promptMux);
            if (execLen > 0) {
                processSerialCommand(execBuf);
            }
            if (_context.serialForwarder) {
                _context.serialForwarder->setPromptActive(true);
                _context.serialForwarder->writeInteractive(PROMPT_STR);
            }
        } else if (ev == LineEditor<COMMAND_BUF_SIZE>::Event::BACKSPACE) {
            flushEcho();
            if (_context.serialForwarder) {
                _context.serialForwarder->writeInteractive("\b \b");
            }
        } else if (ev == LineEditor<COMMAND_BUF_SIZE>::Event::TAB) {
            flushEcho();
            handleTabCompletion();
        } else if (ev == LineEditor<COMMAND_BUF_SIZE>::Event::APPENDED) {
            echoBuf[echoLen++] = receivedChar;
            if (echoLen == sizeof(echoBuf)) {
                flushEcho();
            }
        }
    }
    flushEcho();
}

namespace {
    constexpr const char* kEffectChoices[] = {"fog", "aurora", "windy"};
    constexpr const char* kResetChoices[]  = {"tama", "settings", "all"};
    constexpr const char* kWeatherChoices[] = {
        "none", "sunny", "cloudy", "rainy", "heavy_rain",
        "snowy", "heavy_snow", "storm", "rainbow"
    };
    constexpr const char* kSicknessChoices[] = {
        "none", "cold", "hot", "diarrhea", "vomit", "headache"
    };
    constexpr const char* kPrequelStageChoices[] = {
        "NONE", "LANGUAGE_SELECTED", "STAGE_1_AWAKENING_COMPLETE",
        "STAGE_2_CONGLOMERATE_COMPLETE", "STAGE_3_JOURNEY_COMPLETE",
        "STAGE_4_SHELLWEAVE_COMPLETE", "PREQUEL_FINISHED"
    };

    constexpr int32_t MAX_FORCE_SLEEP_MIN = static_cast<int32_t>(DeepSleepController::MAX_SLEEP_DURATION_SECONDS / 60u);

    constexpr SerialCommandHandler::ArgSpec kArgsAddEffect[] = {
        {"effect", SerialCommandHandler::ArgType::ENUM, false, kEffectChoices, std::size(kEffectChoices)}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsAddPoints[] = {
        {"amount", SerialCommandHandler::ArgType::INT, false, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 1, 1000000}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsDebugFeature[] = {
        {"feature", SerialCommandHandler::ArgType::DYNAMIC, false, nullptr, 0, SerialCommandHandler::DynamicSource::DEBUG_FLAGS}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsDialogShow[] = {
        {"message", SerialCommandHandler::ArgType::STRING, false}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsDialogTemp[] = {
        {"duration_ms", SerialCommandHandler::ArgType::INT, false, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 100, 60000},
        {"message",     SerialCommandHandler::ArgType::STRING, false}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsForceSleep[] = {
        {"mins", SerialCommandHandler::ArgType::INT, true, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 1, MAX_FORCE_SLEEP_MIN}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsHeapDiag[] = {
        {"label", SerialCommandHandler::ArgType::STRING, true}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsReset[] = {
        {"target", SerialCommandHandler::ArgType::ENUM, false, kResetChoices, std::size(kResetChoices)}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetBgSeed[] = {
        {"seed", SerialCommandHandler::ArgType::INT, false, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 1, 2147483647}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetFatigue[] = {
        {"value", SerialCommandHandler::ArgType::INT, false, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 0, GameStats::STAT_MAX_GENERAL}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetPrequelStage[] = {
        {"stage", SerialCommandHandler::ArgType::ENUM, false, kPrequelStageChoices, std::size(kPrequelStageChoices)}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetScene[] = {
        {"scene", SerialCommandHandler::ArgType::DYNAMIC, false, nullptr, 0, SerialCommandHandler::DynamicSource::SCENES}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetSickness[] = {
        {"type",  SerialCommandHandler::ArgType::ENUM, false, kSicknessChoices, std::size(kSicknessChoices)},
        {"hours", SerialCommandHandler::ArgType::INT,  true,  nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 1, 168}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetWeather[] = {
        {"type", SerialCommandHandler::ArgType::ENUM, false, kWeatherChoices, std::size(kWeatherChoices)},
        {"mins", SerialCommandHandler::ArgType::INT,  true,  nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 1, 1440}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetWifiPwd[] = {
        {"password", SerialCommandHandler::ArgType::STRING, false}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetWifiSsid[] = {
        {"ssid", SerialCommandHandler::ArgType::STRING, false}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSetWind[] = {
        // Scaled by 100 => -2.00 .. +2.00
        {"factor", SerialCommandHandler::ArgType::FLOAT, false, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, -200, 200}
    };
    constexpr SerialCommandHandler::ArgSpec kArgsSpawnBirds[] = {
        {"count", SerialCommandHandler::ArgType::INT, true, nullptr, 0, SerialCommandHandler::DynamicSource::NONE, 1, BirdManager::MAX_BIRDS}
    };

    void writeJsonEscaped(Print& out, std::string_view s) {
        static constexpr char HEX_DIGITS[] = "0123456789abcdef";
        for (unsigned char c : s) {
            switch (c) {
                case '"':  out.print("\\\""); break;
                case '\\': out.print("\\\\"); break;
                case '\b': out.print("\\b");  break;
                case '\f': out.print("\\f");  break;
                case '\n': out.print("\\n");  break;
                case '\r': out.print("\\r");  break;
                case '\t': out.print("\\t");  break;
                default:
                    if (c < 0x20) {
                        char esc[7] = {'\\', 'u', '0', '0', HEX_DIGITS[(c >> 4) & 0x0F], HEX_DIGITS[c & 0x0F], '\0'};
                        out.print(esc);
                    } else {
                        out.write(c);
                    }
                    break;
            }
        }
    }

    void writeScaledFloat2(Print& out, int32_t scaled) {
        if (scaled < 0) {
            out.write('-');
            scaled = -scaled;
        }
        out.print(scaled / 100);
        int32_t frac = scaled % 100;
        if (frac != 0) {
            out.write('.');
            if (frac < 10) out.write('0');
            out.print(frac);
        }
    }

    size_t commonPrefixLenCI(std::string_view a, std::string_view b) {
        size_t n = std::min(a.size(), b.size());
        size_t i = 0;
        while (i < n && std::tolower(static_cast<unsigned char>(a[i])) ==
                        std::tolower(static_cast<unsigned char>(b[i]))) {
            ++i;
        }
        return i;
    }

    bool startsWithCI(std::string_view text, std::string_view prefix) {
        if (prefix.size() > text.size()) return false;
        return GameMath::iequals(text.substr(0, prefix.size()), prefix);
    }
}

const SerialCommandHandler::CmdEntry (&SerialCommandHandler::commandTable())[SerialCommandHandler::NUM_COMMANDS] {
    static constexpr CmdEntry kCommandList[NUM_COMMANDS] = {
        {"add_effect",        &SerialCommandHandler::handleAddEffect,        kArgsAddEffect,        std::size(kArgsAddEffect)},
        {"add_points",        &SerialCommandHandler::handleAddPoints,        kArgsAddPoints,        std::size(kArgsAddPoints)},
        {"anim_fly",          &SerialCommandHandler::handleAnimFly,          nullptr,               0},
        {"anim_lean",         &SerialCommandHandler::handleAnimLean,         nullptr,               0},
        {"anim_path",         &SerialCommandHandler::handleAnimPath,         nullptr,               0},
        {"anim_snooze",       &SerialCommandHandler::handleAnimSnooze,       nullptr,               0},
        {"debug_disable",     &SerialCommandHandler::handleDebugDisable,     kArgsDebugFeature,     std::size(kArgsDebugFeature)},
        {"debug_disable_all", &SerialCommandHandler::handleDebugDisableAll,  nullptr,               0},
        {"debug_enable",      &SerialCommandHandler::handleDebugEnable,      kArgsDebugFeature,     std::size(kArgsDebugFeature)},
        {"debug_enable_all",  &SerialCommandHandler::handleDebugEnableAll,   nullptr,               0},
        {"debug_status",      &SerialCommandHandler::handleDebugStatus,      nullptr,               0},
        {"dialog_show",       &SerialCommandHandler::handleDialogShow,       kArgsDialogShow,       std::size(kArgsDialogShow)},
        {"dialog_temp",       &SerialCommandHandler::handleDialogTemp,       kArgsDialogTemp,       std::size(kArgsDialogTemp)},
        {"force_sleep",       &SerialCommandHandler::handleForceSleep,       kArgsForceSleep,       std::size(kArgsForceSleep)},
        {"get_stats",         &SerialCommandHandler::handleGetStats,         nullptr,               0},
        {"get_system_info",   &SerialCommandHandler::handleGetSystemInfo,    nullptr,               0},
        {"get_weather",       &SerialCommandHandler::handleGetWeather,       nullptr,               0},
        {"heap_diag",         &SerialCommandHandler::handleHeapDiag,         kArgsHeapDiag,         std::size(kArgsHeapDiag)},
        {"help",              &SerialCommandHandler::handleHelp,             nullptr,               0},
        {"list_scenes",       &SerialCommandHandler::handleListScenes,       nullptr,               0},
        {"reboot",            &SerialCommandHandler::handleReboot,           nullptr,               0},
        {"reset",             &SerialCommandHandler::handleReset,            kArgsReset,            std::size(kArgsReset)},
        {"save_wifi",         &SerialCommandHandler::handleSaveWifi,         nullptr,               0},
        {"set_bg_seed",       &SerialCommandHandler::handleSetBgSeed,        kArgsSetBgSeed,        std::size(kArgsSetBgSeed)},
        {"set_fatigue",       &SerialCommandHandler::handleSetFatigue,       kArgsSetFatigue,       std::size(kArgsSetFatigue)},
        {"set_prequel_stage", &SerialCommandHandler::handleSetPrequelStage,  kArgsSetPrequelStage,  std::size(kArgsSetPrequelStage)},
        {"set_scene",         &SerialCommandHandler::handleSetScene,         kArgsSetScene,         std::size(kArgsSetScene)},
        {"set_sickness",      &SerialCommandHandler::handleSetSickness,      kArgsSetSickness,      std::size(kArgsSetSickness)},
        {"set_weather",       &SerialCommandHandler::handleSetWeather,       kArgsSetWeather,       std::size(kArgsSetWeather)},
        {"set_wifi_pwd",      &SerialCommandHandler::handleSetWifiPwd,       kArgsSetWifiPwd,       std::size(kArgsSetWifiPwd)},
        {"set_wifi_ssid",     &SerialCommandHandler::handleSetWifiSsid,      kArgsSetWifiSsid,      std::size(kArgsSetWifiSsid)},
        {"set_wind",          &SerialCommandHandler::handleSetWind,          kArgsSetWind,          std::size(kArgsSetWind)},
        {"spawn_birds",       &SerialCommandHandler::handleSpawnBirds,       kArgsSpawnBirds,       std::size(kArgsSpawnBirds)},
        {"toggle_time",       &SerialCommandHandler::handleToggleTime,       nullptr,               0},
        {"toggle_wifi_ps",    &SerialCommandHandler::handleToggleWifiPs,     nullptr,               0},
        {"trigger_star",      &SerialCommandHandler::handleTriggerStar,      nullptr,               0}
    };
    static_assert([]() constexpr {
        for (size_t i = 1; i < NUM_COMMANDS; ++i) {
            if (!(std::string_view(kCommandList[i - 1].name) < std::string_view(kCommandList[i].name))) {
                return false;
            }
        }
        return true;
    }(), "kCommandList must remain sorted for std::lower_bound");
    return kCommandList;
}

const SerialCommandHandler::CmdEntry* SerialCommandHandler::findCommand(std::string_view name) {
    char cmdBuf[32];
    if (name.empty() || name.size() >= sizeof(cmdBuf)) return nullptr;
    for (size_t i = 0; i < name.size(); ++i) {
        cmdBuf[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    }
    cmdBuf[name.size()] = '\0';

    const auto& commandList = commandTable();
    auto it = std::lower_bound(commandList, commandList + NUM_COMMANDS, cmdBuf, [](const CmdEntry& entry, const char* key) {
        return strcmp(entry.name, key) < 0;
    });
    if (it != commandList + NUM_COMMANDS && strcmp(it->name, cmdBuf) == 0) {
        return it;
    }
    return nullptr;
}

const SerialCommandHandler::ArgSpec* SerialCommandHandler::findCommandArg(std::string_view cmdName, size_t argIndex) {
    const CmdEntry* entry = findCommand(cmdName);
    if (!entry || argIndex >= entry->argCount) return nullptr;
    return &entry->args[argIndex];
}

void SerialCommandHandler::writeSchemaJson(Print& out, const GameContext& ctx) {
    out.print("{\"cmds\":{");
    const auto& table = commandTable();
    for (size_t i = 0; i < NUM_COMMANDS; ++i) {
        if (i > 0) out.write(',');
        out.write('"');
        writeJsonEscaped(out, table[i].name);
        out.print("\":[");
        for (size_t a = 0; a < table[i].argCount; ++a) {
            if (a > 0) out.write(',');
            const ArgSpec& spec = table[i].args[a];
            out.print("{\"n\":\"");
            writeJsonEscaped(out, spec.name);
            out.print("\",\"t\":\"");
            switch (spec.type) {
                case ArgType::INT:     out.print("int"); break;
                case ArgType::FLOAT:   out.print("float"); break;
                case ArgType::STRING:  out.print("str"); break;
                case ArgType::ENUM:    out.print("enum"); break;
                case ArgType::DYNAMIC: out.print("dyn"); break;
            }
            out.write('"');
            if (spec.optional) out.print(",\"opt\":1");
            if (spec.type == ArgType::INT) {
                out.print(",\"min\":");
                out.print(spec.minVal);
                out.print(",\"max\":");
                out.print(spec.maxVal);
            } else if (spec.type == ArgType::FLOAT) {
                out.print(",\"min\":");
                writeScaledFloat2(out, spec.minVal);
                out.print(",\"max\":");
                writeScaledFloat2(out, spec.maxVal);
            } else if (spec.type == ArgType::ENUM && spec.choices && spec.choiceCount > 0) {
                out.print(",\"v\":[");
                for (size_t c = 0; c < spec.choiceCount; ++c) {
                    if (c > 0) out.write(',');
                    out.write('"');
                    writeJsonEscaped(out, spec.choices[c]);
                    out.write('"');
                }
                out.write(']');
            } else if (spec.type == ArgType::DYNAMIC) {
                out.print(",\"src\":\"");
                if (spec.dynamicSource == DynamicSource::SCENES) out.print("scenes");
                else if (spec.dynamicSource == DynamicSource::DEBUG_FLAGS) out.print("debug_flags");
                out.write('"');
            }
            out.write('}');
        }
        out.write(']');
    }
    out.print("},\"dyn\":{\"scenes\":[");
    if (ctx.sceneManager) {
        std::vector<const char*> scenes = ctx.sceneManager->getRegisteredSceneNames();
        for (size_t i = 0; i < scenes.size(); ++i) {
            if (!scenes[i]) continue;
            if (i > 0) out.write(',');
            out.write('"');
            writeJsonEscaped(out, scenes[i]);
            out.write('"');
        }
    }
    out.print("],\"debug_flags\":[");
    const size_t flagCount = getDebugFeatureCount();
    bool firstFlag = true;
    for (size_t i = 0; i < flagCount; ++i) {
        const char* name = getDebugFeatureName(i);
        if (!name) continue;
        if (!firstFlag) out.write(',');
        firstFlag = false;
        out.write('"');
        writeJsonEscaped(out, name);
        out.write('"');
    }
    out.print("]}}");
}

void SerialCommandHandler::redrawPromptLine() {
    if (!_context.serialForwarder) return;
    char snapshot[COMMAND_BUF_SIZE];
    portENTER_CRITICAL(&_promptMux);
    const size_t len = _lineEditor.copySnapshot(snapshot, sizeof(snapshot));
    portEXIT_CRITICAL(&_promptMux);

    _context.serialForwarder->writeInteractive("\r\x1b[2K");
    _context.serialForwarder->writeInteractive(PROMPT_STR);
    if (len > 0) {
        _context.serialForwarder->writeInteractive(reinterpret_cast<const uint8_t*>(snapshot), len);
    }
}

void SerialCommandHandler::handleTabCompletion() {
    if (!_context.serialForwarder) return;

    char snapshot[COMMAND_BUF_SIZE];
    portENTER_CRITICAL(&_promptMux);
    const size_t rawLen = _lineEditor.copySnapshot(snapshot, sizeof(snapshot));
    portEXIT_CRITICAL(&_promptMux);

    std::string_view line(snapshot, rawLen);
    // Strip leading whitespace
    size_t lead = line.find_first_not_of(' ');
    if (lead == std::string_view::npos) lead = line.size();
    std::string_view stripped = line.substr(lead);

    // Split into token count and current partial token
    const size_t firstSpace = stripped.find(' ');

    auto applyReplacement = [&](const char* newBuf, size_t newLen) {
        portENTER_CRITICAL(&_promptMux);
        _lineEditor.replaceLine(newBuf, newLen);
        portEXIT_CRITICAL(&_promptMux);
        redrawPromptLine();
    };

    auto printMatchesAndRedraw = [&](const char* const* matches, size_t matchCount) {
        _context.serialForwarder->writeInteractive("\r\n");
        for (size_t i = 0; i < matchCount; ++i) {
            _context.serialForwarder->writeInteractive("  ");
            _context.serialForwarder->writeInteractive(matches[i]);
        }
        _context.serialForwarder->writeInteractive("\r\n");
        redrawPromptLine();
    };

    auto computeLcp = [](const char* const* matches, size_t matchCount) -> size_t {
        if (matchCount == 0) return 0;
        size_t lcp = strlen(matches[0]);
        for (size_t i = 1; i < matchCount; ++i) {
            lcp = std::min(lcp, commonPrefixLenCI(std::string_view(matches[0], lcp), matches[i]));
        }
        return lcp;
    };

    // --- Token 0: command name completion ---
    if (firstSpace == std::string_view::npos) {
        const char* matches[NUM_COMMANDS];
        size_t matchCount = 0;
        const auto& table = commandTable();
        for (size_t i = 0; i < NUM_COMMANDS; ++i) {
            if (startsWithCI(table[i].name, stripped)) {
                matches[matchCount++] = table[i].name;
            }
        }
        if (matchCount == 0) return;

        if (matchCount == 1) {
            char buf[COMMAND_BUF_SIZE];
            const CmdEntry* entry = findCommand(matches[0]);
            size_t len = GameMath::copyStringView(matches[0], buf, sizeof(buf) - 1);
            if (entry && entry->argCount > 0 && len + 1 < sizeof(buf)) {
                buf[len++] = ' ';
                buf[len] = '\0';
            }
            applyReplacement(buf, len);
            return;
        }

        const size_t lcp = computeLcp(matches, matchCount);
        if (lcp > stripped.size()) {
            char buf[COMMAND_BUF_SIZE];
            size_t len = GameMath::copyStringView(std::string_view(matches[0], lcp), buf, sizeof(buf));
            applyReplacement(buf, len);
        } else {
            printMatchesAndRedraw(matches, matchCount);
        }
        return;
    }

    // --- Token >= 1: argument hint / value completion ---
    const std::string_view cmdTok = stripped.substr(0, firstSpace);
    const CmdEntry* entry = findCommand(cmdTok);
    if (!entry) return;

    // Count completed arguments and locate current prefix
    std::string_view rest = stripped.substr(firstSpace);
    size_t argIndex = 0;
    size_t curStart = firstSpace;
    size_t pos = 0;
    bool inTok = false;
    while (pos < rest.size()) {
        if (rest[pos] != ' ') {
            if (!inTok) {
                curStart = firstSpace + pos;
                inTok = true;
            }
        } else if (inTok) {
            ++argIndex;
            inTok = false;
        }
        ++pos;
    }
    std::string_view prefix = inTok ? stripped.substr(curStart) : std::string_view{};
    const size_t prefixOffset = lead + (inTok ? curStart : stripped.size());

    if (argIndex >= entry->argCount) {
        _context.serialForwarder->writeInteractive("\r\n  (no more arguments)\r\n");
        redrawPromptLine();
        return;
    }

    const ArgSpec& spec = entry->args[argIndex];

    // Hint for INT / FLOAT / STRING
    if (spec.type == ArgType::INT || spec.type == ArgType::FLOAT || spec.type == ArgType::STRING) {
        char hint[96];
        if (spec.type == ArgType::INT) {
            snprintf(hint, sizeof(hint), "\r\n  <%s: int [%ld..%ld]%s>\r\n",
                     spec.name, static_cast<long>(spec.minVal), static_cast<long>(spec.maxVal),
                     spec.optional ? " (opt)" : "");
        } else if (spec.type == ArgType::FLOAT) {
            snprintf(hint, sizeof(hint), "\r\n  <%s: float [%.2f..%.2f]%s>\r\n",
                     spec.name,
                     static_cast<double>(spec.minVal) / 100.0,
                     static_cast<double>(spec.maxVal) / 100.0,
                     spec.optional ? " (opt)" : "");
        } else {
            snprintf(hint, sizeof(hint), "\r\n  <%s: string%s>\r\n",
                     spec.name, spec.optional ? " (opt)" : "");
        }
        _context.serialForwarder->writeInteractive(hint);
        redrawPromptLine();
        return;
    }

    // Candidate completion for ENUM / DYNAMIC
    static constexpr size_t MAX_MATCHES = 32;
    const char* matches[MAX_MATCHES];
    size_t matchCount = 0;
    auto pushMatch = [&](const char* candidate) {
        if (candidate && matchCount < MAX_MATCHES && startsWithCI(candidate, prefix)) {
            matches[matchCount++] = candidate;
        }
    };

    if (spec.type == ArgType::ENUM && spec.choices) {
        for (size_t i = 0; i < spec.choiceCount; ++i) pushMatch(spec.choices[i]);
    } else if (spec.type == ArgType::DYNAMIC) {
        if (spec.dynamicSource == DynamicSource::SCENES && _context.sceneManager) {
            std::vector<const char*> scenes = _context.sceneManager->getRegisteredSceneNames();
            for (const char* s : scenes) pushMatch(s);
        } else if (spec.dynamicSource == DynamicSource::DEBUG_FLAGS) {
            const size_t flagCount = getDebugFeatureCount();
            for (size_t i = 0; i < flagCount; ++i) pushMatch(getDebugFeatureName(i));
        }
    }

    if (matchCount == 0) {
        char hint[64];
        snprintf(hint, sizeof(hint), "\r\n  (no match for <%s>)\r\n", spec.name);
        _context.serialForwarder->writeInteractive(hint);
        redrawPromptLine();
        return;
    }

    if (matchCount == 1) {
        char buf[COMMAND_BUF_SIZE];
        size_t keep = std::min(prefixOffset, sizeof(buf) - 1);
        memcpy(buf, snapshot, keep);
        size_t added = GameMath::copyStringView(matches[0], buf + keep, sizeof(buf) - keep);
        size_t newLen = keep + added;
        if (argIndex + 1 < entry->argCount && newLen + 1 < sizeof(buf)) {
            buf[newLen++] = ' ';
            buf[newLen] = '\0';
        }
        applyReplacement(buf, newLen);
        return;
    }

    const size_t lcp = computeLcp(matches, matchCount);
    if (lcp > prefix.size()) {
        char buf[COMMAND_BUF_SIZE];
        size_t keep = std::min(prefixOffset, sizeof(buf) - 1);
        memcpy(buf, snapshot, keep);
        size_t added = GameMath::copyStringView(std::string_view(matches[0], lcp), buf + keep, sizeof(buf) - keep);
        applyReplacement(buf, keep + added);
    } else {
        printMatchesAndRedraw(matches, matchCount);
    }
}

bool SerialCommandHandler::validateIntArg(std::string_view cmdName, size_t argIndex, int value, bool& outValid) {
    const ArgSpec* spec = findCommandArg(cmdName, argIndex);
    if (!spec || spec->type != ArgType::INT) {
        outValid = true;
        return false;
    }
    if (value < spec->minVal || value > spec->maxVal) {
        _context.serialForwarder->printf("Error: '%s' must be between %ld and %ld.\r\n",
                                         spec->name, static_cast<long>(spec->minVal), static_cast<long>(spec->maxVal));
        outValid = false;
        return true;
    }
    outValid = true;
    return true;
}

bool SerialCommandHandler::validateFloatArg(std::string_view cmdName, size_t argIndex, float value, bool& outValid) {
    const ArgSpec* spec = findCommandArg(cmdName, argIndex);
    if (!spec || spec->type != ArgType::FLOAT) {
        outValid = true;
        return false;
    }
    const float minF = static_cast<float>(spec->minVal) / 100.0f;
    const float maxF = static_cast<float>(spec->maxVal) / 100.0f;
    if (value < minF || value > maxF) {
        _context.serialForwarder->printf("Error: '%s' must be between %.2f and %.2f.\r\n",
                                         spec->name, static_cast<double>(minF), static_cast<double>(maxF));
        outValid = false;
        return true;
    }
    outValid = true;
    return true;
}

const char* SerialCommandHandler::getCommandName(size_t index) {
    if (index >= NUM_COMMANDS) return nullptr;
    return commandTable()[index].name;
}

void SerialCommandHandler::processSerialCommand(std::string_view commandLine) {
    commandLine = trim(commandLine);
    if (commandLine.empty()) return;
    
    updateLastActivityTime();

    if (!_context.gameStats) {
        _context.serialForwarder->println("Error: GameStats object not ready.");
        return;
    }

    std::string_view cmdNameView;
    std::string_view args;
    splitArgs(commandLine, cmdNameView, args);
    args = trim(args);

    if (const CmdEntry* entry = findCommand(cmdNameView)) {
        (this->*(entry->handler))(args);
    } else {
        _context.serialForwarder->println("Error: Unknown command. Enter 'help' for list.");
    }
}

// ============================================================================
// Helper Functions
// ============================================================================

bool SerialCommandHandler::iequals(std::string_view a, std::string_view b) {
    return GameMath::iequals(a, b);
}

std::string_view SerialCommandHandler::trim(std::string_view sv) {
    auto first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    auto last = sv.find_last_not_of(" \t\r\n");
    return sv.substr(first, (last - first + 1));
}

int SerialCommandHandler::svToInt(std::string_view sv) {
    sv = trim(sv);
    if (sv.empty()) return 0;
    int value = 0;
    std::from_chars(sv.data(), sv.data() + sv.size(), value);
    return value;
}

float SerialCommandHandler::svToFloat(std::string_view sv) {
    sv = trim(sv);
    if (sv.empty()) return 0.0f;
    char buf[32];
    GameMath::copyStringView(sv, buf, sizeof(buf));
    return strtof(buf, nullptr);
}

void SerialCommandHandler::splitArgs(std::string_view args, std::string_view& arg1, std::string_view& arg2) {
    size_t spIdx = args.find(' ');
    if (spIdx != std::string_view::npos) { 
        arg1 = args.substr(0, spIdx); 
        arg2 = args.substr(spIdx + 1); 
    } else { 
        arg1 = args; arg2 = ""; 
    }
}

// ============================================================================
// Command Handler Implementations
// ============================================================================

void SerialCommandHandler::handleHelp(std::string_view args) {
    printHelp();
}

void SerialCommandHandler::handleToggleTime(std::string_view args) {
    _context.gameStats->toggleTimeFreeze();
    _context.serialForwarder->printf("In-game time is now %s.\r\n", _context.gameStats->isTimeFrozen ? "FROZEN" : "RUNNING");
}

void SerialCommandHandler::handleTriggerStar(std::string_view args) {
    float timeOfDay = _context.gameStats->getTimeOfDayFraction();
    if (timeOfDay >= 0.2f && timeOfDay <= 0.8f) {
        _context.serialForwarder->println("Error: Shooting stars can only be triggered at night (timeOfDay < 0.2 or > 0.8).");
        return;
    }
    if (_context.effectsManager && _context.effectsManager->triggerShootingStar()) {
        _context.serialForwarder->println("Shooting star triggered!");
    } else {
        _context.serialForwarder->println("Error: Shooting star already active or EffectsManager missing.");
    }
}

void SerialCommandHandler::handleGetSystemInfo(std::string_view args) {
    printSystemInfo();
}

void SerialCommandHandler::handleHeapDiag(std::string_view args) {
    std::string_view label = trim(args);
    if (!label.empty()) {
        char labelBuf[32];
        GameMath::copyStringView(label, labelBuf, sizeof(labelBuf));
        _context.serialForwarder->printf("[HEAP_DIAG:%s] Free: %lu, Min Free: %lu, Largest Block: %u\r\n",
            labelBuf, static_cast<unsigned long>(esp_get_free_heap_size()),
            static_cast<unsigned long>(esp_get_minimum_free_heap_size()),
            heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
    } else {
        HeapDiagnostics::printDetailedStats();
    }
}

void SerialCommandHandler::handleSetWifiSsid(std::string_view args) {
    std::string_view ssid = trim(args);
    if (!ssid.empty()) {
        if (!_context.preferences) {
            _context.serialForwarder->println("Error: Preferences not available.");
            return;
        }
        char ssidBuf[64];
        GameMath::copyStringView(ssid, ssidBuf, sizeof(ssidBuf));
        _context.preferences->begin(PREF_WIFI_NAMESPACE, false);
        _context.preferences->putString("temp_ssid", ssidBuf);
        _context.preferences->end();
        _context.serialForwarder->printf("Temporary SSID set to: '%s'. Use 'save_wifi' to apply.\r\n", ssidBuf);
    } else {
        _context.serialForwarder->println("Error: SSID cannot be empty.");
    }
}

void SerialCommandHandler::handleSetWifiPwd(std::string_view args) {
    if (!_context.preferences) {
        _context.serialForwarder->println("Error: Preferences not available.");
        return;
    }
    std::string_view pwd = trim(args);
    char pwdBuf[64];
    GameMath::copyStringView(pwd, pwdBuf, sizeof(pwdBuf));
    _context.preferences->begin(PREF_WIFI_NAMESPACE, false);
    _context.preferences->putString("temp_pwd", pwdBuf);
    _context.preferences->end();
    _context.serialForwarder->println("Temporary Password set. Use 'save_wifi' to apply.");
}

void SerialCommandHandler::handleSaveWifi(std::string_view args) {
    if (!_context.preferences || !_context.wifiManager) {
        _context.serialForwarder->println("Error: Preferences or WiFiManager not available.");
        return;
    }
    char temp_ssid[33] = "";
    char temp_pwd[65] = "";
    _context.preferences->begin(PREF_WIFI_NAMESPACE, false);
    _context.preferences->getString("temp_ssid", temp_ssid, sizeof(temp_ssid));
    _context.preferences->getString("temp_pwd", temp_pwd, sizeof(temp_pwd));
    _context.preferences->remove("temp_ssid"); _context.preferences->remove("temp_pwd");
    _context.preferences->end();
    if (temp_ssid[0] != '\0') {
        _context.wifiManager->saveCredentials(temp_ssid, temp_pwd);
        _context.serialForwarder->println("WiFi credentials saved. Restarting WiFi connection...");
        WiFi.disconnect();
        _context.serialForwarder->println("Note: WiFi connection might require manual restart or device reboot.");
    } else {
        _context.serialForwarder->println("Error: No temporary SSID set.");
    }
}

void SerialCommandHandler::handleToggleWifiPs(std::string_view args) {
    bool currentSleepState = WiFi.getSleep();
    bool newSleepState = !currentSleepState;
    WiFi.setSleep(newSleepState);
    bool finalState = WiFi.getSleep();
    _context.serialForwarder->printf("WiFi power saving toggled. New state: %s\r\n", finalState ? "ENABLED" : "DISABLED");
}

void SerialCommandHandler::handleReset(std::string_view args) {
    std::string_view target = trim(args);
    if (iequals(target, "tama")) {
        _context.gameStats->clearPrefs();
        _context.serialForwarder->println("Tama stats reset.");
    } else if (iequals(target, "settings")) {
        if (!_context.wifiManager) { _context.serialForwarder->println("Error: WiFiManager not available."); return; }
        _context.wifiManager->clearCredentials();
        _context.serialForwarder->println("Settings reset. Restart recommended.");
    } else if (iequals(target, "all")) {
        _context.gameStats->clearPrefs();
        if (_context.wifiManager) {
            _context.wifiManager->clearCredentials();
        }
        _context.serialForwarder->println("ALL data reset. Restart recommended.");
    } else {
        _context.serialForwarder->println("Error: Invalid reset target. Use 'tama', 'settings', or 'all'.");
    }
}

void SerialCommandHandler::handleGetStats(std::string_view args) {
    char outBuf[512];
    const GameStats* gs = _context.gameStats;
    int len = snprintf(outBuf, sizeof(outBuf),
        "\r\nCurrent Game Stats:\r\n"
        "  Running Time: %lu ms\r\n"
        "  Playing Time: %lu min\r\n"
        "  Points: %lu\r\n"
        "  Age: %lu\r\n"
        "  Weight: %u\r\n"
        "  Health: %u\r\n"
        "  Happiness: %u (mod: %u)\r\n"
        "  Dirty: %u\r\n"
        "  Hunger: %u\r\n"
        "  Fatigue: %u\r\n"
        "  Sickness: %s\r\n"
        "  Sleeping: %s\r\n"
        "  Poop Count: %u\r\n"
        "  Money: %lu\r\n"
        "  Language: %d\r\n"
        "  Prequel Stage: %d\r\n",
        static_cast<unsigned long>(gs->runningTime),
        static_cast<unsigned long>(gs->playingTimeMinutes),
        static_cast<unsigned long>(gs->points),
        static_cast<unsigned long>(gs->age),
        gs->weight,
        gs->health,
        gs->happiness,
        gs->getModifiedHappiness(),
        gs->dirty,
        gs->hunger,
        gs->fatigue,
        gs->getSicknessString(),
        gs->isSleeping ? "Yes" : "No",
        gs->poopCount,
        static_cast<unsigned long>(gs->money),
        static_cast<int>(gs->selectedLanguage),
        static_cast<int>(gs->completedPrequelStage));
    if (len > 0) {
        size_t toWrite = (static_cast<size_t>(len) < sizeof(outBuf)) ? static_cast<size_t>(len) : (sizeof(outBuf) - 1);
        _context.serialForwarder->write(reinterpret_cast<const uint8_t*>(outBuf), toWrite);
    }
}

void SerialCommandHandler::handleAddPoints(std::string_view args) {
    int amount = svToInt(args);
    bool valid = false;
    validateIntArg("add_points", 0, amount, valid);
    if (!valid) return;
    _context.gameStats->addPoints(static_cast<uint32_t>(amount));
    _context.serialForwarder->printf("Added %d points. Total points: %lu, New Age: %lu\r\n",
        amount, static_cast<unsigned long>(_context.gameStats->points), static_cast<unsigned long>(_context.gameStats->age));
}

void SerialCommandHandler::handleSetBgSeed(std::string_view args) {
    int parsedSeed = svToInt(args);
    bool valid = false;
    validateIntArg("set_bg_seed", 0, parsedSeed, valid);
    if (!valid) return;
    uint32_t newSeed = static_cast<uint32_t>(parsedSeed);
    _context.gameStats->backgroundSeed = newSeed;
    _context.gameStats->save();
    _context.serialForwarder->printf("Background seed set to: %lu\r\n", static_cast<unsigned long>(newSeed));
}

void SerialCommandHandler::handleGetWeather(std::string_view args) {
    if (!_context.weatherManager) { _context.serialForwarder->println("Error: WeatherManager not ready."); return; }
    long remainingMs = (long)_context.gameStats->nextWeatherChangeTime - (long)millis(); 
    if (remainingMs < 0) remainingMs = 0;
    _context.serialForwarder->printf("Primary Weather: %s (%d)\r\n", WeatherManager::weatherTypeToString(_context.gameStats->currentWeather), (int)_context.gameStats->currentWeather);
    char effectsBuf[64];
    _context.weatherManager->getActiveEffectsString(effectsBuf, sizeof(effectsBuf));
    _context.serialForwarder->printf("Active Effects: %s\r\n", effectsBuf);
    _context.serialForwarder->printf("Next Change In: %ld ms (~%ld mins)\r\n", remainingMs, remainingMs / static_cast<long>(ONE_MINUTE_MS));
    _context.serialForwarder->printf("Intensity State: %s\r\n", WeatherManager::rainStateToString(_context.weatherManager->getRainIntensityState()));
    _context.serialForwarder->printf("Wind Factor: %.2f\r\n", static_cast<double>(_context.weatherManager->getActualWindFactor()));
    _context.serialForwarder->printf("Particle Density: %d%%\r\n", _context.weatherManager->getIntensityAdjustedDensity());
}

void SerialCommandHandler::handleSetWeather(std::string_view args) {
    if (!_context.weatherManager) { _context.serialForwarder->println("Error: WeatherManager not ready."); return; }
    std::string_view typeStr, durationStr;
    splitArgs(args, typeStr, durationStr);
    
    WeatherType newType;
    if (!stringToWeatherType(typeStr, newType)) { 
        _context.serialForwarder->println("Error: Invalid weather type."); 
    } else {
        unsigned long durationMs = 5UL * ONE_MINUTE_MS;
        if (!durationStr.empty()) {
            int durationMin = svToInt(durationStr);
            bool valid = false;
            validateIntArg("set_weather", 1, durationMin, valid);
            if (!valid) return;
            durationMs = static_cast<unsigned long>(durationMin) * ONE_MINUTE_MS;
        }
        _context.weatherManager->forceWeather(newType, durationMs);
        _context.serialForwarder->printf("Weather forced to %s for %lu ms.\r\n", WeatherManager::weatherTypeToString(newType), durationMs);
    }
}

void SerialCommandHandler::handleAddEffect(std::string_view args) {
    if (!_context.weatherManager) { _context.serialForwarder->println("Error: WeatherManager not ready."); return; }
    std::string_view effectStr = trim(args);
    char effectBuf[32];
    GameMath::copyStringView(effectStr, effectBuf, sizeof(effectBuf));
    _context.weatherManager->forceAddSecondaryEffect(effectBuf);
}

void SerialCommandHandler::handleSetWind(std::string_view args) {
    if (!_context.weatherManager) { _context.serialForwarder->println("Error: WeatherManager not ready."); return; }
    float windFactor = svToFloat(trim(args));
    bool valid = false;
    validateFloatArg("set_wind", 0, windFactor, valid);
    if (!valid) return;
    _context.weatherManager->forceWind(windFactor);
    _context.serialForwarder->printf("Wind factor transition forced to %.2f\r\n", static_cast<double>(windFactor));
}

void SerialCommandHandler::handleSpawnBirds(std::string_view args) {
    if (!_context.weatherManager) {
        _context.serialForwarder->println("Error: WeatherManager not ready.");
        return;
    }
    int count = 3;
    std::string_view trimmedArgs = trim(args);
    if (!trimmedArgs.empty()) {
        int parsedCount = svToInt(trimmedArgs);
        bool valid = false;
        validateIntArg("spawn_birds", 0, parsedCount, valid);
        if (!valid) return;
        count = parsedCount;
    }
    _context.weatherManager->forceSpawnBirds(count);
    _context.serialForwarder->printf("Spawning %d bird(s).\r\n", count);
}

void SerialCommandHandler::handleSetSickness(std::string_view args) {
    if (!_context.characterManager) { _context.serialForwarder->println("Error: CharacterManager not ready."); return; }
    std::string_view typeStr, durationStr;
    splitArgs(args, typeStr, durationStr);
    
    Sickness newSickness; 
    unsigned long durationMillis = 0;
    if (!stringToSickness(typeStr, newSickness)) { 
        _context.serialForwarder->println("Error: Invalid sickness type name."); 
    } else if (newSickness != Sickness::NONE && !_context.characterManager->isSicknessAvailable(newSickness)) {
        char typeBuf[32];
        GameMath::copyStringView(typeStr, typeBuf, sizeof(typeBuf));
        _context.serialForwarder->printf("Error: Sickness type '%s' is not available for the current character level (%lu).\r\n",
            typeBuf, static_cast<unsigned long>(_context.characterManager->getCurrentManagedLevel()));
    } else {
        if (!durationStr.empty()) {
            int durationHrs = svToInt(durationStr);
            bool valid = false;
            validateIntArg("set_sickness", 1, durationHrs, valid);
            if (!valid) return;
            durationMillis = static_cast<unsigned long>(durationHrs) * ONE_HOUR_MS;
        }
        _context.gameStats->setSickness(newSickness, durationMillis);
        _context.serialForwarder->printf("Sickness set to %s", _context.gameStats->getSicknessString());
        if (durationMillis > 0) { _context.serialForwarder->printf(" for %lu hours.", durationMillis / ONE_HOUR_MS); }
        else if (newSickness != Sickness::NONE) { _context.serialForwarder->print(" (indefinite)"); } 
        _context.serialForwarder->println();
    }
}

void SerialCommandHandler::handleSetFatigue(std::string_view args) {
    int value = svToInt(args);
    bool valid = false;
    validateIntArg("set_fatigue", 0, value, valid);
    if (!valid) return;
    _context.gameStats->setFatigue(static_cast<uint8_t>(value));
    _context.gameStats->save();
    _context.serialForwarder->printf("Fatigue set to %u\r\n", _context.gameStats->fatigue);
}

void SerialCommandHandler::handleForceSleep(std::string_view args) {
    if (!_context.deepSleepController) { 
        _context.serialForwarder->println("Error: DeepSleepController not ready for force_sleep."); 
        return; 
    }
    int forcedDurationMinutes = 0; 
    if (!args.empty()) {
        int parsed = svToInt(args);
        bool valid = false;
        validateIntArg("force_sleep", 0, parsed, valid);
        if (!valid) return;
        forcedDurationMinutes = parsed;
    }
    _context.deepSleepController->goToSleep(true, forcedDurationMinutes);
}

void SerialCommandHandler::handleAnim(std::string_view args) {
    if (!_context.sceneManager) { 
        _context.serialForwarder->println("Error: SceneManager (via context) not available."); 
        return; 
    }
    Scene* currentScene = _context.sceneManager->getCurrentScene();
    const char* currentSceneNameCStr = _context.sceneManager->getCurrentSceneName();
    std::string_view currentSceneName(currentSceneNameCStr ? currentSceneNameCStr : "");
    if (currentScene && currentSceneName == "MAIN") {
        MainScene* mainScene = static_cast<MainScene*>(currentScene);
        bool success = false;
        if (iequals(args, "snooze")) { success = mainScene->triggerSnoozeAnimation(); }
        else if (iequals(args, "lean")) { success = mainScene->triggerLeanAnimation(); }
        else if (iequals(args, "fly")) { success = mainScene->triggerPathAnimation(); }
        else { _context.serialForwarder->println("Error: Unknown animation command (use anim_snooze, anim_lean, anim_fly).\r\n"); return; }
        if (success) { _context.serialForwarder->println("Animation triggered."); }
        else { _context.serialForwarder->println("Failed to trigger animation."); }
    } else { 
        _context.serialForwarder->println("Error: MainScene not active for animation commands."); 
    }
}

void SerialCommandHandler::handleDialogShow(std::string_view args) {
    if (args.empty()) { _context.serialForwarder->println("Error: Message cannot be empty."); return; }
    if (!_context.sceneManager) { _context.serialForwarder->println("Error: SceneManager (via context) not available."); return; }
    Scene* currentScene = _context.sceneManager->getCurrentScene();
    DialogBox* dialog = nullptr;
    if (currentScene) { dialog = currentScene->getDialogBox(); }
    if (dialog) {
        _context.serialForwarder->printf("Showing permanent dialog: %.*s\r\n", static_cast<int>(args.size()), args.data());
        dialog->show(args);
    } else { 
        _context.serialForwarder->println("Error: Current scene does not support dialogs or dialog not initialized."); 
    }
}

void SerialCommandHandler::handleDialogTemp(std::string_view args) {
    size_t spaceIndex = args.find(' ');
    if (spaceIndex == std::string_view::npos) { _context.serialForwarder->println("Error: Usage: dialog_temp <duration_ms> <message>"); return; }
    int parsedDuration = svToInt(args.substr(0, spaceIndex));
    bool valid = false;
    validateIntArg("dialog_temp", 0, parsedDuration, valid);
    if (!valid) return;
    unsigned long durationMs = static_cast<unsigned long>(parsedDuration);
    std::string_view message = args.substr(spaceIndex + 1);
    if (message.empty()) { _context.serialForwarder->println("Error: Message cannot be empty."); return; }
    if (!_context.sceneManager) { _context.serialForwarder->println("Error: SceneManager (via context) not available."); return; }
    Scene* currentScene = _context.sceneManager->getCurrentScene();
    DialogBox* dialog = nullptr;
    if (currentScene) { dialog = currentScene->getDialogBox(); }
    if (dialog) {
        _context.serialForwarder->printf("Showing temporary dialog for %lu ms: %.*s\r\n", durationMs, static_cast<int>(message.size()), message.data());
        dialog->showTemporary(message, durationMs);
    } else { 
        _context.serialForwarder->println("Error: Current scene does not support dialogs or dialog not initialized."); 
    }
}

void SerialCommandHandler::handleListScenes(std::string_view args) {
    listScenes();
}

void SerialCommandHandler::handleSetScene(std::string_view args) {
    setScene(args);
}

void SerialCommandHandler::handleSetPrequelStage(std::string_view args) {
    std::string_view stageValueStr = trim(args);
    PrequelStage stage;
    if (stringToPrequelStage(stageValueStr, stage)) {
        _context.gameStats->setCompletedPrequelStage(stage);
        _context.serialForwarder->printf("Prequel stage set to: %d\r\n", (int)stage);
    } else {
        _context.serialForwarder->println("Error: Invalid prequel stage value. Use 'NONE', 'LANG_SEL', 'S1', 'S2', 'S3', 'S4', 'FINISHED' or 0-6.");
    }
}

void SerialCommandHandler::handleReboot(std::string_view args) {
    _context.serialForwarder->println("Rebooting..."); 
    Serial.flush();
    delay(100); 
    ESP.restart();
}

void SerialCommandHandler::handleDebugStatus(std::string_view args) {
    printDebugConfig(*_context.serialForwarder);
}

void SerialCommandHandler::handleDebugEnable(std::string_view args) {
    std::string_view feature = trim(args);
    if (setDebugFlag(feature, true)) { 
        _context.serialForwarder->printf("Debug enabled for feature: %.*s\r\n", static_cast<int>(feature.size()), feature.data()); 
    } else { 
        _context.serialForwarder->printf("Error: Unknown feature '%.*s'. Use debug_status to see available features.\r\n", static_cast<int>(feature.size()), feature.data()); 
    }
}

void SerialCommandHandler::handleDebugDisable(std::string_view args) {
    std::string_view feature = trim(args);
    if (setDebugFlag(feature, false)) { 
        _context.serialForwarder->printf("Debug disabled for feature: %.*s\r\n", static_cast<int>(feature.size()), feature.data()); 
    } else { 
        _context.serialForwarder->printf("Error: Unknown feature '%.*s'. Use debug_status to see available features.\r\n", static_cast<int>(feature.size()), feature.data()); 
    }
}

void SerialCommandHandler::handleDebugEnableAll(std::string_view args) {
    debugFlags = 0xFFFFFFFF;
    _context.serialForwarder->println("All debug features enabled.");
}

void SerialCommandHandler::handleDebugDisableAll(std::string_view args) {
    setDebugFlag("MASTER", false);
    _context.serialForwarder->println("All debug features disabled (master switch off).");
}

void SerialCommandHandler::printHelp() {
    _context.serialForwarder->print(
        "\r\nAvailable Commands:\r\n"
        "  help                      - Shows this help message.\r\n"
        "  get_system_info           - Displays various system metrics.\r\n"
        "  heap_diag [label]         - Shows detailed heap diagnostics (opt. label for logging).\r\n"
        "  set_wifi_ssid {ssid}      - Sets the WiFi SSID (requires save_wifi).\r\n"
        "  set_wifi_pwd {password}   - Sets the WiFi password (requires save_wifi).\r\n"
        "  save_wifi                 - Saves SSID/Password and restarts WiFi.\r\n"
        "  toggle_wifi_ps            - Toggles WiFi power saving.\r\n"
        "  toggle_time               - Toggles in-game time freeze (volatile).\r\n"
        "  trigger_star              - Triggers a shooting star (night only).\r\n"
        "  reset {tama|settings|all} - Resets Tama stats, WiFi settings, or all.\r\n"
        "  get_stats                 - Displays current game stats.\r\n"
        "  add_points {amount}       - Adds points to the tama.\r\n"
        "  set_bg_seed {number}      - Sets the procedural background seed.\r\n"
        "  get_weather               - Shows current weather composition and info.\r\n"
        "  set_weather {type} [dur]  - Sets weather (none,sunny,cloudy,rainy,storm) [opt. duration mins].\r\n"
    );
    _context.serialForwarder->print(
        "  add_effect {fog|aurora|windy} - Adds a compatible secondary weather effect.\r\n"
        "  set_wind {factor}         - Sets wind factor (e.g., -1.5, 0.8, 0.0).\r\n"
        "  spawn_birds [count]       - Spawns a number of birds (default 3).\r\n"
        "  set_sickness {type} [dur] - Sets sickness (none,cold,hot,diarrhea,headache) [opt. duration hours].\r\n"
        "  set_fatigue {0-100}       - Sets current fatigue level.\r\n"
        "  force_sleep [minutes]     - Forces deep sleep. Opt. sets virtual sleep duration.\r\n"
        "  set_prequel_stage {stage} - Sets prequel stage (NONE, LANG_SEL, S1, S2, S3, S4, FINISHED or 0-6).\r\n"
        "  dialog_show {message}     - Shows a permanent message in active scene's dialog.\r\n"
        "  dialog_temp {ms} {msg}    - Shows a temporary message in active scene's dialog.\r\n"
        "  anim_snooze               - Triggers the Snooze animation (if MainScene active).\r\n"
        "  anim_lean                 - Triggers the Lean animation (if MainScene active).\r\n"
        "  anim_fly                  - Triggers a dynamic flying animation (if MainScene active).\r\n"
        "  list_scenes               - Lists available scene names.\r\n"
        "  set_scene <name>          - Sets the current scene by its registered name.\r\n"
        "  reboot                    - Reboots the device.\r\n"
    );
    _context.serialForwarder->print(
        "\r\nDebugging Commands:\r\n"
        "  debug_status              - Shows current debug configuration.\r\n"
        "  debug_enable <feature>    - Enables debugging for a specific feature.\r\n"
        "  debug_disable <feature>   - Disables debugging for a specific feature.\r\n"
        "  debug_enable_all          - Enables all debugging features.\r\n"
        "  debug_disable_all         - Disables all debugging features.\r\n"
    );
}

void SerialCommandHandler::printSystemInfo() {
    _context.serialForwarder->println("\r\n--- System Information ---");
    _context.serialForwarder->printf("Heap Free: %lu bytes\r\n", static_cast<unsigned long>(esp_get_free_heap_size()));
    _context.serialForwarder->printf("Heap Min Free: %lu bytes\r\n", static_cast<unsigned long>(esp_get_minimum_free_heap_size()));
    _context.serialForwarder->printf("Heap Largest Free Block: %u bytes\r\n", heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
    _context.serialForwarder->printf("Serial (UART0) Baud Rate: %lu\r\n", Serial.baudRate());
    _context.serialForwarder->printf("Serial (UART0) TX Buffer Free: %d bytes\r\n", Serial.availableForWrite());
    _context.serialForwarder->printf("Current Task Name: %s\r\n", pcTaskGetName(NULL));
    _context.serialForwarder->printf("Current Task Priority: %u\r\n", (unsigned int)uxTaskPriorityGet(NULL));
    _context.serialForwarder->printf("Number of Tasks: %u\r\n", (unsigned int)uxTaskGetNumberOfTasks());
    _context.serialForwarder->print("WiFi Status: ");
    switch (WiFi.status()) {
        case WL_IDLE_STATUS: _context.serialForwarder->println("IDLE"); break;
        case WL_NO_SSID_AVAIL: _context.serialForwarder->println("No SSID Available"); break;
        case WL_SCAN_COMPLETED: _context.serialForwarder->println("Scan Completed"); break;
        case WL_CONNECTED: _context.serialForwarder->println("Connected"); break;
        case WL_CONNECT_FAILED: _context.serialForwarder->println("Connect Failed"); break;
        case WL_CONNECTION_LOST: _context.serialForwarder->println("Connection Lost"); break;
        case WL_DISCONNECTED: _context.serialForwarder->println("Disconnected"); break;
        default: _context.serialForwarder->println("Unknown"); break;
    }
    if (WiFi.status() == WL_CONNECTED) {
        wifi_config_t conf{};
        const char* ssidStr = (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK)
            ? reinterpret_cast<const char*>(conf.sta.ssid)
            : _context.wifiManager->getSSID();
        IPAddress ip = WiFi.localIP();
        _context.serialForwarder->printf("  SSID: %s\r\n", ssidStr);
        _context.serialForwarder->printf("  IP: %u.%u.%u.%u\r\n", ip[0], ip[1], ip[2], ip[3]);
        _context.serialForwarder->printf("  RSSI: %d dBm\r\n", WiFi.RSSI());
        _context.serialForwarder->printf("  Sleep: %s\r\n", WiFi.getSleep() ? "Enabled" : "Disabled");
    } else {
        _context.serialForwarder->printf("  Configured SSID: %s\r\n", _context.wifiManager->getSSID());
    }
    
    _context.serialForwarder->printf("Uptime: %lu ms\r\n", millis());
    _context.serialForwarder->printf("Last User Activity: %lu ms ago\r\n", millis() - lastActivityTime); 
    
    if (_context.sceneManager) {
        Scene* currentScene = _context.sceneManager->getCurrentScene();
        const char* currentSceneName = _context.sceneManager->getCurrentSceneName();
        if (currentScene && currentSceneName) {
             _context.serialForwarder->printf("Current Scene: %s\r\n", currentSceneName);
       } else {
            _context.serialForwarder->println("Current Scene: None (SceneManager active but no scene set)");
        }
    } else {
        _context.serialForwarder->println("Current Scene: SceneManager not available via context.");
    }
    _context.serialForwarder->println("--- End System Information ---");
}

void SerialCommandHandler::listScenes() {
    _context.serialForwarder->println("Registered Scene Names:");
    if (!_context.sceneManager) { _context.serialForwarder->println("  Error: SceneManager not available to list scenes."); return; }
    std::vector<const char*> registeredSceneNames = _context.sceneManager->getRegisteredSceneNames();
    if (registeredSceneNames.empty()) { _context.serialForwarder->println("  No scenes registered with SceneManager."); } 
    else { for (const char* name : registeredSceneNames) { _context.serialForwarder->printf("  %s\r\n", name); } }
}

void SerialCommandHandler::setScene(std::string_view sceneName) { 
    if (!_context.sceneManager) { _context.serialForwarder->println("Error: SceneManager not ready to set scene."); return; }
    
    char nameBuf[32];
    GameMath::copyStringView(sceneName, nameBuf, sizeof(nameBuf));

    if (_context.sceneManager->getFactoryByName(nameBuf)) {
        _context.sceneManager->requestSetCurrentScene(nameBuf); // Use the new method
    } else {
        _context.serialForwarder->printf("Error: No scene registered with name '%s'. Use 'list_scenes'.\r\n", nameBuf);
    }
}

template <typename TableT, typename OutT>
static bool lookupEnumValue(std::string_view s, const TableT& table, OutT& out) {
    for (const auto& entry : table) {
        if (GameMath::iequals(s, entry.name)) {
            out = entry.value;
            return true;
        }
    }
    return false;
}

bool SerialCommandHandler::stringToWeatherType(std::string_view s, WeatherType& outType) {
    struct WeatherLookup { const char* name; WeatherType value; };
    static constexpr auto weatherMap = std::to_array<WeatherLookup>({
        {"none", WeatherType::NONE}, {"sunny", WeatherType::SUNNY}, {"cloudy", WeatherType::CLOUDY},
        {"rainy", WeatherType::RAINY}, {"heavy_rain", WeatherType::HEAVY_RAIN}, {"heavyrain", WeatherType::HEAVY_RAIN},
        {"heavy", WeatherType::HEAVY_RAIN}, {"snowy", WeatherType::SNOWY}, {"heavy_snow", WeatherType::HEAVY_SNOW},
        {"heavysnow", WeatherType::HEAVY_SNOW}, {"storm", WeatherType::STORM}, {"rainbow", WeatherType::RAINBOW}
    });
    return lookupEnumValue(s, weatherMap, outType);
}

bool SerialCommandHandler::stringToSickness(std::string_view s, Sickness& outType) {
    struct SicknessLookup { const char* name; Sickness value; };
    static constexpr auto sicknessMap = std::to_array<SicknessLookup>({
        {"none", Sickness::NONE}, {"cold", Sickness::COLD}, {"hot", Sickness::HOT},
        {"diarrhea", Sickness::DIARRHEA}, {"vomit", Sickness::VOMIT}, {"headache", Sickness::HEADACHE}
    });
    return lookupEnumValue(s, sicknessMap, outType);
}

bool SerialCommandHandler::stringToPrequelStage(std::string_view s, PrequelStage& outStage) {
    struct StageLookup { const char* name; PrequelStage value; };
    static constexpr auto stageMap = std::to_array<StageLookup>({
        {"NONE", PrequelStage::NONE}, {"0", PrequelStage::NONE},
        {"LANGUAGE_SELECTED", PrequelStage::LANGUAGE_SELECTED}, {"LANG_SEL", PrequelStage::LANGUAGE_SELECTED}, {"LANG", PrequelStage::LANGUAGE_SELECTED}, {"1", PrequelStage::LANGUAGE_SELECTED},
        {"STAGE_1_AWAKENING_COMPLETE", PrequelStage::STAGE_1_AWAKENING_COMPLETE}, {"S1_AWAKENING", PrequelStage::STAGE_1_AWAKENING_COMPLETE}, {"S1", PrequelStage::STAGE_1_AWAKENING_COMPLETE}, {"2", PrequelStage::STAGE_1_AWAKENING_COMPLETE},
        {"STAGE_2_CONGLOMERATE_COMPLETE", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE}, {"S2_CONGLOMERATE", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE}, {"S2", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE}, {"3", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE},
        {"STAGE_3_JOURNEY_COMPLETE", PrequelStage::STAGE_3_JOURNEY_COMPLETE}, {"S3_JOURNEY", PrequelStage::STAGE_3_JOURNEY_COMPLETE}, {"S3", PrequelStage::STAGE_3_JOURNEY_COMPLETE}, {"4", PrequelStage::STAGE_3_JOURNEY_COMPLETE},
        {"STAGE_4_SHELLWEAVE_COMPLETE", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE}, {"S4_SHELLWEAVE", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE}, {"S4", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE}, {"5", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE},
        {"PREQUEL_FINISHED", PrequelStage::PREQUEL_FINISHED}, {"FINISHED", PrequelStage::PREQUEL_FINISHED}, {"FIN", PrequelStage::PREQUEL_FINISHED}, {"6", PrequelStage::PREQUEL_FINISHED}
    });
    return lookupEnumValue(s, stageMap, outStage);
}