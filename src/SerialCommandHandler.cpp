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

extern unsigned long lastActivityTime;

#define PROMPT_STR "Tama> "

SerialCommandHandler::SerialCommandHandler(GameContext& context)
    : _context(context), _commandLen(0)
{
    memset(_commandBuffer, 0, sizeof(_commandBuffer));
    initCommandList();
}

void SerialCommandHandler::initCommandList() {
    _commandList = {{
        {"help", &SerialCommandHandler::handleHelp},
        {"get_system_info", &SerialCommandHandler::handleGetSystemInfo},
        {"heap_diag", &SerialCommandHandler::handleHeapDiag},
        {"set_wifi_ssid", &SerialCommandHandler::handleSetWifiSsid},
        {"set_wifi_pwd", &SerialCommandHandler::handleSetWifiPwd},
        {"save_wifi", &SerialCommandHandler::handleSaveWifi},
        {"toggle_wifi_ps", &SerialCommandHandler::handleToggleWifiPs},
        {"toggle_time", &SerialCommandHandler::handleToggleTime},
        {"trigger_star", &SerialCommandHandler::handleTriggerStar},
        {"reset", &SerialCommandHandler::handleReset},
        {"get_stats", &SerialCommandHandler::handleGetStats},
        {"add_points", &SerialCommandHandler::handleAddPoints},
        {"set_bg_seed", &SerialCommandHandler::handleSetBgSeed},
        {"get_weather", &SerialCommandHandler::handleGetWeather},
        {"set_weather", &SerialCommandHandler::handleSetWeather},
        {"add_effect", &SerialCommandHandler::handleAddEffect},
        {"set_wind", &SerialCommandHandler::handleSetWind},
        {"spawn_birds", &SerialCommandHandler::handleSpawnBirds},
        {"set_sickness", &SerialCommandHandler::handleSetSickness},
        {"set_fatigue", &SerialCommandHandler::handleSetFatigue},
        {"force_sleep", &SerialCommandHandler::handleForceSleep},
        {"anim_snooze", &SerialCommandHandler::handleAnimSnooze},
        {"anim_lean", &SerialCommandHandler::handleAnimLean},
        {"anim_fly", &SerialCommandHandler::handleAnimFly},
        {"anim_path", &SerialCommandHandler::handleAnimPath},
        {"dialog_show", &SerialCommandHandler::handleDialogShow},
        {"dialog_temp", &SerialCommandHandler::handleDialogTemp},
        {"list_scenes", &SerialCommandHandler::handleListScenes},
        {"set_scene", &SerialCommandHandler::handleSetScene},
        {"set_prequel_stage", &SerialCommandHandler::handleSetPrequelStage},
        {"reboot", &SerialCommandHandler::handleReboot},
        {"debug_status", &SerialCommandHandler::handleDebugStatus},
        {"debug_enable", &SerialCommandHandler::handleDebugEnable},
        {"debug_disable", &SerialCommandHandler::handleDebugDisable},
        {"debug_enable_all", &SerialCommandHandler::handleDebugEnableAll},
        {"debug_disable_all", &SerialCommandHandler::handleDebugDisableAll}
    }};

    std::sort(_commandList.begin(), _commandList.end(), [](const CmdEntry& a, const CmdEntry& b) {
        return strcmp(a.name, b.name) < 0;
    });
}

void SerialCommandHandler::init() {
    _commandLen = 0;
    _commandBuffer[0] = '\0';
    _context.serialForwarder->print(PROMPT_STR); 
}

