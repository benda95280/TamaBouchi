#ifndef EFFECTS_TEST_SCENE_H
#define EFFECTS_TEST_SCENE_H

#include "../BaseGameScene.h"
#include "../../Animator.h"
#include <Arduino.h> 

class EffectsTestScene : public BaseGameScene {
public:
    EffectsTestScene();
    virtual ~EffectsTestScene() override;

    virtual void onSceneInit() override;
    virtual void onSceneEnter() override;
    virtual void onSceneExit() override;
    virtual void onSceneUpdate(unsigned long deltaTime) override;
    virtual void onSceneDraw(Renderer& renderer) override;
    virtual void registerSceneInputs() override;

private:
    uint8_t _shakeLevelIndex = 1; // 0 to 4 corresponding to ShakePower enums
    bool _isFadeInNext = false;   // Toggle between fade out and fade in
    unsigned long _animTime = 0;
    Animator _testAnimator;

    void triggerSelectedShake();
    void triggerSelectedFade();
    void triggerComboEffect();
};

#endif // EFFECTS_TEST_SCENE_H
