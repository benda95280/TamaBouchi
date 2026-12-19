#include "MenuParametersScene.h"
#include "SceneManager.h"
#include "InputManager.h"
#include "Renderer.h"
#include <memory>
#include "GEM_u8g2.h"
#include "DialogKeys.h"
#include "GEMSelect.h"
#include "../../DebugUtils.h"
#include <WiFi.h>
#include "WiFiManager.h"
#include "GameStats.h"
#include "Localization.h"
#include "../../System/GameContext.h"
#include "../../GlobalMappings.h"

void MenuParametersScene::onWifiToggleClick() {
    if (_gameContext && _gameContext->wifiManager) {
        bool currentlyEnabled = _gameContext->wifiManager->isWiFiEnabledByUser();
        debugPrintf(DebugFeature::SCENES, "WiFi: Toggling state. Currently: %s\r\n", currentlyEnabled ? "Enabled" : "Disabled");
        _gameContext->wifiManager->enableWiFi(!currentlyEnabled);
        updateWiFiStatus();
    } else {
        debugPrint(DebugFeature::SCENES, "Error: WiFi Manager (via context) unavailable in onWifiToggleClick.");
    }
}

void MenuParametersScene::onResetTamaClick()
{
    debugPrint(DebugFeature::SCENES, "Resetting Tama Stats...");
    if (_gameContext && _gameContext->gameStats)
    {
        _gameContext->gameStats->clearPrefs();
        debugPrint(DebugFeature::SCENES, "Tama Stats reset and saved to default.");
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Error: GameStats (via context) unavailable in onResetTamaClick.");
    }
}
void MenuParametersScene::onResetSettingsClick()
{
    debugPrint(DebugFeature::SCENES, "Resetting WiFi Settings...");
    if (_gameContext && _gameContext->wifiManager)
        _gameContext->wifiManager->clearCredentials();
    else
        debugPrint(DebugFeature::SCENES, "Error: WiFiManager (via context) unavailable for clearCreds.");

    debugPrint(DebugFeature::SCENES, "Settings reset. Restart recommended.");
    updateWiFiStatus();
}
void MenuParametersScene::onResetAllClick()
{
    debugPrint(DebugFeature::SCENES, "Resetting ALL Data...");
    onResetTamaClick();
    onResetSettingsClick();
    debugPrint(DebugFeature::SCENES, "All data reset. Restart recommended.");
}
void MenuParametersScene::onLanguageSelectSave()
{
    debugPrintf(DebugFeature::SCENES, "Language selection saved. New lang enum: %d\r\n", (int)languageVariable);
    if (_gameContext && _gameContext->gameStats)
    {
        _gameContext->gameStats->setLanguage(languageVariable);
        _gameContext->gameStats->save();
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Error: GameStats (via context) unavailable in onLanguageSelectSave.");
    }
    if (_activeGemScene == this && menu)
    {
        onMenuEnter();
    }
}

SelectOptionByte languageOptions[] = {
    {"English", (byte)Language::ENGLISH},
    {"Francais", (byte)Language::FRENCH}};
const byte languageOptionsCount = sizeof(languageOptions) / sizeof(languageOptions[0]);

MenuParametersScene::MenuParametersScene()
    : GEMSceneBase(),
      menuPageWifi(""),
      menuPageReset(""),
      menuPageLanguage(""),
      menuItemWifiLink("", menuPageWifi),
      menuItemSsid("", ssidBuffer),
      menuItemPassword("Password", passwordBuffer),
      menuItemWifiStatus("", wifiStatusBuffer),
      menuItemWifiToggle("", invokeMember<MenuParametersScene, &MenuParametersScene::onWifiToggleClick>),
      menuItemResetLink("", menuPageReset),
      menuItemResetTama("", invokeMember<MenuParametersScene, &MenuParametersScene::onResetTamaClick>),
      menuItemResetSettings("", invokeMember<MenuParametersScene, &MenuParametersScene::onResetSettingsClick>),
      menuItemResetAll("", invokeMember<MenuParametersScene, &MenuParametersScene::onResetAllClick>),
      menuItemLanguageLink("", menuPageLanguage),
      languageSelect(languageOptionsCount, languageOptions, GEM_LOOP),
      languageVariable(Language::ENGLISH),
      menuItemLanguageSelect("", reinterpret_cast<byte &>(languageVariable), languageSelect, invokeMember<MenuParametersScene, &MenuParametersScene::onLanguageSelectSave>)
{
    static_assert(sizeof(Language) == sizeof(byte), "Language underlying type must match GEM byte");
    strncpy(ssidBuffer, "N/A", sizeof(ssidBuffer) - 1);
    ssidBuffer[sizeof(ssidBuffer) - 1] = '\0';
    strncpy(passwordBuffer, "********", sizeof(passwordBuffer) - 1);
    passwordBuffer[sizeof(passwordBuffer) - 1] = '\0';
    strncpy(wifiStatusBuffer, "N/A", sizeof(wifiStatusBuffer) - 1);
    wifiStatusBuffer[sizeof(wifiStatusBuffer) - 1] = '\0';
    wifiToggleBuffer[0] = '\0';
}

MenuParametersScene::~MenuParametersScene()
{
    debugPrint(DebugFeature::SCENES, "MenuParametersScene destroyed.");
}

