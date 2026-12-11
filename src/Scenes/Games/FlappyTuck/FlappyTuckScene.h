#pragma once

#include <vector>
#include "../GameScene.h" 
#include "GameObject.h"
#include "Pipe.h"
#include "FlappyTuckGraphics.h" 
#include "CollectibleObject.h"  
#include "EnemyObject.h"
#include "FlyingEnemy.h"
#include "../../../System/GameContext.h"
#include "../../../GlobalMappings.h"

// Constants (can remain here or be moved if shared)
#define BIRD_RADIUS 2
static constexpr float BIRD_START_X_RATIO = 0.08f; // ~10px out of 128px screen width

// Forward declare specific game object types
class Pipe;
class FlyingEnemy;


class FlappyTuckScene : public GameScene { 
public:
    FlappyTuckScene(); 
    void onSceneInit() override;
    void onEnter() override; 
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    void registerSceneInputs() override;

    void onGamePausedByFatigue() override;
    void onGameResumedFromFatiguePause() override;


private:
    float birdY, birdX, birdVelocity;
    float gravity; 
    bool gameIsOver; 
    int pipePassed, currentLevel, pipeSpeed;
    uint32_t _sessionCoins; 
    uint32_t _highScore;    

    // --- [OPTIMIZATION] Object Pooling ---
    static const int MAX_PIPES = 4;
    static const int MAX_COLLECTIBLES = 3;
    static const int MAX_ENEMIES = 2;

    Pipe pipes[MAX_PIPES];
    CollectibleObject collectiblesPool[MAX_COLLECTIBLES];
    FlyingEnemy enemiesPool[MAX_ENEMIES];
    
    bool pipeActive[MAX_PIPES] = {false};
    bool collectibleActive[MAX_COLLECTIBLES] = {false};
    bool enemyActive[MAX_ENEMIES] = {false};
    // -------------------------------------

    CollectibleType _activePowerUpType = CollectibleType::COIN; 
    unsigned long _powerUpEndTime = 0;
    bool _isGhostModeActive = false;
    bool _isSlowMotionActive = false;
    static const unsigned long POWERUP_DURATION_MS = 5000; 

    static const int LEVEL_START_COINS = 0;
    static const int LEVEL_START_MOVING_PIPES = 0;
    static const int LEVEL_START_POWERUPS = 12;
    static const int LEVEL_START_GAP_CHANGING_PIPES = 10;
    static const int LEVEL_START_FLYING_ENEMIES = 18;
    static const int LEVEL_START_FRAGILE_PIPES = 14;
    static const int LEVEL_START_PIPE_HAZARDS = 20;

    static const int MOVING_PIPE_BASE_CHANCE_PERCENT = 5;      
    static constexpr float MOVING_PIPE_CHANCE_SCALAR_PER_LEVEL = 1.0f; 
    static const int MOVING_PIPE_MAX_CHANCE_PERCENT = 40;     

    static constexpr float MOVING_PIPE_BASE_SPEED = 0.015f;     
    static constexpr float MOVING_PIPE_SPEED_SCALAR_PER_LEVEL_DIVISOR = 25.0f; 
    static constexpr float MOVING_PIPE_SPEED_INCREMENT_AMOUNT = 0.005f; 
    static constexpr float MOVING_PIPE_MAX_SPEED = 0.06f;      

    void resetGame();
    void updateLevel();
    int getPipeGap();  
    int getPipeWidth();
    int getMinPipeSpacing();
    int getMaxPipeSpacing();
    float getGravityForLevel();
    void flap();
    
    void addPipeObject(int xPos);
    void configurePipe(Pipe& pipe); 

    void endGame();
    void spawnCoin();
    void spawnPowerUp();
    void updateCollectibles(unsigned long deltaTime);
    void checkCollectibleCollisions(const Geometry::Rect& birdRect);
    void activatePowerUp(CollectibleType type);
    void deactivatePowerUp();

    void spawnFlyingEnemy();
    void updateEnemies(unsigned long deltaTime);
    void checkEnemyCollisions(const Geometry::Rect& birdRect);
    
    void ensureObjectDensity(); 
    void manageObjectSpawning(unsigned long currentTime); 

    void drawUI(Renderer& renderer);
    void drawGameOverScreen(Renderer& renderer);

    unsigned long _lastCoinSpawnTime = 0;
    unsigned long _nextCoinSpawnInterval = 0;
    unsigned long _lastPowerUpSpawnTime = 0;
    unsigned long _nextPowerUpSpawnInterval = 0;
    unsigned long _lastEnemySpawnTime = 0;
    unsigned long _nextEnemySpawnInterval = 0;

    static const unsigned long MIN_COIN_SPAWN_INTERVAL_MS = 2000;
    static const unsigned long MAX_COIN_SPAWN_INTERVAL_MS = 5000;
    static const unsigned long MIN_POWERUP_SPAWN_INTERVAL_MS = 10000;
    static const unsigned long MAX_POWERUP_SPAWN_INTERVAL_MS = 20000;
    static const unsigned long MIN_ENEMY_SPAWN_INTERVAL_MS = 4000;
    static const unsigned long MAX_ENEMY_SPAWN_INTERVAL_MS = 8000;

    bool _wasPausedByFatigue = false; 
};