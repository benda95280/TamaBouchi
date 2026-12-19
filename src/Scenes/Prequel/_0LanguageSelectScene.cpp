#include "_0LanguageSelectScene.h"
#include "SceneManager.h"
#include "Renderer.h"
#include "GameStats.h" 
#include <GEM_u8g2.h>
#include <GEMSelect.h>
#include "../../DebugUtils.h"
#include "../../System/GameContext.h" 

SelectOptionByte prequelLanguageOptions[] = {
    {"English", (byte)Language::ENGLISH},
    {"Francais", (byte)Language::FRENCH}
};
const byte prequelLanguageOptionsCount = sizeof(prequelLanguageOptions) / sizeof(prequelLanguageOptions[0]);

_0LanguageSelectScene::_0LanguageSelectScene()
    : GEMSceneBase(), 
      languageSelect(prequelLanguageOptionsCount, prequelLanguageOptions, GEM_LOOP),
      menuItemLanguageSelect("", reinterpret_cast<byte&>(languageVariable), languageSelect,
                             invokeMember<_0LanguageSelectScene, &_0LanguageSelectScene::onLanguageSelectChange>),
      menuItemConfirm("", invokeMember<_0LanguageSelectScene, &_0LanguageSelectScene::onLanguageConfirm>) 
{
    static_assert(sizeof(Language) == sizeof(byte), "Language underlying type must match GEM byte");
    languageVariable = Language::ENGLISH; 
    debugPrint(DebugFeature::SCENES, "_0LanguageSelectScene constructor");
}

_0LanguageSelectScene::~_0LanguageSelectScene() {
    debugPrint(DebugFeature::SCENES, "_0LanguageSelectScene destroyed");
}

void _0LanguageSelectScene::onMenuSetup() {
    _mainMenuPage.addMenuItem(menuItemLanguageSelect);
    _mainMenuPage.addMenuItem(menuItemConfirm);
}

void _0LanguageSelectScene::updateLocalizedTitles() {
    _mainMenuPage.setTitle(loc(StringKey::PREQUEL_LANG_SELECT_TITLE));
    menuItemLanguageSelect.setTitle(loc(StringKey::PARAMS_LANG_SELECT));
    menuItemConfirm.setTitle(loc(StringKey::YES));
}

void _0LanguageSelectScene::onLanguageSelectChange() {
    currentLanguage = languageVariable;
    updateLocalizedTitles();
}

void _0LanguageSelectScene::onMenuEnter() {
    if (_gameContext && _gameContext->gameStats && _gameContext->gameStats->selectedLanguage != LANGUAGE_UNINITIALIZED) {
        languageVariable = _gameContext->gameStats->selectedLanguage;
    } else {
        languageVariable = Language::ENGLISH; 
    }
    updateLocalizedTitles();
}

void _0LanguageSelectScene::onLanguageConfirm() {
    debugPrintf(DebugFeature::SCENES, "_0LanguageSelectScene: Language confirmed: %d\r\n", (int)languageVariable);

    if (_gameContext && _gameContext->gameStats) { 
        _gameContext->gameStats->setLanguage(languageVariable); 
        _gameContext->gameStats->setCompletedPrequelStage(PrequelStage::LANGUAGE_SELECTED);
        _gameContext->gameStats->save();
        debugPrint(DebugFeature::SCENES, "_0LanguageSelectScene: Language and prequel stage saved.");
    } else {
        debugPrint(DebugFeature::SCENES, "ERROR: GameStats (via context) is null in onLanguageConfirm!");
        currentLanguage = languageVariable;
    }

    if (_gameContext && _gameContext->sceneManager) { 
        _gameContext->sceneManager->requestSetCurrentScene("PREQUEL_STAGE_1");
    } else {
        debugPrint(DebugFeature::SCENES, "Error: SceneManager (via context) is null. Cannot switch scene.");
    }
}