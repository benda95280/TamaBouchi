#ifndef GAME_SCENE_H
#define GAME_SCENE_H

#include "../BaseGameScene.h"
#include <memory> 
#include "../../System/GameContext.h" 

// Forward Declarations
class Renderer;

class GameScene : public BaseGameScene {
public:
    GameScene();
    ~GameScene() override;

    void onSceneInit() override;
    void onEnter() override;
    void onExit() override;

    virtual void onSceneUpdate(unsigned long deltaTime) override;
    virtual void onSceneDraw(Renderer& renderer) override;

    bool isFatigueDialogActive() const;
    bool handleDialogKeyPress(uint8_t keyCode) override;

protected:
    void signalGameExit(bool completedSuccessfully = true, uint32_t pointsEarned = 0);
    virtual void onGamePausedByFatigue();
    virtual void onGameResumedFromFatiguePause();
    bool isGamePausedByFatigue() const { return _isPausedByFatigue; }
    unsigned long getGameDurationMs() const;

private:
    unsigned long _gameStartTimeMs;
    unsigned long _lastFatigueUpdateTimeMs;
    
    static const unsigned long FATIGUE_INCREASE_INTERVAL_MS = 30000; 
    static const uint8_t FATIGUE_PER_INTERVAL = 3;                  
    static const uint8_t FATIGUE_WARNING_LOW_THRESHOLD = 75;       
    static const uint8_t FATIGUE_WARNING_HIGH_THRESHOLD = 90;      
    static const uint8_t FATIGUE_MAX_EXIT_THRESHOLD = 100;        

    bool _isPausedByFatigue;
    bool _lowFatigueWarningShown;
    bool _highFatigueWarningShown;

    void handleFatigueManagement(unsigned long currentTime);
    void showFatigueWarningDialog(uint8_t currentFatigue);
};

#endif // GAME_SCENE_H
