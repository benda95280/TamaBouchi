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
#include "SerialCommandHandler.h"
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

    struct JsonWriter {
        char* buf;
        size_t cap;
        size_t pos = 0;

        void str(const char* s) {
            if (!s || pos + 1 >= cap) return;
            size_t len = strlen(s);
            size_t avail = cap - 1 - pos;
            if (len > avail) len = avail;
            memcpy(buf + pos, s, len);
            pos += len;
        }
        void ch(char c) {
            if (pos + 1 < cap) buf[pos++] = c;
        }
        void u32(uint32_t v) {
            char tmp[12];
            fast_itoa_u32(tmp, v);
            str(tmp);
        }
        void twoDigits(uint32_t v) {
            if (v < 10) ch('0');
            u32(v);
        }
        void ip(const IPAddress& a) {
            u32(a[0]); ch('.'); u32(a[1]); ch('.'); u32(a[2]); ch('.'); u32(a[3]);
        }
        void fixed2(float val) {
            int scaled = static_cast<int>(roundf(val * 100.0f));
            if (scaled < 0) { ch('-'); scaled = -scaled; }
            u32(static_cast<uint32_t>(scaled / 100));
            ch('.');
            twoDigits(static_cast<uint32_t>(scaled % 100));
        }
        void finish() { buf[pos] = '\0'; }
    };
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
        if (_default_ssid) {
            strncpy(_loaded_ssid, _default_ssid, sizeof(_loaded_ssid) - 1);
            _loaded_ssid[sizeof(_loaded_ssid) - 1] = '\0';
        }
    }
    if (strlen(_loaded_password) == 0) {
        if (_default_password) {
            strncpy(_loaded_password, _default_password, sizeof(_loaded_password) - 1);
            _loaded_password[sizeof(_loaded_password) - 1] = '\0';
        }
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
    if (!ssid) return;
    const char* safePwd = password ? password : "";
    if (_prefs.begin(PREF_WIFI_NAMESPACE, false)) {
        _prefs.putString(PREF_KEY_WIFI_SSID, ssid);
        _prefs.putString(PREF_KEY_WIFI_PWD, safePwd);
        _prefs.end();
        debugPrint(DebugFeature::WIFI_MANAGER,"WiFi credentials saved to Preferences.");
        strncpy(_loaded_ssid, ssid, sizeof(_loaded_ssid) - 1);
        _loaded_ssid[sizeof(_loaded_ssid) - 1] = '\0';
        strncpy(_loaded_password, safePwd, sizeof(_loaded_password) - 1);
        _loaded_password[sizeof(_loaded_password) - 1] = '\0';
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
        if (_default_ssid) {
            strncpy(_loaded_ssid, _default_ssid, sizeof(_loaded_ssid) - 1);
            _loaded_ssid[sizeof(_loaded_ssid) - 1] = '\0';
        } else {
            _loaded_ssid[0] = '\0';
        }
        if (_default_password) {
            strncpy(_loaded_password, _default_password, sizeof(_loaded_password) - 1);
            _loaded_password[sizeof(_loaded_password) - 1] = '\0';
        } else {
            _loaded_password[0] = '\0';
        }
        enableWiFi(false);
    } else {
        debugPrint(DebugFeature::WIFI_MANAGER,"Failed to open WiFi preferences for clearing.");
    }
}

