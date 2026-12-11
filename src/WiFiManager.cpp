#include "WiFiManager.h"
#include "GlobalMappings.h"
#include <WiFi.h>
#include "DebugUtils.h"
#include <Update.h>
#include <esp_heap_caps.h>
#include <freertos/task.h>
#include "GameStats.h"
#include "Scenes/SceneMain/Weather/WeatherManager.h"
#include "SerialForwarder.h"
#include "WebAssets.h"
#include "System/WakeUpInfo.h"

namespace {
    static const char DIGITS_LUT[200] = {
        '0','0','0','1','0','2','0','3','0','4','0','5','0','6','0','7','0','8','0','9',
        '1','0','1','1','1','2','1','3','1','4','1','5','1','6','1','7','1','8','1','9',
        '2','0','2','1','2','2','2','3','2','4','2','5','2','6','2','7','2','8','2','9',
        '3','0','3','1','3','2','3','3','3','4','3','5','3','6','3','7','3','8','3','9',
        '4','0','4','1','4','2','4','3','4','4','4','5','4','6','4','7','4','8','4','9',
        '5','0','5','1','5','2','5','3','5','4','5','5','5','6','5','7','5','8','5','9',
        '6','0','6','1','6','2','6','3','6','4','6','5','6','6','6','7','6','8','6','9',
        '7','0','7','1','7','2','7','3','7','4','7','5','7','6','7','7','7','8','7','9',
        '8','0','8','1','8','2','8','3','8','4','8','5','8','6','8','7','8','8','8','9',
        '9','0','9','1','9','2','9','3','9','4','9','5','9','6','9','7','9','8','9','9'
    };

    static inline size_t fast_itoa_u32(char* dst, uint32_t val) {
        char temp[12];
        int pos = 11;
        while (val >= 100) {
            uint32_t rem = val % 100;
            val /= 100;
            temp[pos--] = DIGITS_LUT[rem * 2 + 1];
            temp[pos--] = DIGITS_LUT[rem * 2];
        }
        if (val < 10) {
            temp[pos--] = static_cast<char>('0' + val);
        } else {
            temp[pos--] = DIGITS_LUT[val * 2 + 1];
            temp[pos--] = DIGITS_LUT[val * 2];
        }
        size_t len = 11 - pos;
        memcpy(dst, &temp[pos + 1], len);
        dst[len] = '\0';
        return len;
    }
}

static const char* bootTypeToString(const WakeUpInfo& info) {
    switch (info.resetReason) {
        case ESP_RST_POWERON: return "Power On";
        case ESP_RST_DEEPSLEEP:
            switch (info.wakeCause) {
                case ESP_SLEEP_WAKEUP_EXT0: return "Deep Sleep Wake (Button)";
                case ESP_SLEEP_WAKEUP_TIMER: return "Deep Sleep Wake (Timer)";
                case ESP_SLEEP_WAKEUP_TOUCHPAD: return "Deep Sleep Wake (Touch)";
                case ESP_SLEEP_WAKEUP_ULP: return "Deep Sleep Wake (ULP)";
                default: return "Deep Sleep Wake";
            }
        case ESP_RST_SW: return "Software Reset";
        case ESP_RST_INT_WDT: return "Interrupt Watchdog";
        case ESP_RST_TASK_WDT: return "Task Watchdog";
        case ESP_RST_WDT: return "Watchdog Reset";
        case ESP_RST_BROWNOUT: return "Brownout Reset";
        case ESP_RST_PANIC: return "Panic/Crash";
        case ESP_RST_EXT: return "External Reset";
        default: return "Unknown";
    }
}

WiFiManager* WiFiManager::_instance = nullptr;

extern SerialForwarder* forwardedSerial_ptr;

WiFiManager::WiFiManager(Preferences& preferences, GameContext& context) :
    _prefs(preferences),
    _gameContext(context)
{
    _instance = this;
}

