#ifndef BASE_GAME_SCENE_H
#define BASE_GAME_SCENE_H

#include "Scene.h"
#include "../DialogBox/DialogBox.h"
#include "../System/GameContext.h"
#include "InputManager.h"
#include "DialogKeys.h"
#include "../DebugUtils.h"
#include "GEM_u8g2.h"
#include <memory>
#include <functional>

#define REQUIRE_GAME_CTX() \
  do { if (!_gameContext || !_gameContext->renderer || !_gameContext->gameStats) { \
       debugPrint(DebugFeature::SCENES, "CRITICAL: Missing GameContext components."); return; } } while(0)

class BaseGameScene : public Scene {
public:
    BaseGameScene();
    virtual ~BaseGameScene() override = default;

    void init(GameContext& context);

    void onEnter() override;
    void onExit() override;

    void update(unsigned long deltaTime) override final;
    void draw(Renderer& renderer) override final;

    [[nodiscard]] DialogBox* getDialogBox() override { return _gameContext ? _gameContext->dialogBox : nullptr; }
    [[nodiscard]] const DialogBox* getDialogBox() const { return _gameContext ? _gameContext->dialogBox : nullptr; }
    [[nodiscard]] EffectsManager* getEffectsManager() { return _gameContext ? _gameContext->effectsManager : nullptr; }
    [[nodiscard]] const EffectsManager* getEffectsManager() const { return _gameContext ? _gameContext->effectsManager : nullptr; }
    [[nodiscard]] ParticleSystem* getParticleSystem() { return _gameContext ? _gameContext->particleSystem : nullptr; }
    [[nodiscard]] const ParticleSystem* getParticleSystem() const { return _gameContext ? _gameContext->particleSystem : nullptr; }

    bool doesManageOwnDrawing() const override { 
        return managesOwnDrawing || (menu != nullptr); 
    }

    virtual bool handleDialogKeyPress(uint8_t keyCode);

protected:
    GameContext* _gameContext = nullptr;
    std::unique_ptr<GEM_u8g2> menu;
    bool _autoCreateDialog = true;

    virtual void onSceneInit() = 0;
    virtual void onSceneEnter() {}
    virtual void onSceneExit() {}
    virtual void onSceneUpdate(unsigned long deltaTime) = 0;
    virtual void onSceneDraw(Renderer& renderer) = 0;
    virtual void registerSceneInputs() {}

    void setupGEMMenu(GEMPage& menuPage);
    
    template<typename Func>
    void registerInput(EDGE_Button btn, EDGE_Event evt, Func&& cb, uint8_t dlgKey = DLG_KEY_OK) {
        if (_gameContext && _gameContext->inputManager) {
            _gameContext->inputManager->registerButtonListener(btn, evt, this,
                [this, cb = std::forward<Func>(cb), dlgKey]() {
                    if (isDialogConsumingInput()) { handleDialogKeyPress(dlgKey); return; }
                    cb();
                });
        }
    }

    void registerButtonListener(EDGE_Button btn, EDGE_Event evt, std::function<void()> callback, uint8_t dialogKey = DLG_KEY_OK);
    [[nodiscard]] bool isDialogConsumingInput() const;
};

#endif // BASE_GAME_SCENE_H
