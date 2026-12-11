#include "BaseGameScene.h"
#include "Renderer.h"
#include "InputManager.h"
#include "SerialForwarder.h"
#include "../DebugUtils.h"
#include "DialogKeys.h"
#include "GEM_u8g2.h"
#include "../GlobalMappings.h"

BaseGameScene::BaseGameScene() : Scene() {}

void BaseGameScene::setupGEMMenu(GEMPage& menuPage) {
    if (!_gameContext || !_gameContext->display) {
        debugPrint(DebugFeature::SCENES, "ERROR: setupGEMMenu - display is null!");
        return;
    }
    menu = std::make_unique<GEM_u8g2>(*_gameContext->display, GEM_POINTER_ROW, MENU_PADDING_X, MENU_TOP_OFFSET, MENU_ITEM_HEIGHT, MENU_WIDTH);
    menu->setSplashDelay(0); // Disable GEM splash screen globally
    menu->init();
    menu->setMenuPageCurrent(menuPage);
}

void BaseGameScene::init(GameContext& context) {
    Scene::init();
    _gameContext = &context;

    REQUIRE_GAME_CTX();

    onSceneInit();
    // REMOVED: registerSceneInputs(); -> It is correctly handled in onEnter() now.
}

void BaseGameScene::onEnter() {
    REQUIRE_GAME_CTX();
    
    // NEW: Clean up any leftover dialogs BEFORE the new scene starts
    if (_gameContext->dialogBox) {
        _gameContext->dialogBox->close();
    }

    // Re-register inputs whenever the scene comes back into focus
    registerSceneInputs();
    onSceneEnter();
}

void BaseGameScene::onExit() {
    onSceneExit();
    
    // REMOVED: _gameContext->dialogBox->close(); -> This was instantly killing incoming scenes' dialogs!
    
    if (_gameContext && _gameContext->inputManager) {
        _gameContext->inputManager->unregisterAllListenersForScene(this);
    }
}

void BaseGameScene::update(unsigned long deltaTime) {
    REQUIRE_GAME_CTX();
    onSceneUpdate(deltaTime);
}

void BaseGameScene::draw(Renderer& renderer) {
    REQUIRE_GAME_CTX();
    onSceneDraw(renderer);
}

bool BaseGameScene::handleDialogKeyPress(uint8_t keyCode) {
    DialogBox* db = getDialogBox();
    if (db && db->isActive()) {
        if (keyCode == DLG_KEY_OK || keyCode == DLG_KEY_CANCEL) {
            db->close();
            return true;
        }
    }
    return false;
}

void BaseGameScene::registerButtonListener(EDGE_Button btn, EDGE_Event evt, std::function<void()> callback, uint8_t dialogKey) {
    registerInput(btn, evt, std::move(callback), dialogKey);
}

bool BaseGameScene::isDialogConsumingInput() const {
    const DialogBox* db = getDialogBox();
    return db && db->isActive();
}