void WiFiManager::loadCredentials() {
    if (_prefs.begin(PREF_WIFI_NAMESPACE, true)) {
        _wifiEnabledByUser = _prefs.getBool(PREF_KEY_WIFI_ENABLED, true);
        _prefs.getString(PREF_KEY_WIFI_SSID, _loaded_ssid, sizeof(_loaded_ssid));
        _prefs.getString(PREF_KEY_WIFI_PWD, _loaded_password, sizeof(_loaded_password));
        _prefs.end();
        if (strlen(_loaded_ssid) > 0) {
            debugPrint(DebugFeature::WIFI_MANAGER,"WiFi credentials loaded from Preferences.");
        } else {
            debugPrint(DebugFeature::WIFI_MANAGER,"No WiFi credentials found in Preferences. Using defaults.");
        }
        debugPrintf(DebugFeature::WIFI_MANAGER, "User WiFi preference is: %s\r\n", _wifiEnabledByUser ? "ENABLED" : "DISABLED");
    } else {
        debugPrint(DebugFeature::WIFI_MANAGER,"Failed to open WiFi preferences for reading. Using defaults.");
    }

    if (strlen(_loaded_ssid) == 0) {
        if (_default_ssid) strncpy(_loaded_ssid, _default_ssid, sizeof(_loaded_ssid) - 1);
    }
    if (strlen(_loaded_password) == 0) {
        if (_default_password) strncpy(_loaded_password, _default_password, sizeof(_loaded_password) - 1);
    }
}

void WiFiManager::enableWiFi(bool enable) {
    _wifiEnabledByUser = enable;
    if (_prefs.begin(PREF_WIFI_NAMESPACE, false)) {
        _prefs.putBool(PREF_KEY_WIFI_ENABLED, _wifiEnabledByUser);
        _prefs.end();
        debugPrintf(DebugFeature::WIFI_MANAGER, "Set WiFi preference to %s and saved.\r\n", enable ? "ENABLED" : "DISABLED");
    } else {
        debugPrintf(DebugFeature::WIFI_MANAGER, "Failed to save WiFi preference to %s.\r\n", enable ? "ENABLED" : "DISABLED");
    }

    if (enable) {
        startConnection();
    } else {
        WiFi.disconnect(true);
        debugPrint(DebugFeature::WIFI_MANAGER, "WiFi disconnected by user setting.");
    }
}

void WiFiManager::saveCredentials(const char* ssid, const char* password) {
    if (_prefs.begin(PREF_WIFI_NAMESPACE, false)) {
        _prefs.putString(PREF_KEY_WIFI_SSID, ssid);
        _prefs.putString(PREF_KEY_WIFI_PWD, password);
        _prefs.end();
        debugPrint(DebugFeature::WIFI_MANAGER,"WiFi credentials saved to Preferences.");
        strncpy(_loaded_ssid, ssid, sizeof(_loaded_ssid) - 1);
        strncpy(_loaded_password, password, sizeof(_loaded_password) - 1);
        enableWiFi(true);
    } else {
        debugPrint(DebugFeature::WIFI_MANAGER,"Failed to open WiFi preferences for writing.");
    }
}

void WiFiManager::clearCredentials() {
    if (_prefs.begin(PREF_WIFI_NAMESPACE, false)) {
        _prefs.remove(PREF_KEY_WIFI_SSID);
        _prefs.remove(PREF_KEY_WIFI_PWD);
        _prefs.end();
        debugPrint(DebugFeature::WIFI_MANAGER,"WiFi credentials cleared from Preferences.");
        if (_default_ssid) strncpy(_loaded_ssid, _default_ssid, sizeof(_loaded_ssid) - 1);
        else _loaded_ssid[0] = '\0';
        if (_default_password) strncpy(_loaded_password, _default_password, sizeof(_loaded_password) - 1);
        else _loaded_password[0] = '\0';
        enableWiFi(false);
    } else {
        debugPrint(DebugFeature::WIFI_MANAGER,"Failed to open WiFi preferences for clearing.");
    }
}

