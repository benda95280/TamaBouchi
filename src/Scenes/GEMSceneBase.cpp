#include "GEMSceneBase.h"
#include "../DebugUtils.h"

GEMSceneBase* GEMSceneBase::_activeGemScene = nullptr;

GEMSceneBase::GEMSceneBase() : BaseGameScene(), _mainMenuPage("") {
    managesOwnDrawing = true;
}

GEMSceneBase::~GEMSceneBase() {
    if (_activeGemScene == this) {
        _activeGemScene = nullptr;
    }
}

void GEMSceneBase::onSceneInit() {
    debugPrint(DebugFeature::SCENES, "GEMSceneBase::onSceneInit");
    if (!_gameContext->display) {
        debugPrint(DebugFeature::SCENES, "ERROR: GEMSceneBase::onSceneInit - display is null!");
        return;
    }

    if (!menu) {
        if (!_menuItemsConfigured) {
            onMenuSetup();
            _menuItemsConfigured = true;
        }
        setupGEMMenu(_mainMenuPage);
        if (menu) menu->setFontSmall();
    } else {
        menu->reInit();
        menu->setMenuPageCurrent(_mainMenuPage);
    }
}

void GEMSceneBase::onSceneEnter() {
    debugPrint(DebugFeature::SCENES, "GEMSceneBase::onSceneEnter");
    _activeGemScene = this;
    if (!menu && _gameContext->display) {
        if (!_menuItemsConfigured) {
            onMenuSetup();
            _menuItemsConfigured = true;
        }
        setupGEMMenu(_mainMenuPage);
        if (menu) menu->setFontSmall();
    }
    if (menu) {
        onMenuEnter();
        menu->setMenuPageCurrent(_mainMenuPage);
    }
}

void GEMSceneBase::onSceneExit() {
    debugPrint(DebugFeature::SCENES, "GEMSceneBase::onSceneExit");
    if (_activeGemScene == this) {
        _activeGemScene = nullptr;
    }
    if (menu) {
        menu.reset();
    }
}

void GEMSceneBase::onSceneUpdate(unsigned long) {}

void GEMSceneBase::onSceneDraw(Renderer&) {
    if (menu) {
        menu->drawMenu();
    }
}

void GEMSceneBase::onRootCancel() {
    if (menu) {
        menu->registerKeyPress(GEM_KEY_CANCEL);
    }
}

void GEMSceneBase::registerSceneInputs() {
    registerInput(EDGE_Button::LEFT, EDGE_Event::CLICK, [this]() { if(menu) menu->registerKeyPress(GEM_KEY_UP); });
    registerInput(EDGE_Button::UP, EDGE_Event::CLICK, [this]() { if(menu) menu->registerKeyPress(GEM_KEY_UP); });
    registerInput(EDGE_Button::RIGHT, EDGE_Event::CLICK, [this]() { if(menu) menu->registerKeyPress(GEM_KEY_DOWN); });
    registerInput(EDGE_Button::DOWN, EDGE_Event::CLICK, [this]() { if(menu) menu->registerKeyPress(GEM_KEY_DOWN); });
    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this]() { if(menu) menu->registerKeyPress(GEM_KEY_OK); });
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS, [this]() {
        if (!menu) return;
        if (menu->isEditMode() || menu->getCurrentMenuPage() != &_mainMenuPage) {
            menu->registerKeyPress(GEM_KEY_CANCEL);
        } else {
            onRootCancel();
        }
    }, DLG_KEY_CANCEL);
}
