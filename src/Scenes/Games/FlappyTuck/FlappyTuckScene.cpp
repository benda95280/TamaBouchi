#include "FlappyTuckScene.h"
#include "../../../GlobalMappings.h"
#include "InputManager.h" 
#include "Renderer.h"     
#include "SceneManager.h" 
#include "Pipe.h" 
#include <memory> 
#include <algorithm> 
#include <limits>    
#include "GameStats.h" 
#include "FlappyTuckGraphics.h" 
#include "FlyingEnemy.h"
#include "../../../DebugUtils.h"
#include "DialogKeys.h" 
#include "../../../System/GameContext.h" 

// --- Constants ---
#define JUMP_FORCE -2.0f
#define PIPE_SPEED_NORMAL_BASE 1 
#define TOP_BOTTOM_PADDING 10
#define INITIAL_GRAVITY 0.18f 
// --- End Constants ---

template <size_t N>
int getInactiveSlot(const bool (&activeArray)[N]) {
    for (size_t i = 0; i < N; ++i) if (!activeArray[i]) return i;
    return -1;
}

FlappyTuckScene::FlappyTuckScene() : gameIsOver(false), _sessionCoins(0), _highScore(0) { 
    debugPrint(DebugFeature::SCENES, "FlappyTuckScene constructor.");
}

void FlappyTuckScene::endGame() {
    if (gameIsOver) return;
    gameIsOver = true;
    if (_gameContext && _gameContext->gameStats) {
        _gameContext->gameStats->FlappyTuckCoins += _sessionCoins;
        if (pipePassed > _gameContext->gameStats->FlappyTuckHighScore) {
            _gameContext->gameStats->FlappyTuckHighScore = pipePassed;
            _highScore = pipePassed;
        }
        _gameContext->gameStats->save();
        // Keep _sessionCoins intact so drawGameOverScreen() shows the run's earned coins;
        // resetGame() clears it on restart.
    }
}

int FlappyTuckScene::getMinPipeSpacing() {
    int baseMinSpacing = SCREEN_WIDTH >> 1; // SCREEN_WIDTH / 2
    baseMinSpacing -= 5;
    int reduction = (currentLevel >> 1) * 4; 
    int minSafeSpacing = BIRD_RADIUS * 4 + getPipeWidth(); 
    int calculatedMin = baseMinSpacing - reduction;
    return std::max({minSafeSpacing, calculatedMin, 30}) * pipeSpeed; 
}
int FlappyTuckScene::getMaxPipeSpacing() {
    int baseMaxSpacing = (SCREEN_WIDTH >> 1) + 25; 
    int reduction = (currentLevel >> 1) * 6; 
    int minPossible = getMinPipeSpacing() + 5; 
    int calculatedMax = baseMaxSpacing - reduction;
    return std::max(minPossible, calculatedMax);
}
float FlappyTuckScene::getGravityForLevel() {
    float base = INITIAL_GRAVITY + (currentLevel / 9.0f) * 0.020f; 
    float range = 0.015f + (currentLevel / 5.0f) * 0.005f; 
    float calculatedGravity = _gameContext->rng.nextFloat(0.0f, range) + base;
    calculatedGravity = std::max(0.15f, std::min(0.30f, calculatedGravity)); 
    return calculatedGravity;
}

