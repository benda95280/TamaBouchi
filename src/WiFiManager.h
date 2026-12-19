#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <esp_wifi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <U8g2lib.h> // For drawing OTA status
#include <Preferences.h> // Include Preferences
#include "DebugUtils.h"   // Using debug system instead of SerialForwarder
#include "GlobalMappings.h"
#include <WiFi.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Forward declarations
class Print;
class GameStats; // Forward declare GameStats
struct GameContext; // Forward declare GameContext for mutex access

// Define keys for WiFi Preferences
#define PREF_WIFI_NAMESPACE "WiFiConfig"
#define PREF_KEY_WIFI_SSID "ssid"
#define PREF_KEY_WIFI_PWD "password"
#define PREF_KEY_WIFI_ENABLED "wifi_enabled"

enum class OTAState {
    IDLE,
    START,
    PROGRESS,
    ERROR,
    SUCCESS_WAITING_REBOOT
};

class WiFiManager {
public:
    WiFiManager(Preferences& preferences, GameContext& context);
    void init(const char* default_ssid, const char* default_password, AsyncWebServer* server, U8G2* u8g2, const char* ota_password, GameStats* gameStats);
    [[nodiscard]] bool isOTAInProgress() const;
    void saveCredentials(const char* ssid, const char* password);
    void clearCredentials();
    [[nodiscard]] const char* getSSID() const { return _loaded_ssid; }
    [[nodiscard]] const char* getPassword() const { return _loaded_password; }

    void enableWiFi(bool enable);
    [[nodiscard]] bool isWiFiEnabledByUser() const { return _wifiEnabledByUser.load(std::memory_order_acquire); }
    void handleOTA();

    void setEmergencyMode(bool emergencyMode) { _emergencyMode = emergencyMode; }

    [[nodiscard]] bool isOTAAuthorized(const AsyncWebServerRequest* request) const;
    [[nodiscard]] bool ensureOTAAuthorized(AsyncWebServerRequest* request) const;


private:
    Preferences& _prefs; // Store reference to Preferences object
    GameContext& _gameContext; // Reference to GameContext for mutex access
    GameStats* _gameStats = nullptr; // Member to hold the GameStats pointer

    char _loaded_ssid[33] = "";
    char _loaded_password[65] = "";
    const char* _default_ssid = nullptr;
    const char* _default_password = nullptr;
    const char* _ota_password = nullptr;
    std::atomic<bool> _wifiEnabledByUser{true};
    bool _emergencyMode = false;
    std::atomic<uint8_t> _failedConnectionAttempts{0};
    static const uint8_t MAX_WIFI_ATTEMPTS = 5;
    std::atomic<unsigned long> _nextRetryMillis{0};
    static constexpr unsigned long WIFI_RETRY_BACKOFF_MS = ONE_MINUTE_MS;

    AsyncWebServer* _server = nullptr;
    U8G2* _u8g2 = nullptr;

    mutable portMUX_TYPE _otaMux = portMUX_INITIALIZER_UNLOCKED;
    bool _otaInProgress = false;
    uint8_t _otaProgress = 0;
    bool _otaNeedsDraw = false; // NEW: To safely trigger drawing on the main thread
    uint8_t _lastReportedProgress = 255; // NEW: To throttle logs

    OTAState _otaState = OTAState::IDLE;
    size_t _otaBytesWritten = 0;
    size_t _otaTotalBytes = 0;
    char _otaErrorMsg[64] = "";
    unsigned long _rebootRequestMillis = 0; // 0 means no reboot pending

    static WiFiManager* _instance;

    static void WiFiEventWrapper(WiFiEvent_t event, WiFiEventInfo_t info);

    void handleWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info);
    void drawUpdateScreen(const char* message, int progress);
    void loadCredentials();
    void startConnection();

    void handleUpdateStart();
    void handleUpdateEnd(bool success);
    void handleUpdateProgress(uint32_t current, uint32_t final);
    void handleUpdateError(const char* errorMsg);

    static constexpr const char* OTA_AUTH_USERNAME = "admin";
    static constexpr const char* OTA_AUTH_REALM = "TamaBouchi OTA";
};

#endif // WIFI_MANAGER_H