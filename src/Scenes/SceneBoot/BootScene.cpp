#include "BootScene.h"
#include "GlobalMappings.h"
#include "Renderer.h"
#include <U8g2lib.h>
#include <Arduino.h> 
#include "SerialForwarder.h"
#include "GameStats.h" 
#include "Localization.h" 
#include "../../Helper/EffectsManager.h" 
#include "../../DebugUtils.h"
#include "../../System/GameContext.h" 
#include "SceneManager.h" 
#include "../Prequel/PrequelManager.h" // <<< NEW INCLUDE


extern String nextSceneName; 
extern bool replaceSceneStack;
extern bool sceneChangeRequested;

const unsigned char BootScene::pawBitmap[] = {
	0x10, 0x01, 0xb8, 0x03, 0xb8, 0x03, 0xb8, 0x03, 0x12, 0x09, 0x07, 0x1c, 0xe7, 0x1c, 0xf3, 0x19,
	0xf8, 0x03, 0xfc, 0x07, 0xfe, 0x0f, 0xfe, 0x0f, 0xfc, 0x07, 0xb8, 0x03 };


BootScene::BootScene() :
    tickCounter(0),
    lastPawTick(0),
    pawsDrawn(0),
    _isWakingUp(false), 
    _sleepDurationMinutes(0),
    _transitionRequested(false) 
{
    _autoCreateDialog = false;
}

BootScene::~BootScene() {
    debugPrint(DebugFeature::SCENES, "BootScene destroyed.");
}

bool BootScene::checkOverlap(int newX, int newY) {
    for (int i = 0; i < pawsDrawn; ++i) {
        int overlapBias = 2;
        bool xOverlap = (newX < pawPositions[i].x + PAW_WIDTH + overlapBias) && (newX + PAW_WIDTH + overlapBias > pawPositions[i].x);
        bool yOverlap = (newY < pawPositions[i].y + PAW_HEIGHT+ overlapBias) && (newY + PAW_HEIGHT + overlapBias > pawPositions[i].y);
        if (xOverlap && yOverlap) return true;
    }
    return false;
}

void BootScene::onSceneInit() { 
    debugPrint(DebugFeature::SCENES, "BootScene::onSceneInit");

    // Fetch directly from the global context to avoid dangling pointer issues
    if (_gameContext) {
        _isWakingUp = _gameContext->lastWakeUpInfo.wasWakeUpFromDeepSleep;
        _sleepDurationMinutes = _gameContext->lastWakeUpInfo.sleepDurationMinutes;
    }

    tickCounter = 0;
    lastPawTick = 0;
    pawsDrawn = 0;
    _transitionRequested = false; 
    memset(pawPositions, 0, sizeof(pawPositions));

    // Add entropy by mixing the pseudo-RNG with system timers and floating analog noise
    uint32_t seed = esp_random() ^ micros() ^ analogRead(34);
    randomSeed(seed);
    if (_gameContext) {
        _gameContext->rng.seed(seed);
    }
    debugPrint(DebugFeature::SCENES, "BootScene: Random seeds set using mixed entropy.");
}

void BootScene::onSceneEnter() {
    // Fetch directly from the global context
    if (_gameContext) {
        _isWakingUp = _gameContext->lastWakeUpInfo.wasWakeUpFromDeepSleep;
        _sleepDurationMinutes = _gameContext->lastWakeUpInfo.sleepDurationMinutes;
    }

    debugPrintf(DebugFeature::SCENES, "BootScene::onEnter - WakeUpMode: %s, SleepDuration: %d mins\r\n",
               _isWakingUp ? "Waking" : "Booting", _sleepDurationMinutes);

    tickCounter = 0;
    lastPawTick = 0;
    pawsDrawn = 0;
    _transitionRequested = false; 
    if (getEffectsManager()) {
        getEffectsManager()->resetFadeOut(); 
    } else {
        debugPrint(DebugFeature::SCENES, "ERROR: BootScene::onEnter - EffectsManager is NULL!");
    }
}

void BootScene::onSceneExit() {
    debugPrint(DebugFeature::SCENES, "BootScene::onExit.");
    _transitionRequested = false; 
}


