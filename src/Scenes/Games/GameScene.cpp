#include "GameScene.h"
#include "SceneManager.h"
#include "GameStats.h"
#include "Localization.h"
#include "SerialForwarder.h"
#include "../../DebugUtils.h"
#include "DialogKeys.h" 
#include "../../System/GameContext.h" 
#include "InputManager.h"
#include "../../DialogBox/DialogBox.h"

GameScene::GameScene() :
    _gameStartTimeMs(0),
    _lastFatigueUpdateTimeMs(0),
    _isPausedByFatigue(false),
    _lowFatigueWarningShown(false),
    _highFatigueWarningShown(false)
{
    _autoCreateDialog = false;
    debugPrint(DebugFeature::SCENES, "GameScene constructor");
}

GameScene::~GameScene() {
    debugPrint(DebugFeature::SCENES, "GameScene destructor");
}

void GameScene::onSceneInit() { 
    debugPrint(DebugFeature::SCENES, "GameScene::onSceneInit");
}

void GameScene::onEnter() {
    BaseGameScene::onEnter();
    _gameStartTimeMs = millis();
    _lastFatigueUpdateTimeMs = _gameStartTimeMs;
    _isPausedByFatigue = false;
    _lowFatigueWarningShown = false;
    _highFatigueWarningShown = false;
    
    debugPrint(DebugFeature::SCENES, "GameScene::onEnter");
}

void GameScene::onExit() {
    if (getDialogBox()) getDialogBox()->close();
    BaseGameScene::onExit();
    debugPrint(DebugFeature::SCENES, "GameScene::onExit");
}

void GameScene::onSceneUpdate(unsigned long deltaTime) {
    unsigned long currentTime = millis();

    if (getDialogBox() && getDialogBox()->isActive()) {
        getDialogBox()->update(currentTime);
    }
    
    if (_isPausedByFatigue && getDialogBox() && getDialogBox()->isActive()) {
        return; 
    } else if (_isPausedByFatigue && getDialogBox() && !getDialogBox()->isActive()) {
        if (_gameContext && _gameContext->gameStats && _gameContext->gameStats->fatigue < FATIGUE_MAX_EXIT_THRESHOLD) {
            _isPausedByFatigue = false;
            onGameResumedFromFatiguePause();
            debugPrint(DebugFeature::SCENES, "GameScene: Resumed from fatigue pause.");
        } else {
            debugPrint(DebugFeature::SCENES, "GameScene: Still max fatigue after pause. Forcing sleep.");
            _gameContext->gameStats->setIsSleeping(true);
            _gameContext->sceneManager->requestSetCurrentScene("SLEEPING");
            return;
        }
    }
    
    handleFatigueManagement(currentTime);
}

void GameScene::onSceneDraw(Renderer& renderer) { 
    if (getDialogBox() && getDialogBox()->isActive()) {
        getDialogBox()->draw();
    }
}

bool GameScene::isFatigueDialogActive() const {
    const DialogBox* db = getDialogBox();
    return db && db->isActive();
}

bool GameScene::handleDialogKeyPress(uint8_t keyCode) {
    DialogBox* dialog = getDialogBox();
    if (dialog && dialog->isActive()) {
        debugPrintf(DebugFeature::SCENES, "GameScene::handleDialogKeyPress: Dialog active, processing key %d\r\n", keyCode);
        switch (keyCode) {
            case DLG_KEY_UP:
                dialog->scrollUp();
                return true;
            case DLG_KEY_DOWN:
                dialog->scrollDown();
                return true;
            case DLG_KEY_OK:
                if (dialog->isTemporary()) {
                    dialog->close();
                } else {
                    if (dialog->isAtBottom()) dialog->close();
                    else dialog->scrollDown();
                }
                return true;
            case DLG_KEY_CANCEL:
                dialog->close();
                return true;
            default:
                debugPrintf(DebugFeature::SCENES, "GameScene::handleDialogKeyPress: Key %d not handled by standard dialog logic.\r\n", keyCode);
                return false;
        }
    }
    return false;
}