void SerialCommandHandler::handleSerialInput() { 
    static bool lastCharWasCR = false;

    while (Serial.available() > 0) { 
        char receivedChar = Serial.read(); 

        // Absorb \n if it immediately follows \r (CRLF sequence)
        if (receivedChar == '\n' && lastCharWasCR) {
            lastCharWasCR = false;
            continue;
        }
        lastCharWasCR = (receivedChar == '\r');

        if (receivedChar == '\n' || receivedChar == '\r') { 
            if (_commandLen > 0) { 
                _context.serialForwarder->println(); 
                processSerialCommand(_commandBuffer); 
                _commandLen = 0;
                _commandBuffer[0] = '\0';
                _context.serialForwarder->print(PROMPT_STR); 
            } else { 
                _context.serialForwarder->println(); 
                _context.serialForwarder->print(PROMPT_STR); 
            } 
        } else if (receivedChar == '\b' || receivedChar == 127) { 
            if (_commandLen > 0) { 
                _commandLen--;
                _commandBuffer[_commandLen] = '\0';
                _context.serialForwarder->print("\b \b"); 
            } 
        } else if (isPrintable(receivedChar)) { 
            if (_commandLen < (int)sizeof(_commandBuffer) - 1) { 
                _commandBuffer[_commandLen++] = receivedChar;
                _commandBuffer[_commandLen] = '\0';
                char echoBuf[2] = { receivedChar, '\0' };
                _context.serialForwarder->print(echoBuf);
            } 
        } 
    }
}

void SerialCommandHandler::processSerialCommand(const char* commandLine) {
    if (!commandLine || strlen(commandLine) == 0) return;
    
    updateLastActivityTime();

    // Copy to internal static buffer to avoid modifying const char* or using heap
    strncpy(_commandBuffer, commandLine, sizeof(_commandBuffer) - 1);
    _commandBuffer[sizeof(_commandBuffer) - 1] = '\0';

    if (!_context.gameStats) {
        _context.serialForwarder->println("Error: GameStats object not ready.");
        return;
    }

    char* saveptr;
    char* cmdName = strtok_r(_commandBuffer, " ", &saveptr);
    if (!cmdName) return;

    // Convert command name to lowercase for search
    for (char* p = cmdName; *p; ++p) *p = (char)tolower((unsigned char)*p);

    char* argsCStr = strtok_r(nullptr, "", &saveptr); // Get the rest of the string
    std::string_view args = argsCStr ? argsCStr : "";

    auto it = std::lower_bound(_commandList.begin(), _commandList.end(), cmdName, [](const CmdEntry& entry, const char* name) {
        return strcmp(entry.name, name) < 0;
    });

    if (it != _commandList.end() && strcmp(it->name, cmdName) == 0) {
        (this->*(it->handler))(args);
    } else {
        _context.serialForwarder->println("Error: Unknown command. Enter 'help' for list.");
    }
}

// ============================================================================
// Helper Functions
// ============================================================================

bool SerialCommandHandler::iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (tolower(a[i]) != tolower(b[i])) return false;
    }
    return true;
}

std::string_view SerialCommandHandler::trim(std::string_view sv) {
    auto first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    auto last = sv.find_last_not_of(" \t\r\n");
    return sv.substr(first, (last - first + 1));
}

int SerialCommandHandler::svToInt(std::string_view sv) {
    if (sv.empty()) return 0;
    // For simple conversion without allocation, we can use a temporary null-terminated buffer if small
    char buf[16];
    size_t len = std::min(sv.size(), sizeof(buf) - 1);
    memcpy(buf, sv.data(), len);
    buf[len] = '\0';
    return atoi(buf);
}

