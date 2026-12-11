#pragma once

#include "../BaseGameScene.h"
#include <Arduino.h> 
#include <memory> 

#define PAW_OVERLAP_CHECK_TRIES 20
#define MAX_PAWS 8

// Forward Declarations
class Renderer; 
class EffectsManager; 

class BootScene : public BaseGameScene {
public:
    static const int PAW_WIDTH = 15;
    static const int PAW_HEIGHT = 14;
    static const unsigned char pawBitmap[];

    BootScene();
    virtual ~BootScene();

    // Scene lifecycle methods
    virtual void onSceneInit() override;
    virtual void onSceneEnter() override;
    virtual void onSceneExit() override;
    virtual void onSceneUpdate(unsigned long deltaTime) override;
    virtual void onSceneDraw(Renderer& renderer) override;

    // Removed setConfig to avoid dangling pointer issues with stack-allocated configs.
    // BootScene now pulls directly from _gameContext->lastWakeUpInfo.

private:
    struct PawPosition {
        int x;
        int y;
    };

    bool checkOverlap(int newX, int newY);

    unsigned long tickCounter;
    unsigned long lastPawTick;
    int pawsDrawn;
    const int ticksPerPaw = 8;
    const int maxTicks = 100;
    PawPosition pawPositions[MAX_PAWS];

    bool _isWakingUp = false; 
    int _sleepDurationMinutes = 0; 

    const unsigned long _fadeOutDurationMs = 1000; 
    bool _transitionRequested = false; 
};