void WiFiManager::startConnection() {
    _failedConnectionAttempts = 0;
    if (!_wifiEnabledByUser) {
        debugPrint(DebugFeature::WIFI_MANAGER,"Cannot start WiFi connection: Disabled by user preference.");
        return;
    }
    if (strlen(_loaded_ssid) == 0) {
        debugPrint(DebugFeature::WIFI_MANAGER,"Cannot start WiFi connection: SSID is empty.");
        if (_wifiEnabledByUser) {
            enableWiFi(false);
        }
        return;
    }
    debugPrintf(DebugFeature::WIFI_MANAGER,"Connecting to WiFi SSID: %s\r\n", _loaded_ssid);
    WiFi.begin(_loaded_ssid, _loaded_password);
}

void WiFiManager::init(const char* default_ssid, const char* default_password, AsyncWebServer* server, U8G2* u8g2, const char* ota_password, GameStats* gameStats) {
    _default_ssid = default_ssid;
    _default_password = default_password;
    _ota_password = ota_password;
    _server = server;
    _u8g2 = u8g2;
    _gameStats = gameStats;

    if (!_server || !_u8g2 || (!_emergencyMode && !_gameStats)) {
        debugPrint(DebugFeature::WIFI_MANAGER,"ERROR: WiFiManager requires valid server, U8G2, and GameStats pointers!");
        return;
    }

    debugPrint(DebugFeature::WIFI_MANAGER,"Initializing WiFiManager...");

    loadCredentials();

    _otaState = OTAState::IDLE;
    _rebootRequestMillis = 0;

    WiFi.disconnect(true);
    WiFi.mode(WIFI_STA);
    esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G);

    WiFi.onEvent(WiFiGotIPWrapper, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    WiFi.onEvent(WiFiEventWrapper);

    startConnection();

    _server->on("/", HTTP_GET, [this](AsyncWebServerRequest *request) {
        if (_emergencyMode) {
            request->redirect("/update");
            return;
        }

        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving Home Page to %s. FreeHeap: %u\r\n", request->client()->remoteIP().toString().c_str(), ESP.getFreeHeap());
        AsyncWebServerResponse *response = request->beginResponse(200, "text/html", HOME_PAGE_HTML_GZ, HOME_PAGE_HTML_GZ_SIZE);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    });

    _server->on("/action/time_toggle", HTTP_POST,[this](AsyncWebServerRequest *request){
        if (_gameStats) _gameStats->toggleTimeFreeze();
        request->send(200, "text/plain", "OK");
    });

    _server->on("/action/set_time", HTTP_POST, [this](AsyncWebServerRequest *request){
        if (request->hasParam("mins", true)) {
            int mins = request->getParam("mins", true)->value().toInt();
            float fraction = (float)mins / 1440.0f;
            if (_gameStats) _gameStats->setTimeOfDay(fraction);
            request->send(200, "text/plain", "OK");
        } else {
            request->send(400, "text/plain", "Missing mins parameter");
        }
    });

    _server->on("/stats", HTTP_GET, [this](AsyncWebServerRequest *request){
        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving JSON Stats to %s. FreeHeap: %u\r\n", request->client()->remoteIP().toString().c_str(), ESP.getFreeHeap());
        if (ESP.getFreeHeap() < 8192) {
            request->send(503, "text/plain", "Low Memory");
            return;
        }

        AsyncResponseStream *response = request->beginResponseStream("application/json");

        unsigned long now = millis();
        unsigned long sec = now / 1000, min = sec / 60, hr = min / 60;
        const WakeUpInfo& wu = _gameContext.lastWakeUpInfo;

        char numBuf[16];

        response->print("{\"uptime\":\"");
        fast_itoa_u32(numBuf, hr); response->print(numBuf); response->print(":");
        if ((min % 60) < 10) response->print("0");
        fast_itoa_u32(numBuf, min % 60); response->print(numBuf); response->print(":");
        if ((sec % 60) < 10) response->print("0");
        fast_itoa_u32(numBuf, sec % 60); response->print(numBuf);

        response->print("\",\"heap_free\":");
        fast_itoa_u32(numBuf, ESP.getFreeHeap()); response->print(numBuf);
        response->print(",\"heap_min\":");
        fast_itoa_u32(numBuf, ESP.getMinFreeHeap()); response->print(numBuf);
        response->print(",\"heap_total\":");
        fast_itoa_u32(numBuf, ESP.getHeapSize()); response->print(numBuf);

        if (WiFi.status() == WL_CONNECTED) {
            IPAddress ip = WiFi.localIP();
            response->print(",\"wifi_status\":\"Connected\",\"wifi_ip\":\"");
            response->print(ip.toString());
            response->print("\",");
        } else {
            response->print(",\"wifi_status\":\"Disconnected\",\"wifi_ip\":\"N/A\",");
        }

        response->printf("\"build_date\":\"%s %s\",\"boot_type\":\"%s\",", 
            __DATE__, __TIME__, bootTypeToString(wu));

        if (wu.wasWakeUpFromDeepSleep && wu.sleepDurationMinutes > 0) {
            response->print("\"sleep_duration\":\"");
            fast_itoa_u32(numBuf, wu.sleepDurationMinutes / 60); response->print(numBuf); response->print("h ");
            fast_itoa_u32(numBuf, wu.sleepDurationMinutes % 60); response->print(numBuf); response->print("m\",");
        } else {
            response->print("\"sleep_duration\":\"-\",");
        }

        if(_gameStats) {
            GameStats* gs = _gameStats;

            response->print("\"stat_age\":"); fast_itoa_u32(numBuf, gs->age); response->print(numBuf);
            response->print(",\"stat_weight\":"); fast_itoa_u32(numBuf, gs->weight); response->print(numBuf);
            response->print(",\"stat_health\":"); fast_itoa_u32(numBuf, gs->health); response->print(numBuf);
            response->print(",\"stat_happy\":"); fast_itoa_u32(numBuf, gs->getModifiedHappiness()); response->print(numBuf);
            response->print(",\"stat_hunger\":"); fast_itoa_u32(numBuf, gs->hunger); response->print(numBuf);
            response->print(",\"stat_fatigue\":"); fast_itoa_u32(numBuf, gs->fatigue); response->print(numBuf);
            response->print(",\"stat_dirty\":"); fast_itoa_u32(numBuf, gs->dirty); response->print(numBuf);
            response->print(",\"stat_sickness\":\""); response->print(gs->getSicknessString()); response->print("\",");

            if (gs->isSick() && gs->sicknessEndTime > millis()) {
                long rem = ((long)gs->sicknessEndTime - (long)millis()) / 60000;
                response->print("\"stat_sickness_end\":\"in ");
                fast_itoa_u32(numBuf, rem > 0 ? rem : 0); response->print(numBuf); response->print(" min\",");
            } else {
                response->print("\"stat_sickness_end\":\"N/A\",");
            }

            response->print("\"stat_lang\":\"");
            response->print(gs->selectedLanguage == Language::FRENCH ? "French" : "English");
            response->print("\",\"stat_money\":"); fast_itoa_u32(numBuf, gs->money); response->print(numBuf);
            response->print(",\"stat_points\":"); fast_itoa_u32(numBuf, gs->points); response->print(numBuf);
            response->print(",\"stat_playtime\":\"");
            fast_itoa_u32(numBuf, gs->playingTimeMinutes / 60); response->print(numBuf); response->print("h ");
            fast_itoa_u32(numBuf, gs->playingTimeMinutes % 60); response->print(numBuf); response->print("m\",");

            response->print("\"stat_health_max\":100,\"stat_happy_max\":100,\"stat_hunger_max\":100,\"stat_fatigue_max\":100,\"stat_dirty_max\":100,\"stat_poops_max\":3,");

            unsigned long rtSec = gs->runningTime / 1000, rtMin = rtSec / 60, rtHr = rtMin / 60;
            const char* prequelStr = "None";
            switch (gs->completedPrequelStage) {
                case PrequelStage::LANGUAGE_SELECTED: prequelStr = "Language Selected"; break;
                case PrequelStage::STAGE_1_AWAKENING_COMPLETE: prequelStr = "Stage 1: Awakening"; break;
                case PrequelStage::STAGE_2_CONGLOMERATE_COMPLETE: prequelStr = "Stage 2: Conglomerate"; break;
                case PrequelStage::STAGE_3_JOURNEY_COMPLETE: prequelStr = "Stage 3: Journey"; break;
                case PrequelStage::STAGE_4_SHELLWEAVE_COMPLETE: prequelStr = "Stage 4: Shellweave"; break;
                case PrequelStage::PREQUEL_FINISHED: prequelStr = "Finished"; break;
                default: break;
            }

            unsigned long todMs = gs->getActiveRuntimeMs() % GAME_DAY_DURATION_MS;
            float dayFraction = (float)todMs / GAME_DAY_DURATION_MS;
            int hours = (int)(dayFraction * 24.0f);
            int mins = (int)((dayFraction * 24.0f - hours) * 60.0f);
            int totalMins = hours * 60 + mins;

            response->print("\"stat_runtime\":\"");
            fast_itoa_u32(numBuf, rtHr); response->print(numBuf); response->print("h ");
            fast_itoa_u32(numBuf, rtMin % 60); response->print(numBuf); response->print("m\",");

            response->print("\"stat_ingame_days\":"); fast_itoa_u32(numBuf, gs->getInGameDays()); response->print(numBuf);
            response->print(",\"stat_timeofday\":\"");
            if (hours < 10) response->print("0");
            fast_itoa_u32(numBuf, hours); response->print(numBuf); response->print(":");
            if (mins < 10) response->print("0");
            fast_itoa_u32(numBuf, mins); response->print(numBuf);

            response->print("\",\"stat_timeofday_mins\":"); fast_itoa_u32(numBuf, totalMins); response->print(numBuf);
            response->print(",\"time_frozen\":"); response->print(gs->isTimeFrozen ? "true" : "false");
            response->print(",\"stat_prequel\":\""); response->print(prequelStr);
            response->print("\",\"stat_sleeping\":\""); response->print(gs->isSleeping ? "Yes" : "No");
            response->print("\",\"stat_weather\":\""); response->print(WeatherManager::weatherTypeToString(gs->currentWeather));
            response->print("\",\"stat_moon_phase\":\""); response->print(gs->getMoonPhaseString()); response->print("\",");

            long remainingWeatherMs = (long)gs->nextWeatherChangeTime - (long)millis();
            if (remainingWeatherMs <= 0) {
                response->print("\"stat_weather_next\":\"Changing...\",");
            } else {
                response->print("\"stat_weather_next\":\"in ");
                fast_itoa_u32(numBuf, remainingWeatherMs / 60000); response->print(numBuf); response->print(" min\",");
            }

            if (_gameContext.weatherManager) {
                char effectsBuf[64];
                _gameContext.weatherManager->getActiveEffectsString(effectsBuf, sizeof(effectsBuf));
                response->printf("\"stat_wind\":%.2f,\"stat_active_effects\":\"%s\",", 
                    _gameContext.weatherManager->getActualWindFactor(), effectsBuf);
            }

            response->print("\"stat_poops\":"); fast_itoa_u32(numBuf, gs->poopCount); response->print(numBuf);
            response->print(",\"stat_bg_seed\":"); fast_itoa_u32(numBuf, gs->backgroundSeed); response->print(numBuf);
            response->print(",\"stat_flappy_coins\":"); fast_itoa_u32(numBuf, gs->FlappyTuckCoins); response->print(numBuf);
            response->print(",\"stat_flappy_highscore\":"); fast_itoa_u32(numBuf, gs->FlappyTuckHighScore); response->print(numBuf);
            response->print("}");
        } else {
            response->print("\"stat_age\":-1}");
        }

        request->send(response);
    });

    _server->on("/update_status", HTTP_GET, [this](AsyncWebServerRequest *request) {
        if (_otaState == OTAState::IDLE) {
            request->send(403, "text/plain", "No update in progress");
            return;
        }

        const char* stateStr;
        switch(_otaState) {
            case OTAState::START: stateStr = "start"; break;
            case OTAState::PROGRESS: stateStr = "progress"; break;
            case OTAState::ERROR: stateStr = "error"; break;
            case OTAState::SUCCESS_WAITING_REBOOT: stateStr = "success"; break;
            default: stateStr = "idle"; break;
        }

        int percent = (_otaTotalBytes > 0) ? (_otaBytesWritten * 100) / _otaTotalBytes : 0;

        AsyncResponseStream *response = request->beginResponseStream("application/json");
        response->print("{\"status\":\""); response->print(stateStr); response->print("\",");
        char buf[96];
        snprintf(buf, sizeof(buf), "\"written\":%lu,\"total\":%lu,\"percent\":%d,", 
                 (unsigned long)_otaBytesWritten, (unsigned long)_otaTotalBytes, percent);
        response->print(buf);
        response->print("\"error\":\""); response->print(_otaErrorMsg); response->print("\"}");
        request->send(response);
    });

    _server->on("/update", HTTP_GET, [this](AsyncWebServerRequest *request){
        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving OTA Page to %s. FreeHeap: %u\r\n", request->client()->remoteIP().toString().c_str(), ESP.getFreeHeap());
        AsyncWebServerResponse *response = request->beginResponse(200, "text/html", OTA_PAGE_HTML_GZ, OTA_PAGE_HTML_GZ_SIZE);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    });

    _server->on("/update_prepare", HTTP_GET, [this](AsyncWebServerRequest *request){
        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving OTA Prepare to %s. FreeHeap: %u\r\n", request->client()->remoteIP().toString().c_str(), ESP.getFreeHeap());
        debugPrint(DebugFeature::WIFI_MANAGER, "Preparing OTA: Killing WebSerial...");
        if (forwardedSerial_ptr) forwardedSerial_ptr->enableWebSerial(false);
        request->send(200, "text/plain", "OK");
    });

    _server->on("/update", HTTP_POST, [this](AsyncWebServerRequest *request) {
        bool success = !Update.hasError();
        handleUpdateEnd(success); 
        request->send(200, "text/plain", success ? "OTA_SUCCESS" : "OTA_FAIL");
    }, [this](AsyncWebServerRequest *request, const String& filename, size_t index, uint8_t *data, size_t len, bool final) {
        if (!index) {
            handleUpdateStart();
            debugPrintf(DebugFeature::WIFI_MANAGER, "Web OTA Start: %s\r\n", filename.c_str());
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                handleUpdateError(Update.errorString());
            }
        }
        if (_otaInProgress) {
            if (Update.write(data, len) != len) {
                handleUpdateError(Update.errorString());
            }
            handleUpdateProgress(index + len, request->contentLength());
        }
        if (final) {
            if (_otaInProgress) {
                if (!Update.end(true)) {
                    handleUpdateError(Update.errorString());
                }
            }
        }
    });

    debugPrint(DebugFeature::WIFI_MANAGER,"WiFiManager Initialized with custom web OTA handler.");
}