void FlappyTuckScene::configurePipe(Pipe& pipe) {
    int movingPipeChance = MOVING_PIPE_BASE_CHANCE_PERCENT + static_cast<int>((currentLevel - LEVEL_START_MOVING_PIPES) * MOVING_PIPE_CHANCE_SCALAR_PER_LEVEL);
    movingPipeChance = std::min(movingPipeChance, MOVING_PIPE_MAX_CHANCE_PERCENT);
    movingPipeChance = std::max(0, movingPipeChance); 

    FastRNG& rng = _gameContext->rng;
    if (currentLevel >= LEVEL_START_MOVING_PIPES && static_cast<int>(rng.next(100u)) < movingPipeChance) { 
        float verticalSpeed = MOVING_PIPE_BASE_SPEED + ((currentLevel - LEVEL_START_MOVING_PIPES) / MOVING_PIPE_SPEED_SCALAR_PER_LEVEL_DIVISOR) * MOVING_PIPE_SPEED_INCREMENT_AMOUNT;
        verticalSpeed = std::min(verticalSpeed, MOVING_PIPE_MAX_SPEED);                
        verticalSpeed = std::max(0.005f, verticalSpeed); 

        int moveRange = 6 + currentLevel; 
        moveRange = std::min(moveRange, 15);
        int pipeGapCurrent = pipe.getGapHeight(); 
        int pipeCenterY = pipe.getGapY() + (pipeGapCurrent >> 1); 

        int minY = std::max(TOP_BOTTOM_PADDING + 3, pipeCenterY - moveRange - (pipeGapCurrent >> 1));
        int maxY = std::min(SCREEN_HEIGHT - pipeGapCurrent - TOP_BOTTOM_PADDING - 3, pipeCenterY + moveRange - (pipeGapCurrent >> 1));
        if (minY >= maxY) { minY = TOP_BOTTOM_PADDING + 3; maxY = SCREEN_HEIGHT - pipeGapCurrent - TOP_BOTTOM_PADDING - 4; }
        if (maxY <= minY) maxY = minY + 1; 

        pipe.setMoving(true, verticalSpeed, minY, maxY);
    }

    if (currentLevel >= LEVEL_START_GAP_CHANGING_PIPES && static_cast<float>(rng.next(100u)) < 8.0f + currentLevel * 2.0f) {
        float gapChangeSpeedAbs = 0.005f + (currentLevel / 28.0f) * 0.01f;
        gapChangeSpeedAbs = std::min(gapChangeSpeedAbs, 0.03f);
        float gapChangeSpeed = (rng.next(2u) == 0 ? -1.0f : 1.0f) * gapChangeSpeedAbs;
        
        int currentPipeGap = pipe.getGapHeight(); 
        int changeAmount = 2 + currentLevel / 4; 
        int targetGap = currentPipeGap + (gapChangeSpeed > 0 ? -changeAmount : changeAmount); 
        targetGap = std::max(8, std::min(30, targetGap)); 
        pipe.setGapChanging(true, gapChangeSpeed, targetGap);
    }

    if (currentLevel >= LEVEL_START_FRAGILE_PIPES && static_cast<float>(rng.next(100u)) < 6.0f + currentLevel * 1.2f) {
        pipe.setFragile(true);
    }

    if (currentLevel >= LEVEL_START_PIPE_HAZARDS && static_cast<float>(rng.next(100u)) < 8.0f + currentLevel * 1.5f) {
        bool topHazard = rng.next(2u) == 0;
        bool bottomHazard = rng.next(2u) == 0;
        if (!topHazard && !bottomHazard && rng.next(3u) == 0) topHazard = true; 
        if (topHazard || bottomHazard) pipe.setHazards(topHazard, bottomHazard, 3);
    }
}

void FlappyTuckScene::addPipeObject(int xPos) {
    int slot = getInactiveSlot(pipeActive);
    if (slot == -1) return;

    int pipeWidth = getPipeWidth();
    int pipeGap = getPipeGap();
    int pipeGapY = _gameContext->rng.next(TOP_BOTTOM_PADDING, SCREEN_HEIGHT - pipeGap - TOP_BOTTOM_PADDING);

    pipes[slot].spawn(xPos, SCREEN_HEIGHT, pipeGapY, pipeWidth, pipeGap);
    configurePipe(pipes[slot]);
    pipeActive[slot] = true;
}

void FlappyTuckScene::ensureObjectDensity() {
    int rightmostX = -SCREEN_WIDTH;
    bool anyPipes = false;

    for(int i = 0; i < MAX_PIPES; ++i) {
        if (pipeActive[i]) {
            anyPipes = true;
            if (pipes[i].getX() > rightmostX) {
                rightmostX = pipes[i].getX();
            }
        }
    }
    int minSpacing = getMinPipeSpacing();
    int maxSpacing = getMaxPipeSpacing();
    if (maxSpacing <= minSpacing) maxSpacing = minSpacing + 5; 

    if (!anyPipes || rightmostX < SCREEN_WIDTH - minSpacing) {
        int randomSpacing = _gameContext->rng.next(minSpacing, maxSpacing + 1);
        int nextPipeX = !anyPipes ? SCREEN_WIDTH + static_cast<int>(_gameContext->rng.next(10u)) : rightmostX + randomSpacing; 
        addPipeObject(nextPipeX);
    }
}

