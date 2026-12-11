#ifndef MENU_PARAMETERS_SCENE_H
#define MENU_PARAMETERS_SCENE_H

#include "../GEMSceneBase.h"
#include <vector>
#include <memory>
#include "GEM_u8g2.h"
#include "Localization.h"

class MenuParametersScene : public GEMSceneBase {
public:
    MenuParametersScene();
    ~MenuParametersScene() override;

    void registerSceneInputs() override;

protected:
    void onMenuSetup() override;
    void onMenuEnter() override;

private:
    // Action Callbacks
    void onResetTamaClick();
    void onResetSettingsClick();
    void onResetAllClick();
    void onLanguageSelectSave();
    void onWifiToggleClick();

    // Static Callback Wrappers
    static void menuResetTamaCallbackWrapper();
    static void menuResetSettingsCallbackWrapper();
    static void menuResetAllCallbackWrapper();
    static void menuLanguageSelectCallbackWrapper();
    static void menuWifiToggleCallbackWrapper();

    // Status Update Helpers
    void updateWiFiStatus();

    // --- Menu Pages ---
    GEMPage menuPageWifi;
    GEMPage menuPageReset;
    GEMPage menuPageLanguage;

    // --- WiFi Submenu ---
    GEMItem menuItemWifiLink;
    char ssidBuffer[33];
    char passwordBuffer[16];
    char wifiStatusBuffer[40];
    char wifiToggleBuffer[20];
    GEMItem menuItemSsid;
    GEMItem menuItemPassword;
    GEMItem menuItemWifiStatus;
    GEMItem menuItemWifiToggle;

    // --- Reset Submenu ---
    GEMItem menuItemResetLink;
    GEMItem menuItemResetTama;
    GEMItem menuItemResetSettings;
    GEMItem menuItemResetAll;

    // --- Language Submenu ---
    GEMItem menuItemLanguageLink;
    GEMSelect languageSelect;
    Language languageVariable;
    GEMItem menuItemLanguageSelect;
};

#endif // MENU_PARAMETERS_SCENE_H