void WiFiManager::startConnection() {
    _failedConnectionAttempts = 0;
    _nextRetryMillis = 0;
    if (!_wifiEnabledByUser) {
        debugPrint(DebugFeature::WIFI_MANAGER,"Cannot start WiFi connection: Disabled by user preference.");
        return;
    }
    if (strlen(_loaded_ssid) == 0) {
        debugPrint(DebugFeature::WIFI_MANAGER,"Cannot start WiFi connection: SSID is empty.");
        enableWiFi(false);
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

    // Tell Arduino's WiFiGenericClass not to overwrite sdkconfig RX/TX buffer counts
    // (Dynamic TX remains active via CONFIG_ESP_WIFI_TX_BUFFER_TYPE=1 in sdkconfig).
    WiFi.useStaticBuffers(true);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);

    WiFi.onEvent(WiFiEventWrapper);

    startConnection();

    _server->on("/", HTTP_GET, [this](AsyncWebServerRequest *request) {
        if (_emergencyMode) {
            request->redirect("/update");
            return;
        }

        IPAddress clientIp = request->client()->remoteIP();
        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving Home Page to %u.%u.%u.%u. FreeHeap: %lu\r\n",
                    clientIp[0], clientIp[1], clientIp[2], clientIp[3], static_cast<unsigned long>(ESP.getFreeHeap()));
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
            int mins = static_cast<int>(strtol(request->getParam("mins", true)->value().c_str(), nullptr, 10));
            float fraction = (float)mins / 1440.0f;
            if (_gameStats) _gameStats->setTimeOfDay(fraction);
            request->send(200, "text/plain", "OK");
        } else {
            request->send(400, "text/plain", "Missing mins parameter");
        }
    });

    _server->on("/stats", HTTP_GET, [this](AsyncWebServerRequest *request){
        static unsigned long lastStatsLogMs = 0;
        unsigned long now = millis();
        if (now - lastStatsLogMs >= 30000UL) {
            lastStatsLogMs = now;
            IPAddress clientIp = request->client()->remoteIP();
            debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving JSON Stats to %u.%u.%u.%u. FreeHeap: %lu\r\n",
                        clientIp[0], clientIp[1], clientIp[2], clientIp[3], static_cast<unsigned long>(ESP.getFreeHeap()));
        }
        if (ESP.getFreeHeap() < 8192) {
            request->send(503, "text/plain", "Low Memory");
            return;
        }

        char jsonBuf[1152];
        JsonWriter jw{jsonBuf, sizeof(jsonBuf), 0};

        unsigned long sec = now / 1000, min = sec / 60, hr = min / 60;
        const WakeUpInfo& wu = _gameContext.lastWakeUpInfo;

        jw.str("{\"uptime\":\"");
        jw.u32(hr); jw.ch(':'); jw.twoDigits(min % 60); jw.ch(':'); jw.twoDigits(sec % 60);

        jw.str("\",\"heap_free\":"); jw.u32(ESP.getFreeHeap());
        jw.str(",\"heap_min\":"); jw.u32(ESP.getMinFreeHeap());
        jw.str(",\"heap_total\":"); jw.u32(ESP.getHeapSize());

        if (WiFi.status() == WL_CONNECTED) {
            jw.str(",\"wifi_status\":\"Connected\",\"wifi_ip\":\"");
            jw.ip(WiFi.localIP());
            jw.str("\",");
        } else {
            jw.str(",\"wifi_status\":\"Disconnected\",\"wifi_ip\":\"N/A\",");
        }

        jw.str("\"build_date\":\""); jw.str(__DATE__); jw.ch(' '); jw.str(__TIME__);
        jw.str("\",\"boot_type\":\""); jw.str(bootTypeToString(wu)); jw.str("\",");

        if (wu.wasWakeUpFromDeepSleep && wu.sleepDurationMinutes > 0) {
            jw.str("\"sleep_duration\":\"");
            jw.u32(wu.sleepDurationMinutes / 60); jw.str("h ");
            jw.u32(wu.sleepDurationMinutes % 60); jw.str("m\",");
        } else {
            jw.str("\"sleep_duration\":\"-\",");
        }

        if (_gameStats) {
            GameStats* gs = _gameStats;

            jw.str("\"stat_age\":"); jw.u32(gs->age);
            jw.str(",\"stat_weight\":"); jw.u32(gs->weight);
            jw.str(",\"stat_health\":"); jw.u32(gs->health);
            jw.str(",\"stat_happy\":"); jw.u32(gs->getModifiedHappiness());
            jw.str(",\"stat_hunger\":"); jw.u32(gs->hunger);
            jw.str(",\"stat_fatigue\":"); jw.u32(gs->fatigue);
            jw.str(",\"stat_dirty\":"); jw.u32(gs->dirty);
            jw.str(",\"stat_sickness\":\""); jw.str(gs->getSicknessString()); jw.str("\",");

            if (gs->isSick() && gs->sicknessEndTime > 0 && static_cast<long>(gs->sicknessEndTime - now) > 0) {
                long rem = static_cast<long>(gs->sicknessEndTime - now) / 60000;
                jw.str("\"stat_sickness_end\":\"in ");
                jw.u32(rem > 0 ? static_cast<uint32_t>(rem) : 0u);
                jw.str(" min\",");
            } else {
                jw.str("\"stat_sickness_end\":\"N/A\",");
            }

            jw.str("\"stat_lang\":\"");
            jw.str(gs->selectedLanguage == Language::FRENCH ? "French" : "English");
            jw.str("\",\"stat_money\":"); jw.u32(gs->money);
            jw.str(",\"stat_points\":"); jw.u32(gs->points);
            jw.str(",\"stat_playtime\":\"");
            jw.u32(gs->playingTimeMinutes / 60); jw.str("h ");
            jw.u32(gs->playingTimeMinutes % 60); jw.str("m\",");

            jw.str("\"stat_health_max\":100,\"stat_happy_max\":100,\"stat_hunger_max\":100,\"stat_fatigue_max\":100,\"stat_dirty_max\":100,\"stat_poops_max\":3,");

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

            float dayFraction = gs->getTimeOfDayFraction();
            int hours = static_cast<int>(dayFraction * 24.0f);
            int mins = static_cast<int>((dayFraction * 24.0f - hours) * 60.0f);
            int totalMins = hours * 60 + mins;

            jw.str("\"stat_runtime\":\"");
            jw.u32(rtHr); jw.str("h "); jw.u32(rtMin % 60); jw.str("m\",");

            jw.str("\"stat_ingame_days\":"); jw.u32(gs->getInGameDays());
            jw.str(",\"stat_timeofday\":\"");
            jw.twoDigits(static_cast<uint32_t>(hours)); jw.ch(':'); jw.twoDigits(static_cast<uint32_t>(mins));

            jw.str("\",\"stat_timeofday_mins\":"); jw.u32(static_cast<uint32_t>(totalMins));
            jw.str(",\"time_frozen\":"); jw.str(gs->isTimeFrozen ? "true" : "false");
            jw.str(",\"stat_prequel\":\""); jw.str(prequelStr);
            jw.str("\",\"stat_sleeping\":\""); jw.str(gs->isSleeping ? "Yes" : "No");
            jw.str("\",\"stat_weather\":\""); jw.str(WeatherManager::weatherTypeToString(gs->currentWeather));
            jw.str("\",\"stat_moon_phase\":\""); jw.str(gs->getMoonPhaseString()); jw.str("\",");

            long remainingWeatherMs = static_cast<long>(gs->nextWeatherChangeTime) - static_cast<long>(now);
            if (remainingWeatherMs <= 0) {
                jw.str("\"stat_weather_next\":\"Changing...\",");
            } else {
                jw.str("\"stat_weather_next\":\"in ");
                jw.u32(static_cast<uint32_t>(remainingWeatherMs / 60000));
                jw.str(" min\",");
            }

            if (_gameContext.weatherManager) {
                char effectsBuf[64];
                _gameContext.weatherManager->getActiveEffectsString(effectsBuf, sizeof(effectsBuf));
                jw.str("\"stat_wind\":");
                jw.fixed2(_gameContext.weatherManager->getActualWindFactor());
                jw.str(",\"stat_active_effects\":\"");
                jw.str(effectsBuf);
                jw.str("\",");
            }

            jw.str("\"stat_poops\":"); jw.u32(gs->poopCount);
            jw.str(",\"stat_bg_seed\":"); jw.u32(gs->backgroundSeed);
            jw.str(",\"stat_flappy_coins\":"); jw.u32(gs->FlappyTuckCoins);
            jw.str(",\"stat_flappy_highscore\":"); jw.u32(gs->FlappyTuckHighScore);
            jw.ch('}');
        } else {
            jw.str("\"stat_age\":-1}");
        }

        jw.finish();
        request->send(200, "application/json", jsonBuf);
    });

    _server->on("/webserial/commands", HTTP_GET, [](AsyncWebServerRequest *request) {
        char jsonBuf[768];
        JsonWriter jw{jsonBuf, sizeof(jsonBuf), 0};
        jw.ch('[');
        const size_t count = SerialCommandHandler::getCommandCount();
        for (size_t i = 0; i < count; ++i) {
            const char* name = SerialCommandHandler::getCommandName(i);
            if (!name) continue;
            if (i > 0) jw.ch(',');
            jw.ch('"');
            jw.str(name);
            jw.ch('"');
        }
        jw.ch(']');
        jw.finish();
        request->send(200, "application/json", jsonBuf);
    });

    _server->on("/update_status", HTTP_GET, [this](AsyncWebServerRequest *request) {
        if (!ensureOTAAuthorized(request)) return;

        OTAState stateSnap;
        size_t writtenSnap;
        size_t totalSnap;
        char errorSnap[sizeof(_otaErrorMsg)];
        portENTER_CRITICAL(&_otaMux);
        stateSnap = _otaState;
        writtenSnap = _otaBytesWritten;
        totalSnap = _otaTotalBytes;
        memcpy(errorSnap, _otaErrorMsg, sizeof(errorSnap));
        portEXIT_CRITICAL(&_otaMux);
        errorSnap[sizeof(errorSnap) - 1] = '\0';

        if (stateSnap == OTAState::IDLE) {
            request->send(403, "text/plain", "No update in progress");
            return;
        }

        const char* stateStr = "idle";
        switch (stateSnap) {
            case OTAState::START: stateStr = "start"; break;
            case OTAState::PROGRESS: stateStr = "progress"; break;
            case OTAState::ERROR: stateStr = "error"; break;
            case OTAState::SUCCESS_WAITING_REBOOT: stateStr = "success"; break;
            default: stateStr = "idle"; break;
        }

        int percent = (totalSnap > 0) ? static_cast<int>((static_cast<uint64_t>(writtenSnap) * 100ULL) / totalSnap) : 0;

        char jsonBuf[192];
        JsonWriter jw{jsonBuf, sizeof(jsonBuf), 0};
        jw.str("{\"status\":\""); jw.str(stateStr);
        jw.str("\",\"written\":"); jw.u32(static_cast<uint32_t>(writtenSnap));
        jw.str(",\"total\":"); jw.u32(static_cast<uint32_t>(totalSnap));
        jw.str(",\"percent\":"); jw.u32(static_cast<uint32_t>(percent));
        jw.str(",\"error\":\""); jw.str(errorSnap);
        jw.str("\"}");
        jw.finish();
        request->send(200, "application/json", jsonBuf);
    });

    _server->on("/update", HTTP_GET, [this](AsyncWebServerRequest *request){
        if (!ensureOTAAuthorized(request)) return;
        IPAddress clientIp = request->client()->remoteIP();
        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving OTA Page to %u.%u.%u.%u. FreeHeap: %lu\r\n",
                    clientIp[0], clientIp[1], clientIp[2], clientIp[3], static_cast<unsigned long>(ESP.getFreeHeap()));
        AsyncWebServerResponse *response = request->beginResponse(200, "text/html", OTA_PAGE_HTML_GZ, OTA_PAGE_HTML_GZ_SIZE);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    });

    _server->on("/update_prepare", HTTP_GET, [this](AsyncWebServerRequest *request){
        if (!ensureOTAAuthorized(request)) return;
        IPAddress clientIp = request->client()->remoteIP();
        debugPrintf(DebugFeature::WIFI_MANAGER, "HTTP: Serving OTA Prepare to %u.%u.%u.%u. FreeHeap: %lu\r\n",
                    clientIp[0], clientIp[1], clientIp[2], clientIp[3], static_cast<unsigned long>(ESP.getFreeHeap()));
        debugPrint(DebugFeature::WIFI_MANAGER, "Preparing OTA: Killing WebSerial...");
        if (forwardedSerial_ptr) forwardedSerial_ptr->enableWebSerial(false);
        request->send(200, "text/plain", "OK");
    });

    _server->on("/update", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!ensureOTAAuthorized(request)) return;
        bool success = !Update.hasError();
        handleUpdateEnd(success); 
        request->send(200, "text/plain", success ? "OTA_SUCCESS" : "OTA_FAIL");
    }, [this](AsyncWebServerRequest *request, const String& filename, size_t index, uint8_t *data, size_t len, bool final) {
        // Upload chunks run before onRequest, so reject unauthorized transfers before writing flash.
        if (!isOTAAuthorized(request)) return;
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

bool WiFiManager::isOTAAuthorized(const AsyncWebServerRequest* request) const {
    if (!_ota_password || _ota_password[0] == '\0') {
        return true;
    }
    return request && request->authenticate(OTA_AUTH_USERNAME, _ota_password, OTA_AUTH_REALM);
}

bool WiFiManager::ensureOTAAuthorized(AsyncWebServerRequest* request) const {
    if (isOTAAuthorized(request)) {
        return true;
    }
    if (request) {
        debugPrint(DebugFeature::WIFI_MANAGER, "HTTP: Unauthorized OTA request blocked.");
        request->requestAuthentication(OTA_AUTH_REALM, true);
    }
    return false;
}

void WiFiManager::handleOTA() {
    if (_wifiEnabledByUser && _nextRetryMillis != 0 && static_cast<long>(millis() - _nextRetryMillis) >= 0) {
        startConnection();
    }

    bool needsDraw = false;
    OTAState stateSnap = OTAState::IDLE;
    uint8_t progressSnap = 0;
    unsigned long rebootReqMs = 0;
    portENTER_CRITICAL(&_otaMux);
    if (_otaNeedsDraw) {
        needsDraw = true;
        _otaNeedsDraw = false;
        stateSnap = _otaState;
        progressSnap = _otaProgress;
    }
    rebootReqMs = _rebootRequestMillis;
    portEXIT_CRITICAL(&_otaMux);

    if (needsDraw) {
        if (stateSnap == OTAState::ERROR) {
            drawUpdateScreen("OTA Error!", progressSnap);
        } else if (stateSnap == OTAState::SUCCESS_WAITING_REBOOT) {
            drawUpdateScreen("Success! Rebooting...", 100);
        } else if (stateSnap == OTAState::START) {
            drawUpdateScreen("Update Started", 0);
        } else {
            drawUpdateScreen("Updating...", progressSnap);
        }
    }

    if (rebootReqMs > 0) {
        if (millis() - rebootReqMs > 2000) {
            debugPrint(DebugFeature::WIFI_MANAGER, "Rebooting now...");
            ESP.restart();
        }
    }
}

bool WiFiManager::isOTAInProgress() const {
    portENTER_CRITICAL(&_otaMux);
    bool inProgress = _otaInProgress;
    portEXIT_CRITICAL(&_otaMux);
    return inProgress;
}

void WiFiManager::WiFiEventWrapper(WiFiEvent_t event, WiFiEventInfo_t info) { if (_instance) _instance->handleWiFiEvent(event, info); }

void WiFiManager::handleWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    debugPrintf(DebugFeature::WIFI_MANAGER,"[WiFi-event] event: %d\r\n", event);
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
            uint8_t reason = info.wifi_sta_disconnected.reason;
            const char* reasonName = WiFi.STA.disconnectReasonName(static_cast<wifi_err_reason_t>(reason));
            _failedConnectionAttempts++;
            debugPrintf(DebugFeature::WIFI_MANAGER,
                        "WiFi Disconnected (reason=%u: %s). Attempt %d/%d...\r\n",
                        static_cast<unsigned>(reason),
                        reasonName ? reasonName : "UNKNOWN",
                        _failedConnectionAttempts, MAX_WIFI_ATTEMPTS);
            if (_wifiEnabledByUser && _failedConnectionAttempts >= MAX_WIFI_ATTEMPTS && _nextRetryMillis == 0) {
                debugPrint(DebugFeature::WIFI_MANAGER, "Max fast WiFi attempts reached; retrying in 60s (preference kept ENABLED).");
                WiFi.disconnect(false);
                _nextRetryMillis = millis() + WIFI_RETRY_BACKOFF_MS;
            }
            break;
        }
        case ARDUINO_EVENT_WIFI_STA_START:
             debugPrint(DebugFeature::WIFI_MANAGER,"WiFi Station Started.");
             break;
        case ARDUINO_EVENT_WIFI_STA_GOT_IP: {
             _failedConnectionAttempts = 0;
             _nextRetryMillis = 0;
             IPAddress ip(info.got_ip.ip_info.ip.addr);
             debugPrintf(DebugFeature::WIFI_MANAGER, "WiFi connected | IP: %u.%u.%u.%u | RSSI: %d\r\n",
                         ip[0], ip[1], ip[2], ip[3], WiFi.RSSI());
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

    portENTER_CRITICAL(&_otaMux);
    _otaInProgress = true;
    _otaProgress = 0;
    _otaState = OTAState::START;
    _otaBytesWritten = 0;
    _otaTotalBytes = 0;
    _otaErrorMsg[0] = '\0';
    _rebootRequestMillis = 0;
    _lastReportedProgress = 255;
    _otaNeedsDraw = true;
    portEXIT_CRITICAL(&_otaMux);
}