void FlappyTuckScene::onSceneInit() { 
    if (_gameContext->gameStats) { 
        _highScore = _gameContext->gameStats->FlappyTuckHighScore;
    }
    // Fixed-size pools are automatically initialized via default constructors.
    debugPrint(DebugFeature::SCENES, "Flappy Tuck Initialized (Derived from GameScene)");
}

void FlappyTuckScene::registerSceneInputs() {
    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this]() {
        if (gameIsOver) {
            debugPrint(DebugFeature::SCENES, "FlappyTuck: OK Click on GameOver, signaling exit.");
            signalGameExit(false, pipePassed);
        } else {
            this->flap();
        }
    }, DLG_KEY_OK);
    registerInput(EDGE_Button::OK, EDGE_Event::LONG_PRESS, [](){}, DLG_KEY_CANCEL);
}

void FlappyTuckScene::onEnter() {
    GameScene::onEnter(); 
    debugPrint(DebugFeature::SCENES, "FlappyTuckScene::onEnter");
    if (_gameContext && _gameContext->gameStats) { 
        _highScore = _gameContext->gameStats->FlappyTuckHighScore; 
    }
    resetGame(); 
}

void FlappyTuckScene::flap() { if (!gameIsOver && !isGamePausedByFatigue() && !isFatigueDialogActive()) birdVelocity = JUMP_FORCE; } 

void FlappyTuckScene::onSceneUpdate(unsigned long deltaTime) {
    GameScene::onSceneUpdate(deltaTime); 

    if ((getDialogBox() && getDialogBox()->isActive()) || isGamePausedByFatigue()) {
        return;
    }

    unsigned long currentTime = _gameContext ? _gameContext->currentTime : millis();

    if (!gameIsOver) { 
        float currentGravity = gravity;
        int currentPipeSpeed = pipeSpeed;
        if (_isSlowMotionActive) {
            currentGravity *= 0.5f;
            currentPipeSpeed = std::max(1, currentPipeSpeed / 2);
        }
        birdVelocity += currentGravity;
        birdY += birdVelocity;

        Geometry::Rect birdRect = { birdX - BIRD_RADIUS, birdY - BIRD_RADIUS, BIRD_RADIUS * 2.0f, BIRD_RADIUS * 2.0f };

        for (int i = 0; i < MAX_PIPES; ++i) { 
            if (!pipeActive[i]) continue;
            pipes[i].update(currentPipeSpeed, deltaTime);
            Pipe& p = pipes[i]; 
            if (!_isGhostModeActive && p.collidesWith(birdRect)) {
                if (p.isFragile() && !p.isBroken()) { 
                    p.markAsBroken(); 
                } else if (!p.isFragile() || (p.isFragile() && p.isBroken())) { 
                    gameIsOver = true; 
                    break; 
                }
            }
            if (p.needsScoreCheck() && !p.hasBeenScored() && birdX > p.getX() + p.getWidth()) {
                p.markScored();
                pipePassed++;
                updateLevel();
            }
        }
        
        if (gameIsOver) {
            endGame();
            return;
        }

        for (int i = 0; i < MAX_PIPES; ++i) {
            if (pipeActive[i] && (pipes[i].isOffScreen() || pipes[i].isBroken())) {
                pipeActive[i] = false;
            }
        }
        
        ensureObjectDensity(); 

        updateCollectibles(deltaTime); 
        checkCollectibleCollisions(birdRect);

        updateEnemies(deltaTime); 
        if (!_isGhostModeActive) checkEnemyCollisions(birdRect);
        if (gameIsOver) return; 

        manageObjectSpawning(currentTime);

        bool outOfBounds = birdY - BIRD_RADIUS < -TOP_BOTTOM_PADDING || birdY + BIRD_RADIUS > SCREEN_HEIGHT + TOP_BOTTOM_PADDING;
        if (outOfBounds) {
            debugPrint(DebugFeature::SCENES, "Game Over: Out of bounds.");
            endGame();
        }

        if ((_isGhostModeActive || _isSlowMotionActive) && currentTime >= _powerUpEndTime) {
            deactivatePowerUp();
        }
    } 
}

