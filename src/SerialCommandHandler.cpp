#include "SerialCommandHandler.h"
#include "WiFiManager.h"
#include "GameStats.h"
#include "Helper/EffectsManager.h"
#include <WiFi.h>
#include <SerialForwarder.h> 
#include "Scenes/SceneMain/Weather/WeatherManager.h" 
#include "EDGE.h"           
#include "Scene.h"          
#include "Scenes/SceneMain/MainScene.h" 
#include "Scenes/SceneMain/Weather/WeatherTypes.h" 
#include "character/CharacterManager.h" 
#include "DialogBox/DialogBox.h" 
#include "Scenes/SceneSleeping/SleepingScene.h" 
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

#define PROMPT_STR "Tama> "

SerialCommandHandler::SerialCommandHandler(GameContext& context)
    : _context(context), _commandLen(0)
{
    memset(_commandBuffer, 0, sizeof(_commandBuffer));
}

void SerialCommandHandler::redrawPromptCallback(void* ctx, HardwareSerial& out) {
    SerialCommandHandler* self = static_cast<SerialCommandHandler*>(ctx);
    if (!self) return;
    char snapshot[sizeof(self->_commandBuffer)];
    int len = 0;
    portENTER_CRITICAL(&self->_promptMux);
    len = self->_commandLen;
    if (len > 0) {
        if (len >= static_cast<int>(sizeof(snapshot))) {
            len = static_cast<int>(sizeof(snapshot)) - 1;
        }
        memcpy(snapshot, self->_commandBuffer, static_cast<size_t>(len));
    }
    snapshot[len] = '\0';
    portEXIT_CRITICAL(&self->_promptMux);

    out.write(reinterpret_cast<const uint8_t*>(PROMPT_STR), sizeof(PROMPT_STR) - 1);
    if (len > 0) {
        out.write(reinterpret_cast<const uint8_t*>(snapshot), static_cast<size_t>(len));
    }
}

void SerialCommandHandler::init() {
    portENTER_CRITICAL(&_promptMux);
    _commandLen = 0;
    _commandBuffer[0] = '\0';
    portEXIT_CRITICAL(&_promptMux);
    if (_context.serialForwarder) {
        _context.serialForwarder->setPromptRedraw(&SerialCommandHandler::redrawPromptCallback, this);
        _context.serialForwarder->setPromptActive(true);
        _context.serialForwarder->writeInteractive(PROMPT_STR);
    }
}

void SerialCommandHandler::handleSerialInput() { 
    static bool lastCharWasCR = false;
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

        // Absorb \n if it immediately follows \r (CRLF sequence)
        if (receivedChar == '\n' && lastCharWasCR) {
            lastCharWasCR = false;
            continue;
        }
        lastCharWasCR = (receivedChar == '\r');

        if (receivedChar == '\n' || receivedChar == '\r') { 
            flushEcho();
            if (_context.serialForwarder) {
                _context.serialForwarder->setPromptActive(false);
                _context.serialForwarder->writeInteractive("\r\n");
            }
            if (_commandLen > 0) {
                char execBuf[sizeof(_commandBuffer)];
                portENTER_CRITICAL(&_promptMux);
                memcpy(execBuf, _commandBuffer, sizeof(execBuf));
                _commandLen = 0;
                _commandBuffer[0] = '\0';
                portEXIT_CRITICAL(&_promptMux);
                processSerialCommand(execBuf);
            }
            if (_context.serialForwarder) {
                _context.serialForwarder->setPromptActive(true);
                _context.serialForwarder->writeInteractive(PROMPT_STR);
            }
        } else if (receivedChar == '\b' || receivedChar == 127) { 
            flushEcho();
            bool deleted = false;
            portENTER_CRITICAL(&_promptMux);
            if (_commandLen > 0) { 
                _commandLen--;
                _commandBuffer[_commandLen] = '\0';
                deleted = true;
            }
            portEXIT_CRITICAL(&_promptMux);
            if (deleted && _context.serialForwarder) {
                _context.serialForwarder->writeInteractive("\b \b");
            }
        } else if (isPrintable(receivedChar)) { 
            bool added = false;
            portENTER_CRITICAL(&_promptMux);
            if (_commandLen < (int)sizeof(_commandBuffer) - 1) { 
                _commandBuffer[_commandLen++] = receivedChar;
                _commandBuffer[_commandLen] = '\0';
                added = true;
            }
            portEXIT_CRITICAL(&_promptMux);
            if (added) {
                echoBuf[echoLen++] = receivedChar;
                if (echoLen == sizeof(echoBuf)) {
                    flushEcho();
                }
            } 
        } 
    }
    flushEcho();
}