void WiFiManager::handleOTA() {
    if (_otaNeedsDraw) {
        _otaNeedsDraw = false;
        if (_otaState == OTAState::ERROR) {
            drawUpdateScreen("OTA Error!", _otaProgress);
        } else if (_otaState == OTAState::SUCCESS_WAITING_REBOOT) {
            drawUpdateScreen("Success! Rebooting...", 100);
        } else if (_otaState == OTAState::START) {
            drawUpdateScreen("Update Started", 0);
        } else {
            drawUpdateScreen("Updating...", _otaProgress);
        }
    }

    if (_rebootRequestMillis > 0) {
        if (millis() - _rebootRequestMillis > 2000) {
            debugPrint(DebugFeature::WIFI_MANAGER, "Rebooting now...");
            ESP.restart();
        }
    }
}

bool WiFiManager::isOTAInProgress() const {
    return _otaInProgress;
}

void WiFiManager::WiFiGotIPWrapper(WiFiEvent_t event, WiFiEventInfo_t info) { if (_instance) _instance->handleWiFiGotIP(event, info); }
void WiFiManager::WiFiEventWrapper(WiFiEvent_t event, WiFiEventInfo_t info) { if (_instance) _instance->handleWiFiEvent(event, info); }

void WiFiManager::handleWiFiGotIP(WiFiEvent_t event, WiFiEventInfo_t info) {
    debugPrint(DebugFeature::WIFI_MANAGER,"WiFi connected");
    debugPrint(DebugFeature::WIFI_MANAGER,"IP address: ");
    char ipBuf[16];
    IPAddress ip(info.got_ip.ip_info.ip.addr);
    snprintf(ipBuf, sizeof(ipBuf), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    debugPrint(DebugFeature::WIFI_MANAGER, ipBuf);
    debugPrint(DebugFeature::WIFI_MANAGER,"RSSI: ");
    char rssiBuf[16];
    snprintf(rssiBuf, sizeof(rssiBuf), "%d", WiFi.RSSI());
    debugPrint(DebugFeature::WIFI_MANAGER, rssiBuf);
}

void WiFiManager::handleWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    debugPrintf(DebugFeature::WIFI_MANAGER,"[WiFi-event] event: %d\r\n", event);
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            _failedConnectionAttempts++;
            debugPrintf(DebugFeature::WIFI_MANAGER,"WiFi Disconnected. Attempt %d/%d...\r\n", _failedConnectionAttempts, MAX_WIFI_ATTEMPTS);
            if (_failedConnectionAttempts >= MAX_WIFI_ATTEMPTS) {
                debugPrint(DebugFeature::WIFI_MANAGER,"Max WiFi connection attempts reached. Disabling WiFi.");
                enableWiFi(false);
            }
            break;
        case ARDUINO_EVENT_WIFI_STA_START:
             debugPrint(DebugFeature::WIFI_MANAGER,"WiFi Station Started.");
             break;
        case ARDUINO_EVENT_WIFI_STA_GOT_IP: {
             _failedConnectionAttempts = 0;
             debugPrint(DebugFeature::WIFI_MANAGER,"Obtained IP address via generic handler: ");
             char ipBuf[16];
             IPAddress ip = WiFi.localIP();
             snprintf(ipBuf, sizeof(ipBuf), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
             debugPrint(DebugFeature::WIFI_MANAGER, ipBuf);
             break;
        }
       default: break;
     }
}