void FlappyTuckScene::onSceneDraw(Renderer& renderer) { 
    GameScene::onSceneDraw(renderer); 

    if (isFatigueDialogActive() && !gameIsOver && getDialogBox() && getDialogBox()->isActive()) {
        return; 
    }

    if (gameIsOver) {
        drawGameOverScreen(renderer); 
        return;
    }

    for (int i = 0; i < MAX_PIPES; ++i) if (pipeActive[i]) pipes[i].draw(renderer);
    for (int i = 0; i < MAX_COLLECTIBLES; ++i) if (collectibleActive[i]) collectiblesPool[i].draw(renderer);
    for (int i = 0; i < MAX_ENEMIES; ++i) if (enemyActive[i]) enemiesPool[i].draw(renderer);

    if (_isGhostModeActive && (_gameContext->currentTime / 150) % 2 == 0) { 
    } else {
        renderer.drawFilledCircle(static_cast<int>(birdX), static_cast<int>(birdY), BIRD_RADIUS);
    }
    
    drawUI(renderer);
}

void FlappyTuckScene::resetGame() {
    birdY = SCREEN_HEIGHT / 2.0f; 
    birdX = static_cast<float>(SCREEN_WIDTH) * BIRD_START_X_RATIO; 
    birdVelocity = 0;
    gameIsOver = false; pipePassed = 0; currentLevel = 1; _sessionCoins = 0;
    gravity = INITIAL_GRAVITY; pipeSpeed = 1;
    updateLevel();

    // Reset active flags instead of destroying objects
    for (int i = 0; i < MAX_PIPES; ++i) pipeActive[i] = false;
    for (int i = 0; i < MAX_COLLECTIBLES; ++i) collectibleActive[i] = false;
    for (int i = 0; i < MAX_ENEMIES; ++i) enemyActive[i] = false;
    
    ensureObjectDensity(); 
    deactivatePowerUp();   

    unsigned long currentTime = millis();
    _lastCoinSpawnTime = currentTime;
    FastRNG& rng = _gameContext->rng;
    _nextCoinSpawnInterval = rng.next(static_cast<int32_t>(MIN_COIN_SPAWN_INTERVAL_MS), static_cast<int32_t>(MAX_COIN_SPAWN_INTERVAL_MS) + 1);
    _lastPowerUpSpawnTime = currentTime + 5000;
    _nextPowerUpSpawnInterval = rng.next(static_cast<int32_t>(MIN_POWERUP_SPAWN_INTERVAL_MS), static_cast<int32_t>(MAX_POWERUP_SPAWN_INTERVAL_MS) + 1);
    _lastEnemySpawnTime = currentTime + 2000;
    _nextEnemySpawnInterval = rng.next(static_cast<int32_t>(MIN_ENEMY_SPAWN_INTERVAL_MS), static_cast<int32_t>(MAX_ENEMY_SPAWN_INTERVAL_MS) + 1);
}

void FlappyTuckScene::updateLevel() {
    int prevLevel = currentLevel;
    currentLevel = (pipePassed / 5) + 1; 
    if (currentLevel != prevLevel) {
        debugPrintf(DebugFeature::SCENES, "Level Up! %d -> %d\r\n", prevLevel, currentLevel);
        gravity = getGravityForLevel();
        pipeSpeed = 1 + (currentLevel-1)/6; 
        pipeSpeed = std::min(pipeSpeed, 1 + 1); 
        
    } else if (prevLevel == 1 && currentLevel == 1 && pipePassed == 0) { 
        gravity = getGravityForLevel(); pipeSpeed = 1; 
    }
}

int FlappyTuckScene::getPipeGap() {
    int baseGap = 28 - currentLevel; 
    baseGap = std::max(12, baseGap); 
    return baseGap;
}
int FlappyTuckScene::getPipeWidth() {
    return 10 + (currentLevel >> 1); 
}