void MenuParametersScene::onMenuSetup()
{
    _mainMenuPage.addMenuItem(menuItemWifiLink);
    _mainMenuPage.addMenuItem(menuItemResetLink);
    _mainMenuPage.addMenuItem(menuItemLanguageLink);
    
    menuPageWifi.addMenuItem(menuItemWifiToggle);
    menuItemWifiToggle.setReadonly();
    menuPageWifi.addMenuItem(menuItemWifiStatus);
    menuItemWifiStatus.setReadonly();
    menuPageWifi.addMenuItem(menuItemSsid);
    menuItemSsid.setReadonly();
    menuPageWifi.addMenuItem(menuItemPassword);
    menuItemPassword.setReadonly();
    menuPageWifi.setParentMenuPage(_mainMenuPage);

    menuPageReset.addMenuItem(menuItemResetTama);
    menuPageReset.addMenuItem(menuItemResetSettings);
    menuPageReset.addMenuItem(menuItemResetAll);
    menuPageReset.setParentMenuPage(_mainMenuPage);
    
    menuPageLanguage.addMenuItem(menuItemLanguageSelect);
    menuPageLanguage.setParentMenuPage(_mainMenuPage);
}

void MenuParametersScene::onRootCancel()
{
    if (_gameContext && _gameContext->sceneManager) {
        _gameContext->sceneManager->requestSetCurrentScene("MAIN");
    }
}

void MenuParametersScene::onMenuEnter()
{
    if (_gameContext && _gameContext->gameStats)
        languageVariable = _gameContext->gameStats->selectedLanguage;
    else
        debugPrint(DebugFeature::SCENES, "Error: GameStats (via context) unavailable in onEnter");

    _mainMenuPage.setTitle(loc(StringKey::PARAMS_TITLE));
    menuPageWifi.setTitle(loc(StringKey::PARAMS_SUB_WIFI));
    menuPageReset.setTitle(loc(StringKey::PARAMS_SUB_RESET));
    menuPageLanguage.setTitle(loc(StringKey::PARAMS_SUB_LANGUAGE));
    menuItemWifiLink.setTitle(loc(StringKey::PARAMS_SUB_WIFI));
    menuItemResetLink.setTitle(loc(StringKey::PARAMS_SUB_RESET));
    menuItemLanguageLink.setTitle(loc(StringKey::PARAMS_SUB_LANGUAGE));
    
    menuItemSsid.setTitle(loc(StringKey::PARAMS_WIFI_SSID));
    menuItemPassword.setTitle(loc(StringKey::PARAMS_WIFI_PASSWORD));
    menuItemWifiStatus.setTitle(loc(StringKey::PARAMS_WIFI_STATUS));
    menuItemResetTama.setTitle(loc(StringKey::PARAMS_RESET_TAMA));
    menuItemResetSettings.setTitle(loc(StringKey::PARAMS_RESET_SETTINGS));
    menuItemResetAll.setTitle(loc(StringKey::PARAMS_RESET_ALL));
    menuItemLanguageSelect.setTitle(loc(StringKey::PARAMS_LANG_SELECT));

    updateWiFiStatus();
}

void MenuParametersScene::updateWiFiStatus()
{
    if (_gameContext && _gameContext->wifiManager)
    {
        bool enabledByUser = _gameContext->wifiManager->isWiFiEnabledByUser();
        if (enabledByUser) {
            snprintf(wifiToggleBuffer, sizeof(wifiToggleBuffer), "%s", loc(StringKey::WIFI_STATUS_ENABLED));
        } else {
            snprintf(wifiToggleBuffer, sizeof(wifiToggleBuffer), "%s", loc(StringKey::WIFI_STATUS_DISABLED));
        }
        menuItemWifiToggle.setTitle(wifiToggleBuffer);

        strncpy(ssidBuffer, _gameContext->wifiManager->getSSID(), sizeof(ssidBuffer) - 1);
        ssidBuffer[sizeof(ssidBuffer) - 1] = '\0';
        wl_status_t status = WiFi.status();
        if (!enabledByUser) {
            strncpy(wifiStatusBuffer, loc(StringKey::WIFI_STATUS_DISABLED), sizeof(wifiStatusBuffer) - 1);
        } else if (status == WL_CONNECTED) {
            IPAddress ip = WiFi.localIP();
            snprintf(wifiStatusBuffer, sizeof(wifiStatusBuffer), "Conn: %u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        } else if (status == WL_DISCONNECTED || status == WL_IDLE_STATUS) {
            strncpy(wifiStatusBuffer, loc(StringKey::WIFI_STATUS_DISCONNECTED), sizeof(wifiStatusBuffer) - 1);
        } else if (status == WL_CONNECT_FAILED) {
            strncpy(wifiStatusBuffer, loc(StringKey::WIFI_STATUS_CONNECT_FAIL), sizeof(wifiStatusBuffer) - 1);
        } else if (status == WL_CONNECTION_LOST) {
            strncpy(wifiStatusBuffer, loc(StringKey::WIFI_STATUS_CONN_LOST), sizeof(wifiStatusBuffer) - 1);
        } else if (status == WL_NO_SSID_AVAIL) {
            strncpy(wifiStatusBuffer, loc(StringKey::WIFI_STATUS_NO_SSID), sizeof(wifiStatusBuffer) - 1);
        } else {
            strncpy(wifiStatusBuffer, loc(StringKey::WIFI_STATUS_CONNECTING), sizeof(wifiStatusBuffer) - 1);
        }
        wifiStatusBuffer[sizeof(wifiStatusBuffer) - 1] = '\0';
    }
    else
    {
        strncpy(wifiStatusBuffer, "Error", sizeof(wifiStatusBuffer) - 1);
        wifiStatusBuffer[sizeof(wifiStatusBuffer) - 1] = '\0';
        strncpy(wifiToggleBuffer, "WiFi N/A", sizeof(wifiToggleBuffer) - 1);
        wifiToggleBuffer[sizeof(wifiToggleBuffer) - 1] = '\0';
    }
}