void WiFiManager::drawUpdateScreen(const char* message, int progress) {
    if (!_u8g2) return;
    
    bool acquiredMutex = false;
    if (_gameContext.displayMutex) {
        acquiredMutex = (xSemaphoreTake(_gameContext.displayMutex, pdMS_TO_TICKS(500)) == pdTRUE);
    }
    
    if (!acquiredMutex && _gameContext.displayMutex) return;
    
    _u8g2->setFont(FONT_SMALL);
    int fontH = _u8g2->getMaxCharHeight() + 2;
    _u8g2->firstPage();
    do {
      _u8g2->setCursor(0, fontH);
      _u8g2->print("SSID: ");
      _u8g2->print(_loaded_ssid);
      _u8g2->setCursor(0, fontH * 2);
      _u8g2->print("Ip: ");
      if (WiFi.status() == WL_CONNECTED) WiFi.localIP().printTo(*_u8g2);
      else _u8g2->print("Connecting...");
      _u8g2->setCursor(0, fontH * 3);
      _u8g2->print(message);
      char progressStr[20];
      snprintf(progressStr, sizeof(progressStr), "Progress: %d%%", progress);
      _u8g2->setCursor(0, fontH * 4);
      _u8g2->print(progressStr);
      
      int maxBarW = SCREEN_WIDTH - 8;
      int barWidth = map(progress, 0, 100, 0, maxBarW);
      _u8g2->drawFrame(4, SCREEN_HEIGHT - 9, maxBarW, 8);
      _u8g2->drawBox(4, SCREEN_HEIGHT - 9, barWidth, 8);
    } while (_u8g2->nextPage());
    
    if (acquiredMutex && _gameContext.displayMutex) {
        xSemaphoreGive(_gameContext.displayMutex);
    }
}