void FlappyTuckScene::onGamePausedByFatigue() {
    GameScene::onGamePausedByFatigue(); 
    debugPrint(DebugFeature::SCENES, "FlappyTuckScene: Paused by fatigue.");
}

void FlappyTuckScene::onGameResumedFromFatiguePause() {
    GameScene::onGameResumedFromFatiguePause(); 
    debugPrint(DebugFeature::SCENES, "FlappyTuckScene: Resumed from fatigue pause.");
}

void FlappyTuckScene::spawnCoin() {
    int slot = getInactiveSlot(collectibleActive);
    if (slot != -1) {
        float coinX = _gameContext->renderer->getWidth() + _gameContext->rng.next(2, 6);
        float coinY;
        int typicalGapHeight = getPipeGap();
        const GraphicAssetData* coinAsset = FlappyTuckGraphics::getCoinAsset();
        int minCoinY = TOP_BOTTOM_PADDING + coinAsset->height;
        int maxCoinY = SCREEN_HEIGHT - TOP_BOTTOM_PADDING - coinAsset->height - typicalGapHeight;
        if (maxCoinY <= minCoinY) maxCoinY = minCoinY + 5;
        coinY = _gameContext->rng.next(minCoinY, maxCoinY + 1) + typicalGapHeight / 2.0f - coinAsset->height / 2.0f;
        coinY = std::max((float)TOP_BOTTOM_PADDING, std::min((float)SCREEN_HEIGHT - TOP_BOTTOM_PADDING - coinAsset->height, coinY));

        // Reuse pre-allocated instance
        collectiblesPool[slot].spawn(coinX, coinY, CollectibleType::COIN, coinAsset);
        collectibleActive[slot] = true;
    }
}


void FlappyTuckScene::spawnPowerUp() {
    if (currentLevel < LEVEL_START_POWERUPS) return;

    int slot = getInactiveSlot(collectibleActive);
    if (slot != -1) {
        float x = _gameContext->renderer->getWidth() + _gameContext->rng.next(10, 30);
        const GraphicAssetData* ghostAsset = FlappyTuckGraphics::getPowerUpGhostAsset();
        float y = _gameContext->rng.next(TOP_BOTTOM_PADDING + ghostAsset->height, SCREEN_HEIGHT - TOP_BOTTOM_PADDING - ghostAsset->height * 2);
        CollectibleType type = (_gameContext->rng.next(0,2) == 0) ? CollectibleType::POWERUP_GHOST : CollectibleType::POWERUP_SLOWMO;
        
        const GraphicAssetData* asset = (type == CollectibleType::POWERUP_GHOST ? ghostAsset : 
                                        FlappyTuckGraphics::getPowerUpSlowMoAsset());
        
        // Reuse pre-allocated instance
        collectiblesPool[slot].spawn(x, y, type, asset);
        collectibleActive[slot] = true;
    }
}

void FlappyTuckScene::updateCollectibles(unsigned long deltaTime) {
    int currentPipeSpeedAdj = _isSlowMotionActive ? std::max(1, pipeSpeed / 2) : pipeSpeed;
    for (int i = 0; i < MAX_COLLECTIBLES; ++i) {
        if (collectibleActive[i]) {
            collectiblesPool[i].update(currentPipeSpeedAdj, deltaTime);
            if (collectiblesPool[i].isOffScreen()) {
                collectibleActive[i] = false;
            }
        }
    }
}

void FlappyTuckScene::checkCollectibleCollisions(const Geometry::Rect& birdRect) {
    for (int i = 0; i < MAX_COLLECTIBLES; ++i) {
        if (collectibleActive[i] && collectiblesPool[i].collidesWith(birdRect)) {
            CollectibleType type = collectiblesPool[i].getCollectibleType();
            if (type == CollectibleType::COIN) {
                _sessionCoins++;
            } else {
                activatePowerUp(type);
            }
            collectibleActive[i] = false;
        }
    }
}

