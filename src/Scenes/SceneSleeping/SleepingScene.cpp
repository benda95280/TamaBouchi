#include "SleepingScene.h"
#include "GlobalMappings.h"
#include "SceneManager.h" 
#include "InputManager.h"
#include "Renderer.h"
#include "GameStats.h"
#include "Localization.h"
#include <U8g2lib.h>
#include "SerialForwarder.h"
#include <cmath> 
#include "../../DebugUtils.h"
#include "DialogKeys.h" 
#include "../../System/GameContext.h" 
#include "../../Helper/AssetDrawer.h" // <<< NEW INCLUDE

SleepingScene::SleepingScene() :
    _currentPhase(Phase::SLEEPING),
    _sleepIndicatorState(false),
    _lastSleepIndicatorToggleTime(0),
    _lastFlyingZSpawnTime(0),
    _currentFatigueBarDisplayValue(0.0f),
    _targetFatigueBarDisplayValue(0.0f),
    _fatigueBarAnimStartValue(0.0f),
    _fatigueBarAnimStartTime(0),
    _isFatigueBarAnimating(false),
    _fatigueBarPatternOffset(0),
    _lastFatigueBarPatternUpdateTime(0),
    _wakeUpAnimationStartTime(0),
    _fatigueBarY(0.0f),
    _fatigueBarVY(0.0f)
{
}

SleepingScene::~SleepingScene() {
    debugPrint(DebugFeature::SCENES, "SleepingScene destroyed.");
}

void SleepingScene::onSceneInit() { 
    debugPrint(DebugFeature::SCENES, "SleepingScene::onSceneInit");
}

void SleepingScene::registerSceneInputs() {
    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this]() { onWakeUpAttemptPress(); }, DLG_KEY_OK);
}

void SleepingScene::onSceneEnter() {
    debugPrint(DebugFeature::SCENES, "SleepingScene::onSceneEnter");

    Renderer& renderer = *_gameContext->renderer;
    GraphicAssetData staticAsset;
    int charW = 32; 
    int charH = 32; 
    if (_gameContext->characterManager && _gameContext->characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, staticAsset) && staticAsset.isValid()) {
        charW = staticAsset.width;
        charH = staticAsset.height;
    }
    _targetEggX = (renderer.getWidth() - charW) / 2;
    _targetEggY = (renderer.getHeight() - charH) / 2;
    
    _currentPhase = Phase::SLEEPING;
    unsigned long currentTime = _gameContext->currentTime;
    _lastSleepIndicatorToggleTime = currentTime;
    _lastFlyingZSpawnTime = currentTime;
    if (getParticleSystem()) getParticleSystem()->reset();
    if (getDialogBox()) getDialogBox()->close();

    _currentFatigueBarDisplayValue = 0.0f;
    _fatigueBarAnimStartValue = 0.0f;
    _targetFatigueBarDisplayValue = 100.0f - (float)_gameContext->gameStats->fatigue;
    _fatigueBarAnimStartTime = currentTime;
    _isFatigueBarAnimating = true;
    _fatigueBarPatternOffset = 0;
    _lastFatigueBarPatternUpdateTime = currentTime;

    _fatigueBarY = renderer.getYOffset() + renderer.getHeight() - FATIGUE_BAR_HEIGHT - FATIGUE_BAR_Y_OFFSET;
    _fatigueBarVY = 0.0f;
    _wakeUpAnimationStartTime = 0;

    debugPrintf(DebugFeature::SCENES, "SleepingScene: Fatigue bar animation target: %.1f\r\n", _targetFatigueBarDisplayValue);
}

void SleepingScene::onSceneExit() {
    debugPrint(DebugFeature::SCENES, "SleepingScene::onSceneExit");
    if (getParticleSystem()) getParticleSystem()->reset();
    _isFatigueBarAnimating = false; 
}