void GameScene::signalGameExit(bool completedSuccessfully, uint32_t pointsEarned) {
    debugPrintf(DebugFeature::SCENES, "GameScene: Signaling game exit. Success: %s, Points: %u\r\n",
               completedSuccessfully ? "true" : "false", pointsEarned);

    if (_gameContext && _gameContext->gameStats && pointsEarned > 0) {
        _gameContext->gameStats->addPoints(pointsEarned);
    }

    if (_gameContext && _gameContext->sceneManager) {
        const char* prevScene = _gameContext->sceneManager->getPreviousSceneName();
        // If we came from a menu (like PLAY_MENU), return to it.
        // Otherwise, default to ACTIONS.
        if (prevScene && prevScene[0] != '\0' && strcmp(prevScene, "UNKNOWN") != 0 && strcmp(prevScene, "FLAPPY_GAME") != 0) {
            debugPrintf(DebugFeature::SCENES, "GameScene: Returning to previous scene: %s\r\n", prevScene);
            _gameContext->sceneManager->requestSetCurrentScene(prevScene);
        } else {
            _gameContext->sceneManager->requestSetCurrentScene("ACTIONS");
        }
    } else {
        debugPrint(DebugFeature::SCENES, "Error: SceneManager (via context) is null. Cannot signal game exit.");
    }

    if (_isPausedByFatigue) {
        _isPausedByFatigue = false;
        onGameResumedFromFatiguePause(); 
    }
}

unsigned long GameScene::getGameDurationMs() const {
    return millis() - _gameStartTimeMs;
}

void GameScene::handleFatigueManagement(unsigned long currentTime) {
    if (!_gameContext || !_gameContext->gameStats) return;
    GameStats* gameStats = _gameContext->gameStats;


    if (currentTime - _lastFatigueUpdateTimeMs >= FATIGUE_INCREASE_INTERVAL_MS) {
        unsigned long intervalsPassed = (currentTime - _lastFatigueUpdateTimeMs) / FATIGUE_INCREASE_INTERVAL_MS;
        _lastFatigueUpdateTimeMs += intervalsPassed * FATIGUE_INCREASE_INTERVAL_MS; 
        uint8_t oldFatigue = gameStats->fatigue;
        gameStats->setFatigue(GameMath::applyStatDelta(gameStats->fatigue, FATIGUE_PER_INTERVAL * intervalsPassed));
        if (gameStats->fatigue != oldFatigue) {
            debugPrintf(DebugFeature::SCENES, "GameScene: Fatigue increased by %u to %u during play.\r\n", (FATIGUE_PER_INTERVAL * intervalsPassed), gameStats->fatigue);
        }
    }

    DialogBox* db = getDialogBox();

    if (gameStats->fatigue >= FATIGUE_MAX_EXIT_THRESHOLD) {
        debugPrint(DebugFeature::SCENES, "GameScene: Fatigue MAXED OUT! Forcing sleep.");
        _gameContext->gameStats->setIsSleeping(true);
        _gameContext->sceneManager->requestSetCurrentScene("SLEEPING");
        return;
    } else if (gameStats->fatigue >= FATIGUE_WARNING_HIGH_THRESHOLD) {
        if (!_highFatigueWarningShown && !(db && db->isActive())) { 
            showFatigueWarningDialog(gameStats->fatigue);
            _highFatigueWarningShown = true;
            _lowFatigueWarningShown = true; 
            _isPausedByFatigue = true;
            onGamePausedByFatigue();
            debugPrint(DebugFeature::SCENES, "GameScene: High fatigue warning. Game paused.");
        }
    } else if (gameStats->fatigue >= FATIGUE_WARNING_LOW_THRESHOLD) {
        if (!_lowFatigueWarningShown && !(db && db->isActive())) { 
            showFatigueWarningDialog(gameStats->fatigue);
            _lowFatigueWarningShown = true;
            debugPrint(DebugFeature::SCENES, "GameScene: Low fatigue warning.");
        }
    } else {
        _lowFatigueWarningShown = false;
        _highFatigueWarningShown = false;
        if (_isPausedByFatigue && !(db && db->isActive())) { 
            _isPausedByFatigue = false;
            onGameResumedFromFatiguePause();
             debugPrint(DebugFeature::SCENES, "GameScene: Fatigue dropped, resuming game from pause.");
        }
    }
}

void GameScene::showFatigueWarningDialog(uint8_t currentFatigue) {
    DialogBox* db = getDialogBox();
    if (db) {
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "%s (%d%%)", loc(StringKey::DIALOG_NOT_TIRED_ENOUGH), currentFatigue); 
        db->showTemporary(buffer, 3000); 
    }
}

void GameScene::onGamePausedByFatigue() {
    debugPrint(DebugFeature::SCENES, "GameScene Base: Game paused by fatigue.");
}

void GameScene::onGameResumedFromFatiguePause() {
    debugPrint(DebugFeature::SCENES, "GameScene Base: Game resumed from fatigue pause.");
}