void FlappyTuckScene::activatePowerUp(CollectibleType type) {
    deactivatePowerUp(); 
    _activePowerUpType = type;
    _powerUpEndTime = millis() + POWERUP_DURATION_MS;
    if (type == CollectibleType::POWERUP_GHOST) _isGhostModeActive = true; 
    else if (type == CollectibleType::POWERUP_SLOWMO) _isSlowMotionActive = true;
}

void FlappyTuckScene::deactivatePowerUp() {
    _activePowerUpType = CollectibleType::COIN; 
    _isGhostModeActive = false; _isSlowMotionActive = false; _powerUpEndTime = 0;
}

void FlappyTuckScene::spawnFlyingEnemy() {
    if (currentLevel < LEVEL_START_FLYING_ENEMIES) return;

    int slot = getInactiveSlot(enemyActive);
    if (slot != -1) {
        float x = _gameContext->renderer->getWidth() + _gameContext->rng.next(5, 15);
        const GraphicAssetData* enemyAsset = FlappyTuckGraphics::getEnemyBirdAsset();
        float y = _gameContext->rng.next(TOP_BOTTOM_PADDING + enemyAsset->height, SCREEN_HEIGHT - TOP_BOTTOM_PADDING - enemyAsset->height * 2);
        float speedX = - ( (float)_gameContext->rng.next(6,12) / 10.0f ) - (currentLevel / 10.0f * 0.2f);
        speedX = std::max(-1.8f, speedX);

        // Since we pre-allocate FlyingEnemy instances in enemiesPool, we can safely reuse
        enemiesPool[slot].spawn(x, y, speedX);
        
        enemyActive[slot] = true;
    }
}

void FlappyTuckScene::updateEnemies(unsigned long deltaTime) {
    int currentScreenSpeedAdj = _isSlowMotionActive ? std::max(1, pipeSpeed / 2) : pipeSpeed;
    float speedScale = _isSlowMotionActive ? 0.5f : 1.0f;
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        if (enemyActive[i]) {
            enemiesPool[i].setSpeedScale(speedScale);
            enemiesPool[i].update(currentScreenSpeedAdj, deltaTime);
            if (enemiesPool[i].isOffScreen()) {
                enemyActive[i] = false;
            }
        }
    }
}

void FlappyTuckScene::checkEnemyCollisions(const Geometry::Rect& birdRect) {
    if (gameIsOver) return;
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        if (enemyActive[i] && enemiesPool[i].collidesWith(birdRect)) {
            endGame();
            break;
        }
    }
}