void SleepingScene::onSceneUpdate(unsigned long deltaTime) {
    unsigned long currentTime = millis();

    GameStats* gameStats = _gameContext->gameStats;

    if (_currentPhase == Phase::WAKING_UP) {
        _fatigueBarVY += BAR_GRAVITY;
        _fatigueBarY += _fatigueBarVY;
        if (getParticleSystem()) getParticleSystem()->update(currentTime, deltaTime);

        if (currentTime >= _wakeUpAnimationStartTime + WAKE_UP_ANIMATION_DURATION_MS) {
            _gameContext->sceneManager->requestSetCurrentScene("MAIN");
        }
        return;
    }

    // --- SLEEPING Phase Logic ---
    updateSleepState(currentTime, deltaTime);
    
    float currentRestPercentage = 100.0f - (float)gameStats->fatigue;
    if (!_isFatigueBarAnimating && fabsf(currentRestPercentage - _targetFatigueBarDisplayValue) > 0.5f) {
        debugPrintf(DebugFeature::SCENES, "SleepingScene: Fatigue changed. Animating bar from %.1f to %.1f.\r\n", _currentFatigueBarDisplayValue, currentRestPercentage);
        _fatigueBarAnimStartValue = _currentFatigueBarDisplayValue;
        _targetFatigueBarDisplayValue = currentRestPercentage;
        _fatigueBarAnimStartTime = currentTime;
        _isFatigueBarAnimating = true;
    }
    
    updateFatigueBarAnimation(currentTime);

    if (currentTime - _lastFatigueBarPatternUpdateTime >= FATIGUE_BAR_PATTERN_UPDATE_MS) {
        _lastFatigueBarPatternUpdateTime = currentTime;
        _fatigueBarPatternOffset = (_fatigueBarPatternOffset + 1) % (FATIGUE_BAR_PATTERN_STRIPE_WIDTH + FATIGUE_BAR_PATTERN_SPACING);
    }

    if (getDialogBox() && getDialogBox()->isActive()) {
        getDialogBox()->update(currentTime);
        if (getDialogBox()->isTemporary()) { /* Allow background updates */ }
        else { return; } 
    }

    if (!gameStats->isSleeping) {
        debugPrint(DebugFeature::SCENES, "SleepingScene: Detected wake up. Starting wake-up animation.");
        _currentPhase = Phase::WAKING_UP;
        _wakeUpAnimationStartTime = currentTime;
        _fatigueBarVY = -1.5f; // Initial upward pop before falling
        if (getParticleSystem()) {
            getParticleSystem()->spawnParticle(
                _targetEggX, _targetEggY, 0, -0.5f,
                WAKE_UP_ANIMATION_DURATION_MS - 500, 'Z', FONT_LARGE, DrawMode::Solid
            );
        }
    }
}

void SleepingScene::updateFatigueBarAnimation(unsigned long currentTime) {
    if (!_isFatigueBarAnimating) return;
    unsigned long elapsedTime = currentTime - _fatigueBarAnimStartTime;
    float progress = 1.0f; 
    if (FATIGUE_BAR_ANIM_DURATION_MS > 0 && elapsedTime < FATIGUE_BAR_ANIM_DURATION_MS) {
        progress = (float)elapsedTime / (float)FATIGUE_BAR_ANIM_DURATION_MS;
    }
    _currentFatigueBarDisplayValue = _fatigueBarAnimStartValue + (_targetFatigueBarDisplayValue - _fatigueBarAnimStartValue) * progress;
    
    if (progress >= 1.0f) {
        _currentFatigueBarDisplayValue = _targetFatigueBarDisplayValue; 
        _isFatigueBarAnimating = false;
    }
}

void SleepingScene::updateSleepState(unsigned long currentTime, unsigned long deltaTime) {
    if (currentTime - _lastSleepIndicatorToggleTime >= SLEEP_INDICATOR_TOGGLE_MS) {
        _sleepIndicatorState = !_sleepIndicatorState;
        _lastSleepIndicatorToggleTime = currentTime;
    }

    if (getParticleSystem()) {
        if (_currentPhase == Phase::SLEEPING && currentTime - _lastFlyingZSpawnTime >= FLYING_Z_SPAWN_INTERVAL_MS) {
            _lastFlyingZSpawnTime = currentTime;
            if (!_gameContext->characterManager) return;

            GraphicAssetData baseAsset;
            int charW = 32;
            if (_gameContext->characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, baseAsset) && baseAsset.isValid()) {
                charW = baseAsset.width;
            }
            float spawnX = _targetEggX + _gameContext->rng.next(charW / 4, charW * 3 / 4);
            float spawnY = _targetEggY - 5; 
            float driftX = _gameContext->rng.nextFloat(-0.1f, 0.11f) * FLYING_Z_SPEED_X_VAR;

getParticleSystem()->spawnParticle(
    spawnX, spawnY, driftX, FLYING_Z_SPEED_Y,
    FLYING_Z_LIFETIME_MS, 'z', FONT_SMALL, DrawMode::Solid
);
        }
        getParticleSystem()->update(currentTime, deltaTime);
    }
}

void SleepingScene::onSceneDraw(Renderer& renderer) { 
    U8G2* u8g2 = _gameContext->display;

    u8g2->setDrawColor(1); 
    drawCharacter(renderer);
    if (_currentPhase == Phase::SLEEPING) {
        drawSleepIndicator(renderer); 
    } else if (_currentPhase == Phase::WAKING_UP) {
        if (getParticleSystem()) getParticleSystem()->draw();
    }
    drawFatigueBar(renderer);
    if (getDialogBox() && getDialogBox()->isActive()) { getDialogBox()->draw(); }
}

void SleepingScene::drawCharacter(Renderer& renderer) {
    if (!_gameContext->characterManager) return; 
    U8G2* u8g2 = _gameContext->display;
    CharacterManager* characterManager = _gameContext->characterManager;

    GraphicAssetData baseAsset;
    if (characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, baseAsset) && baseAsset.isValid()) {
        AssetDrawer::draw(renderer, _targetEggX, _targetEggY, baseAsset);
    } else {
        debugPrint(DebugFeature::SCENES, "SleepingScene Warning: STATIC_IDLE character bitmap not available!");
    }
}

