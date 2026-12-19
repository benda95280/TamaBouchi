#pragma once
#include "../BaseGameScene.h"
#include <memory>
#include "../../Animator.h"
#include "Character/CharacterManager.h"
#include "Scenes/SceneMain/Weather/WeatherManager.h"
#include "IconMenuManager.h"
#include "../../Helper/PathGenerator.h"
#include "IdleAnimationController.h" 
#include "ProceduralBackground.h"

// Forward Declarations
class Renderer;
struct GraphicAssetData;

class MainScene : public BaseGameScene {
public:
    enum class AnimationPhase
    {
        PHASE_FALLING,
        DOWNING,
        PHASE_IDLE
    };

    MainScene();

    void onSceneInit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void registerSceneInputs() override;

    bool triggerSnoozeAnimation();
    bool triggerLeanAnimation();
    bool triggerPathAnimation();

private:
    static const unsigned long FALLING_ANIMATION_DURATION_MS = 500;
    static const unsigned long MIN_IDLE_ANIM_INTERVAL_MS = 20000;
    static constexpr unsigned long MAX_IDLE_ANIM_INTERVAL_MS = ONE_MINUTE_MS;
    static const int MENU_BAR_HEIGHT = IconMenuManager::ICON_HEIGHT + 2 * IconMenuManager::ICON_SPACING;
    static constexpr float MENU_ANIMATION_SPEED = 8.0f; 

    Animator currentAnimation; 
    AnimationPhase currentPhase = AnimationPhase::PHASE_IDLE;
    int targetEggX = 0;
    int targetEggY = 0;

    unsigned long _nextIdleAnimTime = 0;
    IdleAnimationController _idleAnimController; 
    ProceduralBackground _proceduralBackground;
    std::unique_ptr<WeatherManager> _weatherManager;

    IconMenuManager _iconMenuManager;
    bool showMenus = false;
    float _topMenuYCurrent;
    float _bottomMenuYCurrent;
    float _topMenuYTarget;
    float _bottomMenuYTarget;

    bool _isFirstEntry = true;
    uint32_t _lastHandledAge = UINT32_MAX;
    uint32_t _lastManagedLevel = UINT32_MAX;
    
    void scheduleNextIdleAnimation(unsigned long currentTime);
    void handleMenuAction(IconAction action);
    void drawSicknessOverlay(Renderer &renderer);
    void attemptToSleep();
    void updateMenuAnimations(float dt); 
    void drawCharacter(Renderer& renderer);

    void onLeftClick();
    void onRightClick();
    void onSelectClick();
};
