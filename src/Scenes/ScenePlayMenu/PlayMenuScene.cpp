#include "PlayMenuScene.h"
#include "SceneManager.h" 
#include "Renderer.h"
#include "Localization.h"
#include "SerialForwarder.h"
#include "../../DebugUtils.h"
#include "GEM_u8g2.h" 
#include "../../System/GameContext.h" 

PlayMenuScene::PlayMenuScene() :
    GEMSceneBase(),
    menuItemFlappyTuck("", invokeMember<PlayMenuScene, &PlayMenuScene::onFlappyTuckSelect>),
#ifdef DEBUG_ENABLED
    menuItemEffectsTest("", invokeMember<PlayMenuScene, &PlayMenuScene::onEffectsTestSelect>),
#endif
    menuItemBack("", invokeMember<PlayMenuScene, &PlayMenuScene::onBackSelect>)
{
    debugPrint(DebugFeature::SCENES, "PlayMenuScene constructor");
}

PlayMenuScene::~PlayMenuScene() {
    debugPrint(DebugFeature::SCENES, "PlayMenuScene destructor");
}

void PlayMenuScene::onMenuSetup() {
    _mainMenuPage.addMenuItem(menuItemFlappyTuck);
#ifdef DEBUG_ENABLED
    _mainMenuPage.addMenuItem(menuItemEffectsTest);
#endif
    _mainMenuPage.addMenuItem(menuItemBack);
}

void PlayMenuScene::onMenuEnter() {
    _mainMenuPage.setTitle(loc(StringKey::ACTION_PLAYING)); 
    menuItemFlappyTuck.setTitle("Flappy Tama"); 
#ifdef DEBUG_ENABLED
    menuItemEffectsTest.setTitle("Effects Test"); 
#endif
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

#ifdef DEBUG_ENABLED
void PlayMenuScene::onEffectsTestSelect() {
    debugPrint(DebugFeature::SCENES, "PlayMenuScene: Effects Test selected.");
    if (_gameContext && _gameContext->sceneManager) { 
        _gameContext->sceneManager->requestPushScene("EFFECTS_TEST");
    }
}
#endif