void SleepingScene::drawSleepIndicator(Renderer& renderer) {
    if (!_gameContext->characterManager) return; 
    U8G2* u8g2 = _gameContext->display;
    CharacterManager* characterManager = _gameContext->characterManager;

    GraphicAssetData baseAsset;
    if (!characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, baseAsset) || !baseAsset.isValid()) {
        debugPrint(DebugFeature::SCENES, "SleepingScene: Could not get base asset dimensions for sleep indicator.");
        return;
    }
    const char* zChar1 = _sleepIndicatorState ? "z" : "Z";
    const char* zChar2 = _sleepIndicatorState ? "Z" : "z";
    int zX1 = _targetEggX - 6; int zY1 = _targetEggY + 3;
    int zX2 = _targetEggX + baseAsset.width - 2; int zY2 = _targetEggY + 6;
    uint8_t originalDrawColor = u8g2->getDrawColor(); 
    u8g2->setFont(FONT_MEDIUM); u8g2->setDrawColor(1); 
    u8g2->drawStr(renderer.getXOffset() + zX1, renderer.getYOffset() + zY1, zChar1);
    u8g2->drawStr(renderer.getXOffset() + zX2, renderer.getYOffset() + zY2, zChar2);
    if (getParticleSystem()) { getParticleSystem()->draw(); }
    u8g2->setDrawColor(originalDrawColor); 
}

void SleepingScene::drawFatigueBar(Renderer& renderer) {
    U8G2* u8g2 = _gameContext->display;
    
    int barX = renderer.getXOffset() + (renderer.getWidth() - FATIGUE_BAR_WIDTH) / 2;
    int barY = static_cast<int>(roundf(_fatigueBarY)); 
    
    if (barY > renderer.getYOffset() + renderer.getHeight() || barY + FATIGUE_BAR_HEIGHT < renderer.getYOffset()) {
        return;
    }

    // FIX: Unified mapping bounds to GameStats globally defined limits
    int fillW = map(static_cast<long>(_currentFatigueBarDisplayValue), 0, GameStats::STAT_MAX_GENERAL, 0, FATIGUE_BAR_WIDTH - 2);
    fillW = std::max(0, std::min(FATIGUE_BAR_WIDTH - 2, fillW));
    uint8_t originalDrawColor = u8g2->getDrawColor();
    
    u8g2->setDrawColor(1); 
    u8g2->drawRFrame(barX, barY, FATIGUE_BAR_WIDTH, FATIGUE_BAR_HEIGHT, FATIGUE_BAR_CORNER_RADIUS);
    
    if (fillW > 0) {
        u8g2->drawRBox(barX + 1, barY + 1, fillW, FATIGUE_BAR_HEIGHT - 2, FATIGUE_BAR_CORNER_RADIUS > 0 ? FATIGUE_BAR_CORNER_RADIUS -1 : 0);
    }
    
    if (fillW > 0) {
        u8g2->setClipWindow(barX + 1, barY + 1, barX + 1 + fillW, barY + 1 + FATIGUE_BAR_HEIGHT - 2);
        u8g2->setDrawColor(0); 
        
        const int barInnerH = FATIGUE_BAR_HEIGHT - 2;
        const int patternCycle = FATIGUE_BAR_PATTERN_STRIPE_WIDTH + FATIGUE_BAR_PATTERN_SPACING;
        
        for (int x_base = -barInnerH - patternCycle; x_base < fillW; x_base += patternCycle) {
            for (int i = 0; i < FATIGUE_BAR_PATTERN_STRIPE_WIDTH; ++i) {
                int line_x_start = x_base + _fatigueBarPatternOffset + i;
                int line_x1 = barX + 1 + line_x_start;
                int line_y1 = barY + 1;
                int line_x2 = line_x1 - barInnerH;
                int line_y2 = line_y1 + barInnerH;
                u8g2->drawLine(line_x1, line_y1, line_x2, line_y2);
            }
        }
        
        u8g2->setMaxClipWindow(); 
    }
    
    u8g2->setDrawColor(originalDrawColor); 
}

void SleepingScene::onWakeUpAttemptPress() {
    if (_currentPhase != Phase::SLEEPING) {
        debugPrintf(DebugFeature::SCENES, "Ignoring wake up attempt, current phase is %d\r\n", (int)_currentPhase);
        return;
    }
    attemptToWakeUp();
}

void SleepingScene::attemptToWakeUp() {
    if (!getDialogBox() || !_gameContext->sceneManager) { 
        debugPrint(DebugFeature::SCENES, "Error: Critical context members null in SleepingScene::attemptToWakeUp");
        return;
    }
    GameStats* gameStats = _gameContext->gameStats; 

    if (!gameStats->isSleeping) return; 

    if (gameStats->fatigue > WAKE_FATIGUE_THRESHOLD) {
        debugPrintf(DebugFeature::SCENES, "SleepingScene: Attempt wake FAILED (Fatigue %d > %d).\r\n",
                   gameStats->fatigue, WAKE_FATIGUE_THRESHOLD);
        getDialogBox()->showTemporary(loc(StringKey::DIALOG_STILL_TOO_TIRED));
    } else {
        debugPrint(DebugFeature::SCENES, "SleepingScene: Attempt wake OK. Setting isSleeping to false.");
        gameStats->setIsSleeping(false);
    }
}
