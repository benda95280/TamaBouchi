#include "PlayMenuScene.h"
#include "SceneManager.h" 
#include "Renderer.h"
#include "Localization.h"
#include "SerialForwarder.h"
#include "../../DebugUtils.h"
#include "GEM_u8g2.h" 
#include "../../System/GameContext.h" 

void PlayMenuScene::onFlappyTuckSelectWrapper() {
    if (_activeGemScene) static_cast<PlayMenuScene*>(_activeGemScene)->onFlappyTuckSelect();
}
void PlayMenuScene::onEffectsTestSelectWrapper() {
    if (_activeGemScene) static_cast<PlayMenuScene*>(_activeGemScene)->onEffectsTestSelect();
}
void PlayMenuScene::onBackSelectWrapper() {
    if (_activeGemScene) static_cast<PlayMenuScene*>(_activeGemScene)->onBackSelect();
}

PlayMenuScene::PlayMenuScene() :
    GEMSceneBase(),
    menuItemFlappyTuck("", onFlappyTuckSelectWrapper),
    menuItemEffectsTest("", onEffectsTestSelectWrapper),
    menuItemBack("", onBackSelectWrapper)
{
    debugPrint(DebugFeature::SCENES, "PlayMenuScene constructor");
}

PlayMenuScene::~PlayMenuScene() {
    debugPrint(DebugFeature::SCENES, "PlayMenuScene destructor");
}

void PlayMenuScene::onMenuSetup() {
    _mainMenuPage.addMenuItem(menuItemFlappyTuck);
    _mainMenuPage.addMenuItem(menuItemEffectsTest);
    _mainMenuPage.addMenuItem(menuItemBack);
}

void PlayMenuScene::onMenuEnter() {
    _mainMenuPage.setTitle(loc(StringKey::ACTION_PLAYING)); 
    menuItemFlappyTuck.setTitle("Flappy Tama"); 
    menuItemEffectsTest.setTitle("Effects Test"); 
    menuItemBack.setTitle(loc(StringKey::HINT_EXIT)); 
}

void PlayMenuScene::onFlappyTuckSelect() {
    debugPrint(DebugFeature::SCENES, "PlayMenuScene: Flappy Tama selected.");
    if (_gameContext && _gameContext->sceneManager) { 
        _gameContext->sceneManager->requestPushScene("FLAPPY_GAME");
    }
}

void PlayMenuScene::onBackSelect() {
    debugPrint(DebugFeature::SCENES, "PlayMenuScene: Back selected.");
    if (_gameContext && _gameContext->sceneManager) { 
        _gameContext->sceneManager->requestSetCurrentScene("ACTIONS"); 
    }
}

void PlayMenuScene::onEffectsTestSelect() {
    debugPrint(DebugFeature::SCENES, "PlayMenuScene: Effects Test selected.");
    if (_gameContext && _gameContext->sceneManager) { 
        _gameContext->sceneManager->requestPushScene("EFFECTS_TEST");
    }
}