float SerialCommandHandler::svToFloat(std::string_view sv) {
    if (sv.empty()) return 0.0f;
    char buf[32];
    size_t len = std::min(sv.size(), sizeof(buf) - 1);
    memcpy(buf, sv.data(), len);
    buf[len] = '\0';
    return atof(buf);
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

void SerialCommandHandler::parseFeatureString(std::string_view args, char* outBuf, size_t maxLen) {
    std::string_view feature = trim(args);
    size_t copyLen = std::min(feature.size(), maxLen - 1);
    memcpy(outBuf, feature.data(), copyLen);
    outBuf[copyLen] = '\0';
    for (char* p = outBuf; *p; ++p) *p = (char)toupper((unsigned char)*p);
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
    float timeOfDay = (float)(_context.gameStats->getActiveRuntimeMs() % GAME_DAY_DURATION_MS) / (float)GAME_DAY_DURATION_MS;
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
        size_t copyLen = std::min(label.size(), sizeof(labelBuf) - 1);
        memcpy(labelBuf, label.data(), copyLen);
        labelBuf[copyLen] = '\0';
        _context.serialForwarder->printf("[HEAP_DIAG:%s] Free: %u, Min Free: %u, Largest Block: %u\r\n",
            labelBuf, esp_get_free_heap_size(), esp_get_minimum_free_heap_size(),
            heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
    } else {
        HeapDiagnostics::printDetailedStats();
    }
}

void SerialCommandHandler::handleSetWifiSsid(std::string_view args) {
    std::string_view ssid = trim(args);
    if (!ssid.empty()) {
        char ssidBuf[64];
        size_t copyLen = std::min(ssid.size(), sizeof(ssidBuf) - 1);
        memcpy(ssidBuf, ssid.data(), copyLen);
        ssidBuf[copyLen] = '\0';
        _context.preferences->begin(PREF_WIFI_NAMESPACE, false);
        _context.preferences->putString("temp_ssid", ssidBuf);
        _context.preferences->end();
        _context.serialForwarder->printf("Temporary SSID set to: '%s'. Use 'save_wifi' to apply.\r\n", ssidBuf);
    } else {
        _context.serialForwarder->println("Error: SSID cannot be empty.");
    }
}

void SerialCommandHandler::handleSetWifiPwd(std::string_view args) {
    std::string_view pwd = trim(args);
    char pwdBuf[64];
    size_t copyLen = std::min(pwd.size(), sizeof(pwdBuf) - 1);
    memcpy(pwdBuf, pwd.data(), copyLen);
    pwdBuf[copyLen] = '\0';
    _context.preferences->begin(PREF_WIFI_NAMESPACE, false);
    _context.preferences->putString("temp_pwd", pwdBuf);
    _context.preferences->end();
    _context.serialForwarder->println("Temporary Password set. Use 'save_wifi' to apply.");
}

void SerialCommandHandler::handleSaveWifi(std::string_view args) {
    _context.preferences->begin(PREF_WIFI_NAMESPACE, false);
    String temp_ssid = _context.preferences->getString("temp_ssid", "");
    String temp_pwd = _context.preferences->getString("temp_pwd", "");
    _context.preferences->remove("temp_ssid"); _context.preferences->remove("temp_pwd");
    _context.preferences->end();
    if (temp_ssid.length() > 0) {
        _context.wifiManager->saveCredentials(temp_ssid.c_str(), temp_pwd.c_str());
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
        _context.wifiManager->clearCredentials();
        _context.serialForwarder->println("Settings reset. Restart recommended.");
    } else if (iequals(target, "all")) {
        _context.gameStats->clearPrefs();
        _context.wifiManager->clearCredentials();
        _context.serialForwarder->println("ALL data reset. Restart recommended.");
    } else {
        _context.serialForwarder->println("Error: Invalid reset target. Use 'tama', 'settings', or 'all'.");
    }
}

void SerialCommandHandler::handleGetStats(std::string_view args) {
    _context.serialForwarder->println("\r\nCurrent Game Stats:");
    _context.serialForwarder->printf("  Running Time: %lu ms\r\n", (unsigned long)_context.gameStats->runningTime);
    _context.serialForwarder->printf("  Playing Time: %u min\r\n", _context.gameStats->playingTimeMinutes);
    _context.serialForwarder->printf("  Points: %u\r\n", _context.gameStats->points);
    _context.serialForwarder->printf("  Age: %u\r\n", _context.gameStats->age);
    _context.serialForwarder->printf("  Weight: %u\r\n", _context.gameStats->weight);
    _context.serialForwarder->printf("  Health: %u\r\n", _context.gameStats->health);
    _context.serialForwarder->printf("  Happiness: %u\r\n", _context.gameStats->happiness);
    _context.serialForwarder->printf("  Dirty: %u\r\n", _context.gameStats->dirty);
    _context.serialForwarder->printf("  Hunger: %u\r\n", _context.gameStats->hunger);
    _context.serialForwarder->printf("  Fatigue: %u\r\n", _context.gameStats->fatigue);
    _context.serialForwarder->printf("  Sickness: %s\r\n", _context.gameStats->getSicknessString());
    _context.serialForwarder->printf("  Sleeping: %s\r\n", _context.gameStats->isSleeping ? "Yes" : "No");
    _context.serialForwarder->printf("  Poop Count: %u\r\n", _context.gameStats->poopCount);
    _context.serialForwarder->printf("  Money: %u\r\n", _context.gameStats->money);
    _context.serialForwarder->printf("  Language: %d\r\n", (int)_context.gameStats->selectedLanguage);
    _context.serialForwarder->printf("  Prequel Stage: %d\r\n", (int)_context.gameStats->completedPrequelStage);
}

void SerialCommandHandler::handleAddPoints(std::string_view args) {
    int amount = svToInt(args);
    if (amount > 0) {
        _context.gameStats->addPoints(amount);
        _context.serialForwarder->printf("Added %d points. Total points: %u, New Age: %u\r\n", amount, _context.gameStats->points, _context.gameStats->age);
    } else {
        _context.serialForwarder->println("Error: Invalid amount.");
    }
}

void SerialCommandHandler::handleSetBgSeed(std::string_view args) {
    uint32_t newSeed = (uint32_t)svToInt(args);
    if (newSeed != 0) {
        _context.gameStats->backgroundSeed = newSeed;
        _context.gameStats->save();
        _context.serialForwarder->printf("Background seed set to: %u\r\n", newSeed);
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
    _context.serialForwarder->printf("Wind Factor: %.2f\r\n", _context.weatherManager->getActualWindFactor());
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
    size_t copyLen = std::min(effectStr.size(), sizeof(effectBuf) - 1);
    memcpy(effectBuf, effectStr.data(), copyLen);
    effectBuf[copyLen] = '\0';
    _context.weatherManager->forceAddSecondaryEffect(effectBuf);
}

void SerialCommandHandler::handleSetWind(std::string_view args) {
    if (!_context.weatherManager) { _context.serialForwarder->println("Error: WeatherManager not ready."); return; }
    float windFactor = svToFloat(trim(args));
    _context.weatherManager->forceWind(windFactor);
    _context.serialForwarder->printf("Wind factor transition forced to %.2f\r\n", windFactor);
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
        size_t copyLen = std::min(typeStr.size(), sizeof(typeBuf) - 1);
        memcpy(typeBuf, typeStr.data(), copyLen);
        typeBuf[copyLen] = '\0';
        _context.serialForwarder->printf("Error: Sickness type '%s' is not available for the current character level (%u).\r\n", typeBuf, _context.characterManager->getCurrentManagedLevel());
    } else {
        if (!durationStr.empty()) {
            long durationHrs = svToInt(durationStr);
            if (durationHrs > 0) { durationMillis = durationHrs * 3600000UL; }
            else if (newSickness != Sickness::NONE) { _context.serialForwarder->println("Warning: Invalid duration, sickness indefinite."); }
        }
        _context.gameStats->setSickness(newSickness, durationMillis);
        _context.gameStats->save();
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
    String currentSceneNameString = _context.sceneManager->getCurrentSceneName();
    std::string_view currentSceneName(currentSceneNameString.c_str());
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
    Scene* currentScene = _context.sceneManager->getCurrentScene();
    DialogBox* dialog = nullptr;
    if (currentScene) { dialog = currentScene->getDialogBox(); }
    if (dialog) {
        char buf[128];
        size_t len = std::min(args.size(), sizeof(buf) - 1);
        memcpy(buf, args.data(), len);
        buf[len] = '\0';
        for (size_t i = 0; i < len; ++i) {
            if (buf[i] == '\r') buf[i] = '\n'; 
        }
        _context.serialForwarder->printf("Showing permanent dialog: %s\r\n", buf);
        dialog->show(buf);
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
    Scene* currentScene = _context.sceneManager->getCurrentScene();
    DialogBox* dialog = nullptr;
    if (currentScene) { dialog = currentScene->getDialogBox(); }
    if (dialog) {
        char buf[128];
        size_t len = std::min(message.size(), sizeof(buf) - 1);
        memcpy(buf, message.data(), len);
        buf[len] = '\0';
        for (size_t i = 0; i < len; ++i) {
            if (buf[i] == '\r') buf[i] = '\n'; 
        }
        _context.serialForwarder->printf("Showing temporary dialog for %lu ms: %s\r\n", durationMs, buf);
        dialog->showTemporary(buf, durationMs);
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
        _context.gameStats->save();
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
    char featureBuf[32];
    parseFeatureString(args, featureBuf, sizeof(featureBuf));

    if (setDebugFlag(featureBuf, true)) { 
        _context.serialForwarder->printf("Debug enabled for feature: %s\r\n", featureBuf); 
    } else { 
        _context.serialForwarder->printf("Error: Unknown feature '%s'. Use debug_status to see available features.\r\n", featureBuf); 
    }
}

void SerialCommandHandler::handleDebugDisable(std::string_view args) {
    char featureBuf[32];
    parseFeatureString(args, featureBuf, sizeof(featureBuf));

    if (setDebugFlag(featureBuf, false)) { 
        _context.serialForwarder->printf("Debug disabled for feature: %s\r\n", featureBuf); 
    } else { 
        _context.serialForwarder->printf("Error: Unknown feature '%s'. Use debug_status to see available features.\r\n", featureBuf); 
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
    _context.serialForwarder->print("\r\nAvailable Commands:\r\n");
    _context.serialForwarder->print("  help                      - Shows this help message.\r\n");
    _context.serialForwarder->print("  get_system_info           - Displays various system metrics.\r\n");
    _context.serialForwarder->print("  heap_diag [label]         - Shows detailed heap diagnostics (opt. label for logging).\r\n");
    _context.serialForwarder->print("  set_wifi_ssid {ssid}      - Sets the WiFi SSID (requires save_wifi).\r\n");
    _context.serialForwarder->print("  set_wifi_pwd {password}   - Sets the WiFi password (requires save_wifi).\r\n");
    _context.serialForwarder->print("  save_wifi                 - Saves SSID/Password and restarts WiFi.\r\n");
    _context.serialForwarder->print("  toggle_wifi_ps            - Toggles WiFi power saving.\r\n");
    _context.serialForwarder->print("  toggle_time               - Toggles in-game time freeze (volatile).\r\n");
    _context.serialForwarder->print("  trigger_star              - Triggers a shooting star (night only).\r\n");
    _context.serialForwarder->print("  reset {tama|settings|all} - Resets Tama stats, WiFi settings, or all.\r\n");
    _context.serialForwarder->print("  get_stats                 - Displays current game stats.\r\n");
    _context.serialForwarder->print("  add_points {amount}       - Adds points to the tama.\r\n");
    _context.serialForwarder->print("  set_bg_seed {number}      - Sets the procedural background seed.\r\n");
    _context.serialForwarder->print("  get_weather               - Shows current weather composition and info.\r\n");
    _context.serialForwarder->print("  set_weather {type} [dur]  - Sets weather (none,sunny,cloudy,rainy,storm) [opt. duration mins].\r\n"); 
    _context.serialForwarder->print("  add_effect {fog|aurora|windy} - Adds a compatible secondary weather effect.\r\n");
    _context.serialForwarder->print("  set_wind {factor}         - Sets wind factor (e.g., -1.5, 0.8, 0.0).\r\n");
    _context.serialForwarder->print("  spawn_birds [count]       - Spawns a number of birds (default 3).\r\n");
    _context.serialForwarder->print("  set_sickness {type} [dur] - Sets sickness (none,cold,hot,diarrhea,headache) [opt. duration hours].\r\n");
    _context.serialForwarder->print("  set_fatigue {0-100}       - Sets current fatigue level.\r\n");
    _context.serialForwarder->print("  force_sleep [minutes]     - Forces deep sleep. Opt. sets virtual sleep duration.\r\n");
    _context.serialForwarder->print("  set_prequel_stage {stage} - Sets prequel stage (NONE, LANG_SEL, S1, S2, S3, S4, FINISHED or 0-6).\r\n");
    _context.serialForwarder->print("  dialog_show {message}     - Shows a permanent message in active scene's dialog.\r\n");
    _context.serialForwarder->print("  dialog_temp {ms} {msg}    - Shows a temporary message in active scene's dialog.\r\n");
    _context.serialForwarder->print("  anim_snooze               - Triggers the Snooze animation (if MainScene active).\r\n");
    _context.serialForwarder->print("  anim_lean                 - Triggers the Lean animation (if MainScene active).\r\n");
    _context.serialForwarder->print("  anim_fly                  - Triggers a dynamic flying animation (if MainScene active).\r\n");
    _context.serialForwarder->print("  list_scenes               - Lists available scene names.\r\n");
    _context.serialForwarder->print("  set_scene <name>          - Sets the current scene by its registered name.\r\n");
    _context.serialForwarder->print("  reboot                    - Reboots the device.\r\n");
    _context.serialForwarder->print("\r\nDebugging Commands:\r\n");
    _context.serialForwarder->print("  debug_status              - Shows current debug configuration.\r\n");
    _context.serialForwarder->print("  debug_enable <feature>    - Enables debugging for a specific feature.\r\n");
    _context.serialForwarder->print("  debug_disable <feature>   - Disables debugging for a specific feature.\r\n");
    _context.serialForwarder->print("  debug_enable_all          - Enables all debugging features.\r\n");
    _context.serialForwarder->print("  debug_disable_all         - Disables all debugging features.\r\n");
}

void SerialCommandHandler::printSystemInfo() {
    _context.serialForwarder->println("\r\n--- System Information ---");
    _context.serialForwarder->printf("Heap Free: %u bytes\r\n", esp_get_free_heap_size());
    _context.serialForwarder->printf("Heap Min Free: %u bytes\r\n", esp_get_minimum_free_heap_size());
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
        _context.serialForwarder->printf("  SSID: %s\r\n", WiFi.SSID().c_str());
        _context.serialForwarder->printf("  IP: %s\r\n", WiFi.localIP().toString().c_str());
        _context.serialForwarder->printf("  RSSI: %d dBm\r\n", WiFi.RSSI());
        _context.serialForwarder->printf("  Sleep: %s\r\n", WiFi.getSleep() ? "Enabled" : "Disabled");
    } else {
        _context.serialForwarder->printf("  Configured SSID: %s\r\n", _context.wifiManager->getSSID());
    }
    
    _context.serialForwarder->printf("Uptime: %lu ms\r\n", millis());
    _context.serialForwarder->printf("Last User Activity: %lu ms ago\r\n", millis() - lastActivityTime); 
    
    if (_context.sceneManager) {
        Scene* currentScene = _context.sceneManager->getCurrentScene();
        String currentSceneNameStrString = _context.sceneManager->getCurrentSceneName();
        std::string_view currentSceneNameStr(currentSceneNameStrString.c_str());
        if (currentScene) {
             char sceneNameBuf[32];
             size_t copyLen = std::min(currentSceneNameStr.size(), sizeof(sceneNameBuf) - 1);
             memcpy(sceneNameBuf, currentSceneNameStr.data(), copyLen);
             sceneNameBuf[copyLen] = '\0';
             _context.serialForwarder->printf("Current Scene: %s\r\n", sceneNameBuf);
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
    size_t copyLen = std::min(sceneName.size(), sizeof(nameBuf) - 1);
    memcpy(nameBuf, sceneName.data(), copyLen);
    nameBuf[copyLen] = '\0';

    if (_context.sceneManager->getFactoryByName(nameBuf)) {
        _context.sceneManager->requestSetCurrentScene(nameBuf); // Use the new method
    } else {
        _context.serialForwarder->printf("Error: No scene registered with name '%s'. Use 'list_scenes'.\r\n", nameBuf);
    }
}

bool SerialCommandHandler::stringToWeatherType(std::string_view s, WeatherType& outType) {
    struct WeatherLookup { const char* name; WeatherType type; };
    static constexpr auto weatherMap = std::to_array<WeatherLookup>({
        {"none", WeatherType::NONE}, {"sunny", WeatherType::SUNNY}, {"cloudy", WeatherType::CLOUDY},
        {"rainy", WeatherType::RAINY}, {"heavy_rain", WeatherType::HEAVY_RAIN}, {"heavyrain", WeatherType::HEAVY_RAIN},
        {"heavy", WeatherType::HEAVY_RAIN}, {"snowy", WeatherType::SNOWY}, {"heavy_snow", WeatherType::HEAVY_SNOW},
        {"heavysnow", WeatherType::HEAVY_SNOW}, {"storm", WeatherType::STORM}, {"rainbow", WeatherType::RAINBOW}
    });
    
    for (const auto& entry : weatherMap) {
        if (iequals(s, entry.name)) {
            outType = entry.type;
            return true;
        }
    }
    return false;
}

bool SerialCommandHandler::stringToSickness(std::string_view s, Sickness& outType) {
    struct SicknessLookup { const char* name; Sickness type; };
    static constexpr auto sicknessMap = std::to_array<SicknessLookup>({
        {"none", Sickness::NONE}, {"cold", Sickness::COLD}, {"hot", Sickness::HOT},
        {"diarrhea", Sickness::DIARRHEA}, {"vomit", Sickness::VOMIT}, {"headache", Sickness::HEADACHE}
    });

    for (const auto& entry : sicknessMap) {
        if (iequals(s, entry.name)) {
            outType = entry.type;
            return true;
        }
    }
    return false;
}

bool SerialCommandHandler::stringToPrequelStage(std::string_view s, PrequelStage& outStage) {
    struct StageLookup { const char* name; PrequelStage stage; };
    static constexpr auto stageMap = std::to_array<StageLookup>({
        {"NONE", PrequelStage::NONE}, {"0", PrequelStage::NONE},
        {"LANGUAGE_SELECTED", PrequelStage::LANGUAGE_SELECTED}, {"LANG_SEL", PrequelStage::LANGUAGE_SELECTED}, {"LANG", PrequelStage::LANGUAGE_SELECTED}, {"1", PrequelStage::LANGUAGE_SELECTED},
        {"STAGE_1_AWAKENING_COMPLETE", PrequelStage::STAGE_1_AWAKENING_COMPLETE}, {"S1_AWAKENING", PrequelStage::STAGE_1_AWAKENING_COMPLETE}, {"S1", PrequelStage::STAGE_1_AWAKENING_COMPLETE}, {"2", PrequelStage::STAGE_1_AWAKENING_COMPLETE},
        {"STAGE_2_CONGLOMERATE_COMPLETE", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE}, {"S2_CONGLOMERATE", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE}, {"S2", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE}, {"3", PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE},
        {"STAGE_3_JOURNEY_COMPLETE", PrequelStage::STAGE_3_JOURNEY_COMPLETE}, {"S3_JOURNEY", PrequelStage::STAGE_3_JOURNEY_COMPLETE}, {"S3", PrequelStage::STAGE_3_JOURNEY_COMPLETE}, {"4", PrequelStage::STAGE_3_JOURNEY_COMPLETE},
        {"STAGE_4_SHELLWEAVE_COMPLETE", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE}, {"S4_SHELLWEAVE", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE}, {"S4", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE}, {"5", PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE},
        {"PREQUEL_FINISHED", PrequelStage::PREQUEL_FINISHED}, {"FINISHED", PrequelStage::PREQUEL_FINISHED}, {"FIN", PrequelStage::PREQUEL_FINISHED}, {"6", PrequelStage::PREQUEL_FINISHED}
    });

    for (const auto& entry : stageMap) {
        if (iequals(s, entry.name)) {
            outStage = entry.stage;
            return true;
        }
    }
    return false;
}