void WiFiManager::handleUpdateEnd(bool success) {
    if (success) {
        debugPrint(DebugFeature::WIFI_MANAGER, "OTA update finished! Waiting for reboot...");
        unsigned long now = millis();
        portENTER_CRITICAL(&_otaMux);
        _otaState = OTAState::SUCCESS_WAITING_REBOOT;
        _rebootRequestMillis = now;
        _otaNeedsDraw = true;
        _otaInProgress = true;
        portEXIT_CRITICAL(&_otaMux);
    } else {
        debugPrint(DebugFeature::WIFI_MANAGER, "OTA update failed!");
        portENTER_CRITICAL(&_otaMux);
        _otaState = OTAState::ERROR;
        _otaNeedsDraw = true;
        _otaInProgress = false;
        portEXIT_CRITICAL(&_otaMux);
        if (forwardedSerial_ptr) {
            forwardedSerial_ptr->enableWebSerial(true);
        }
    }
}

void WiFiManager::handleUpdateProgress(uint32_t current, uint32_t final) {
    uint8_t newProgress = (final > 0) ? static_cast<uint8_t>((static_cast<uint64_t>(current) * 100ULL) / final) : 0;
    bool shouldLog = false;

    portENTER_CRITICAL(&_otaMux);
    _otaState = OTAState::PROGRESS;
    _otaBytesWritten = current;
    _otaTotalBytes = final;

    if (newProgress != _otaProgress) {
        _otaProgress = newProgress;

        if (_lastReportedProgress == 255 || newProgress >= _lastReportedProgress + 10 || newProgress == 100) {
            _lastReportedProgress = newProgress;
            shouldLog = true;
        }

        if (newProgress % 5 == 0 || newProgress == 100) {
            _otaNeedsDraw = true;
        }
    }
    portEXIT_CRITICAL(&_otaMux);

    if (shouldLog) {
        debugPrintf(DebugFeature::WIFI_MANAGER, "OTA Progress: %u / %u (%d%%)\r\n", current, final, newProgress);
    }
}

void WiFiManager::handleUpdateError(const char* errorMsg) {
    char errorCopy[sizeof(_otaErrorMsg)];
    portENTER_CRITICAL(&_otaMux);
    _otaState = OTAState::ERROR;
    if (errorMsg) {
        strncpy(_otaErrorMsg, errorMsg, sizeof(_otaErrorMsg) - 1);
        _otaErrorMsg[sizeof(_otaErrorMsg) - 1] = '\0';
    }
    memcpy(errorCopy, _otaErrorMsg, sizeof(errorCopy));
    _otaInProgress = false;
    _otaNeedsDraw = true;
    portEXIT_CRITICAL(&_otaMux);
    errorCopy[sizeof(errorCopy) - 1] = '\0';

    debugPrintf(DebugFeature::WIFI_MANAGER, "OTA Error: %s\r\n", errorCopy);

    if (forwardedSerial_ptr) {
        forwardedSerial_ptr->enableWebSerial(true);
    }
}