const SerialCommandHandler::CmdEntry (&SerialCommandHandler::commandTable())[SerialCommandHandler::NUM_COMMANDS] {
    static constexpr CmdEntry kCommandList[NUM_COMMANDS] = {
        {"add_effect",        &SerialCommandHandler::handleAddEffect},
        {"add_points",        &SerialCommandHandler::handleAddPoints},
        {"anim_fly",          &SerialCommandHandler::handleAnimFly},
        {"anim_lean",         &SerialCommandHandler::handleAnimLean},
        {"anim_path",         &SerialCommandHandler::handleAnimPath},
        {"anim_snooze",       &SerialCommandHandler::handleAnimSnooze},
        {"debug_disable",     &SerialCommandHandler::handleDebugDisable},
        {"debug_disable_all", &SerialCommandHandler::handleDebugDisableAll},
        {"debug_enable",      &SerialCommandHandler::handleDebugEnable},
        {"debug_enable_all",  &SerialCommandHandler::handleDebugEnableAll},
        {"debug_status",      &SerialCommandHandler::handleDebugStatus},
        {"dialog_show",       &SerialCommandHandler::handleDialogShow},
        {"dialog_temp",       &SerialCommandHandler::handleDialogTemp},
        {"force_sleep",       &SerialCommandHandler::handleForceSleep},
        {"get_stats",         &SerialCommandHandler::handleGetStats},
        {"get_system_info",   &SerialCommandHandler::handleGetSystemInfo},
        {"get_weather",       &SerialCommandHandler::handleGetWeather},
        {"heap_diag",         &SerialCommandHandler::handleHeapDiag},
        {"help",              &SerialCommandHandler::handleHelp},
        {"list_scenes",       &SerialCommandHandler::handleListScenes},
        {"reboot",            &SerialCommandHandler::handleReboot},
        {"reset",             &SerialCommandHandler::handleReset},
        {"save_wifi",         &SerialCommandHandler::handleSaveWifi},
        {"set_bg_seed",       &SerialCommandHandler::handleSetBgSeed},
        {"set_fatigue",       &SerialCommandHandler::handleSetFatigue},
        {"set_prequel_stage", &SerialCommandHandler::handleSetPrequelStage},
        {"set_scene",         &SerialCommandHandler::handleSetScene},
        {"set_sickness",      &SerialCommandHandler::handleSetSickness},
        {"set_weather",       &SerialCommandHandler::handleSetWeather},
        {"set_wifi_pwd",      &SerialCommandHandler::handleSetWifiPwd},
        {"set_wifi_ssid",     &SerialCommandHandler::handleSetWifiSsid},
        {"set_wind",          &SerialCommandHandler::handleSetWind},
        {"spawn_birds",       &SerialCommandHandler::handleSpawnBirds},
        {"toggle_time",       &SerialCommandHandler::handleToggleTime},
        {"toggle_wifi_ps",    &SerialCommandHandler::handleToggleWifiPs},
        {"trigger_star",      &SerialCommandHandler::handleTriggerStar}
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

    char cmdBuf[32];
    if (cmdNameView.empty() || cmdNameView.size() >= sizeof(cmdBuf)) {
        _context.serialForwarder->println("Error: Unknown command. Enter 'help' for list.");
        return;
    }
    for (size_t i = 0; i < cmdNameView.size(); ++i) {
        cmdBuf[i] = static_cast<char>(tolower(static_cast<unsigned char>(cmdNameView[i])));
    }
    cmdBuf[cmdNameView.size()] = '\0';

    const auto& commandList = commandTable();
    auto it = std::lower_bound(commandList, commandList + NUM_COMMANDS, cmdBuf, [](const CmdEntry& entry, const char* name) {
        return strcmp(entry.name, name) < 0;
    });

    if (it != commandList + NUM_COMMANDS && strcmp(it->name, cmdBuf) == 0) {
        (this->*(it->handler))(args);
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
    if (amount > 0) {
        _context.gameStats->addPoints(amount);
        _context.serialForwarder->printf("Added %d points. Total points: %lu, New Age: %lu\r\n",
            amount, static_cast<unsigned long>(_context.gameStats->points), static_cast<unsigned long>(_context.gameStats->age));
    } else {
        _context.serialForwarder->println("Error: Invalid amount.");
    }
}

void SerialCommandHandler::handleSetBgSeed(std::string_view args) {
    uint32_t newSeed = (uint32_t)svToInt(args);
    if (newSeed != 0) {
        _context.gameStats->backgroundSeed = newSeed;
        _context.gameStats->save();
        _context.serialForwarder->printf("Background seed set to: %lu\r\n", static_cast<unsigned long>(newSeed));
    } else {
        _context.serialForwarder->println("Error: Seed cannot be 0.");
    }
}

void SerialCommandHandler::handleGetWeather(std::string_view args) {
    if (!_context.weatherManager) { _context.serialForwarder->println("Error: WeatherManager not ready."); return; }
    long remainingMs = (long)_context.gameStats->nextWeatherChangeTime - (long)millis(); 
    if (remainingMs < 0) remainingMs = 0;
    _context.serialForwarder->printf("Primary Weather: %s (%d)\r\n", WeatherManager::weatherTypeToString(_context.gameStats->currentWeather), (int)_context.gameStats->currentWeather);
    char effectsBuf[64];
    _context.weatherManager->getActiveEffectsString(effectsBuf, sizeof(effectsBuf));
    _context.serialForwarder->printf("Active Effects: %s\r\n", effectsBuf);
    _context.serialForwarder->printf("Next Change In: %ld ms (~%ld mins)\r\n", remainingMs, remainingMs / 60000);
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
        unsigned long durationMs = 5 * 60000;
        if (!durationStr.empty()) {
            long durationMin = svToInt(durationStr);
            if (durationMin > 0) { durationMs = durationMin * 60000UL; }
            else { _context.serialForwarder->println("Warning: Invalid duration, using 5 mins."); }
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
        if (parsedCount > 0) count = parsedCount;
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
            long durationHrs = svToInt(durationStr);
            if (durationHrs > 0) { durationMillis = durationHrs * 3600000UL; }
            else if (newSickness != Sickness::NONE) { _context.serialForwarder->println("Warning: Invalid duration, sickness indefinite."); }
        }
        _context.gameStats->setSickness(newSickness, durationMillis);
        _context.serialForwarder->printf("Sickness set to %s", _context.gameStats->getSicknessString());
        if (durationMillis > 0) { _context.serialForwarder->printf(" for %lu hours.", durationMillis / 3600000UL); }
        else if (newSickness != Sickness::NONE) { _context.serialForwarder->print(" (indefinite)"); } 
        _context.serialForwarder->println();
    }
}

void SerialCommandHandler::handleSetFatigue(std::string_view args) {
    int value = svToInt(args);
    if (value >= 0 && value <= 100) {
        _context.gameStats->setFatigue((uint8_t)value);
        _context.gameStats->save();
        _context.serialForwarder->printf("Fatigue set to %u\r\n", _context.gameStats->fatigue);
    } else {
        _context.serialForwarder->println("Error: Fatigue value must be between 0 and 100.");
    }
}

void SerialCommandHandler::handleForceSleep(std::string_view args) {
    if (!_context.deepSleepController) { 
        _context.serialForwarder->println("Error: DeepSleepController not ready for force_sleep."); 
        return; 
    }
    int forcedDurationMinutes = 0; 
    if (!args.empty()) {
        forcedDurationMinutes = svToInt(args);
        if (forcedDurationMinutes <= 0) { _context.serialForwarder->println("Warning: Invalid duration for force_sleep. Sleeping without virtual duration."); forcedDurationMinutes = 0; }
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
    unsigned long durationMs = (unsigned long)svToInt(args.substr(0, spaceIndex));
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