void FlappyTuckScene::manageObjectSpawning(unsigned long currentTime) {
    FastRNG& rng = _gameContext->rng;
    if (currentLevel >= LEVEL_START_COINS && currentTime >= _lastCoinSpawnTime + _nextCoinSpawnInterval) {
        int spawnChance = std::max(25, 75 - (currentLevel * 2)); // Increased base chance, minimum 25%
        if (static_cast<int>(rng.next(100u)) < spawnChance) {
            spawnCoin();
        }
        _lastCoinSpawnTime = currentTime;
        int32_t minCoinSpan = std::max<int32_t>(500, static_cast<int32_t>(MIN_COIN_SPAWN_INTERVAL_MS) - (currentLevel * 50));
        int32_t maxCoinSpan = std::max<int32_t>(minCoinSpan + 1, static_cast<int32_t>(MAX_COIN_SPAWN_INTERVAL_MS) - (currentLevel * 100));
        _nextCoinSpawnInterval = rng.next(minCoinSpan, maxCoinSpan + 1);
    }
    if (currentLevel >= LEVEL_START_POWERUPS && currentTime >= _lastPowerUpSpawnTime + _nextPowerUpSpawnInterval) {
        if (static_cast<int>(rng.next(100u)) < 10 + currentLevel) { spawnPowerUp(); }
        _lastPowerUpSpawnTime = currentTime;
        int32_t minPwSpan = std::max<int32_t>(4000, static_cast<int32_t>(MIN_POWERUP_SPAWN_INTERVAL_MS) - (currentLevel * 200));
        int32_t maxPwSpan = std::max<int32_t>(minPwSpan + 1, static_cast<int32_t>(MAX_POWERUP_SPAWN_INTERVAL_MS) - (currentLevel * 300));
        _nextPowerUpSpawnInterval = rng.next(minPwSpan, maxPwSpan + 1);
    }
    if (currentLevel >= LEVEL_START_FLYING_ENEMIES && currentTime >= _lastEnemySpawnTime + _nextEnemySpawnInterval) {
        if (static_cast<float>(rng.next(100u)) < 15.0f + (currentLevel * 2.5f)) { spawnFlyingEnemy(); }
        _lastEnemySpawnTime = currentTime;
        int32_t minEnemySpan = std::max<int32_t>(2000, static_cast<int32_t>(MIN_ENEMY_SPAWN_INTERVAL_MS) - (currentLevel * 150));
        int32_t maxEnemySpan = std::max<int32_t>(minEnemySpan + 1, static_cast<int32_t>(MAX_ENEMY_SPAWN_INTERVAL_MS) - (currentLevel * 250));
        _nextEnemySpawnInterval = rng.next(minEnemySpan, maxEnemySpan + 1);
    }
}
void FlappyTuckScene::drawUI(Renderer& renderer) { 
    renderer.setFont(FONT_MEDIUM); 
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    auto textWidth = [u8g2](const char* s, int fallbackCharW) -> int {
        return u8g2 ? static_cast<int>(u8g2->getStrWidth(s)) : static_cast<int>(strlen(s)) * fallbackCharW;
    };
    char buffer[20];
    snprintf(buffer, sizeof(buffer), "%d", pipePassed);
    renderer.drawTextSafe(SCREEN_WIDTH - textWidth(buffer, 5) - 2, 1, buffer); 
    snprintf(buffer, sizeof(buffer), "L:%d", currentLevel);
    renderer.drawTextSafe(2, 1, buffer);
    snprintf(buffer, sizeof(buffer), "C:%lu", static_cast<unsigned long>(_sessionCoins));
    renderer.drawTextSafe(2, SCREEN_HEIGHT - 8, buffer);
    snprintf(buffer, sizeof(buffer), "H:%lu", static_cast<unsigned long>(_highScore));
    renderer.drawTextSafe(SCREEN_WIDTH - textWidth(buffer, 5) - 2, SCREEN_HEIGHT - 8, buffer);

    if (_isGhostModeActive || _isSlowMotionActive) {
        unsigned long now = millis();
        unsigned long timeLeft = (_powerUpEndTime > now) ? (_powerUpEndTime - now) / 1000 : 0;
        const char* pType = _isGhostModeActive ? "G" : "S";
        snprintf(buffer, sizeof(buffer), "%s:%lu", pType, timeLeft);
        renderer.drawTextSafe((SCREEN_WIDTH - textWidth(buffer, 5)) / 2, 1, buffer);
    }
}

void FlappyTuckScene::drawGameOverScreen(Renderer& renderer) { 
    renderer.setFont(FONT_MEDIUM); 
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    auto centerX = [u8g2](const char* s) -> int {
        int w = u8g2 ? static_cast<int>(u8g2->getStrWidth(s)) : static_cast<int>(strlen(s)) * 6;
        return (SCREEN_WIDTH - w) / 2;
    };
    int y_pos = SCREEN_HEIGHT / 2 - 24; 
    char buffer[30];
    snprintf(buffer, sizeof(buffer), "Game Over!");
    renderer.drawTextSafe(centerX(buffer), y_pos, buffer); y_pos += 10;
    snprintf(buffer, sizeof(buffer), "Level: %d", currentLevel);
    renderer.drawTextSafe(centerX(buffer), y_pos, buffer); y_pos += 10;
    snprintf(buffer, sizeof(buffer), "Score: %d", pipePassed);
    renderer.drawTextSafe(centerX(buffer), y_pos, buffer); y_pos += 10;
    snprintf(buffer, sizeof(buffer), "Coins: %lu", static_cast<unsigned long>(_sessionCoins));
    renderer.drawTextSafe(centerX(buffer), y_pos, buffer); y_pos += 10;
    snprintf(buffer, sizeof(buffer), "Best: %lu", static_cast<unsigned long>(_highScore));
    renderer.drawTextSafe(centerX(buffer), y_pos, buffer);
}