void BootScene::onSceneUpdate(unsigned long deltaTime) {
    if (_transitionRequested) return; 

    if (!getEffectsManager() || !_gameContext->sceneManager || !_gameContext->prequelManager) { 
        debugPrint(DebugFeature::SCENES, "ERROR: BootScene::onSceneUpdate - Critical context members are NULL!");
        return;
    }

    unsigned long currentTime = millis();
    getEffectsManager()->update(currentTime); 

    if (getEffectsManager()->isFadeOutComplete()) { 
        debugPrint(DebugFeature::SCENES, "BootScene: Fade out reported complete by EffectsManager. Determining next scene...");
        const char* nextScene = _gameContext->prequelManager->getNextSceneNameAfterBootOrPrequel();
        _gameContext->sceneManager->requestSetCurrentScene(nextScene); 
        _transitionRequested = true; 
        return; 
    }

    if (getEffectsManager()->isFading()) { 
        return; 
    }
    
    tickCounter++;

    if (tickCounter >= maxTicks) {
        if (!getEffectsManager()->isFading()) { 
            debugPrint(DebugFeature::SCENES, "BootScene: Paw animation complete. Triggering fade out via EffectsManager.");
            getEffectsManager()->triggerFadeOutToBlack(_fadeOutDurationMs);
        }
    } else { 
        if (pawsDrawn < MAX_PAWS && tickCounter >= lastPawTick + ticksPerPaw) {
             int screenWidth = _gameContext->renderer->getWidth(); 
             int screenHeight = _gameContext->renderer->getHeight(); 
            int x = 0, y = 0;
            bool positionFound = false;
            for(int tries = 0; tries < PAW_OVERLAP_CHECK_TRIES; ++tries) {
                x = random(0, screenWidth - PAW_WIDTH);
                y = random(0, screenHeight - PAW_HEIGHT - 16); 
                if (!checkOverlap(x, y)) { positionFound = true; break; }
            }
            pawPositions[pawsDrawn].x = x;
            pawPositions[pawsDrawn].y = y;
            pawsDrawn++;
            lastPawTick = tickCounter;
        }
    }
}

void BootScene::onSceneDraw(Renderer& renderer) { 
    if (!getEffectsManager()) { 
        debugPrint(DebugFeature::SCENES, "ERROR: BootScene::onSceneDraw - EffectsManager is NULL!");
        return;
    }
    U8G2* u8g2 = _gameContext->display; 

    u8g2->setDrawColor(1);

    for (int i = 0; i < pawsDrawn; ++i) {
        u8g2->drawXBMP(renderer.getXOffset() + pawPositions[i].x,
                        renderer.getYOffset() + pawPositions[i].y,
                        PAW_WIDTH, PAW_HEIGHT,
                        pawBitmap);
    }

    const char* mainDisplayText = _isWakingUp ? loc(StringKey::BOOT_WAKING_UP) : loc(StringKey::BOOT_BOOTING);
    u8g2->setFont(FONT_MEDIUM); 
    int screenWidth = renderer.getWidth();
    int screenHeight = renderer.getHeight();

    u8g2_uint_t mainTextWidth = u8g2->getStrWidth(mainDisplayText);
    u8g2_uint_t mainTextX = (screenWidth - mainTextWidth) / 2;
    u8g2_uint_t fontHeight = u8g2->getMaxCharHeight(); 
    u8g2_uint_t textBottomMargin = 2; 
    u8g2_uint_t mainTextY;

    if (_isWakingUp && _sleepDurationMinutes > 0) {
        mainTextY = screenHeight - (2 * fontHeight + 1 + textBottomMargin); 
    } else {
        mainTextY = screenHeight - (fontHeight + textBottomMargin); 
    }
    
    u8g2->drawStr(renderer.getXOffset() + mainTextX, renderer.getYOffset() + mainTextY, mainDisplayText);

    if (_isWakingUp && _sleepDurationMinutes > 0) {
        char durationStr[40]; 
        if (_sleepDurationMinutes < 60) {
            snprintf(durationStr, sizeof(durationStr), "%s: %d min", loc(StringKey::BOOT_SLEPT_FOR), _sleepDurationMinutes);
        } else {
            int hours = _sleepDurationMinutes / 60;
            int minutes = _sleepDurationMinutes % 60;
            snprintf(durationStr, sizeof(durationStr), "%s: %dh %dm", loc(StringKey::BOOT_SLEPT_FOR), hours, minutes);
        }
        u8g2_uint_t durationTextWidth = u8g2->getStrWidth(durationStr);
        u8g2_uint_t durationTextX = (screenWidth - durationTextWidth) / 2;
        u8g2_uint_t durationTextY = mainTextY + fontHeight + 1; 
        u8g2->drawStr(renderer.getXOffset() + durationTextX, renderer.getYOffset() + durationTextY, durationStr);
    }

    getEffectsManager()->drawFadeOverlay();
}