void WiFiManager::handleUpdateStart() {
    debugPrint(DebugFeature::WIFI_MANAGER, "OTA update started!");

    if (forwardedSerial_ptr) {
        forwardedSerial_ptr->enableWebSerial(false);
    }

    _otaInProgress = true;
    _otaProgress = 0;
    
    _otaState = OTAState::START;
    _otaBytesWritten = 0;
    _otaTotalBytes = 0;
    _otaErrorMsg[0] = '\0';
    _rebootRequestMillis = 0;
    _lastReportedProgress = 255;

    _otaNeedsDraw = true;
}

void WiFiManager::handleUpdateEnd(bool success) {
    if (success) {
        debugPrint(DebugFeature::WIFI_MANAGER, "OTA update finished! Waiting for reboot...");
        _otaState = OTAState::SUCCESS_WAITING_REBOOT;
        _rebootRequestMillis = millis(); 
        
        _otaNeedsDraw = true;
        _otaInProgress = true; 
    } else {
        debugPrint(DebugFeature::WIFI_MANAGER, "OTA update failed!");
        _otaState = OTAState::ERROR;
        _otaNeedsDraw = true;
        
        _otaInProgress = false; 
    }
}

void WiFiManager::handleUpdateProgress(uint32_t current, uint32_t final) {
    _otaState = OTAState::PROGRESS;
    _otaBytesWritten = current;
    _otaTotalBytes = final;

    uint8_t newProgress = (final > 0) ? (current * 100) / final : 0;

    if (newProgress != _lastReportedProgress) {
        _lastReportedProgress = newProgress;
        _otaProgress = newProgress;
        
        if (newProgress - _lastReportedProgress >= 10 || newProgress == 100) {
            debugPrintf(DebugFeature::WIFI_MANAGER, "OTA Progress: %u / %u (%d%%)\r\n", current, final, newProgress);
        }
        
        if (newProgress % 5 == 0 || newProgress == 100) { 
             _otaNeedsDraw = true;
        }
    }
}

void WiFiManager::handleUpdateError(const char* errorMsg) {
    _otaState = OTAState::ERROR;
    if (errorMsg) {
        strncpy(_otaErrorMsg, errorMsg, sizeof(_otaErrorMsg) - 1);
        _otaErrorMsg[sizeof(_otaErrorMsg) - 1] = '\0';
    }
    debugPrintf(DebugFeature::WIFI_MANAGER, "OTA Error: %s\r\n", _otaErrorMsg);
    _otaInProgress = false;

    if (forwardedSerial_ptr) {
        forwardedSerial_ptr->enableWebSerial(true);
    }
    
    _otaNeedsDraw = true;
}