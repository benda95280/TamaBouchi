#include "MainScene.h"
#include "../../System/GameContext.h"
#include "../../Helper/EffectsManager.h"
#include "SceneManager.h"
#include "InputManager.h"
#include "Renderer.h"
#include <U8g2lib.h>
#include "GameStats.h"
#include "IconMenuManager.h"
#include <Arduino.h>
#include <memory>
#include "Character/CharacterManager.h"
#include <cmath>
#include "../../DialogBox/DialogBox.h"
#include "../../Helper/PathGenerator.h"
#include "IdleAnimationController.h" 
#include "ProceduralBackground.h"
#include "../../DebugUtils.h"
#include "../../GlobalMappings.h"
#include "../../Helper/DrawColorGuard.h"
#include "../../Helper/AssetDrawer.h"
#include "../../Transitions/PageFlipTransition.h"


MainScene::MainScene() : currentPhase(AnimationPhase::PHASE_IDLE),
                         _nextIdleAnimTime(0),
                         showMenus(false),
                         _topMenuYCurrent(0.0f),
                         _bottomMenuYCurrent(0.0f),
                         _topMenuYTarget(0.0f),
                         _bottomMenuYTarget(0.0f),
                         _isFirstEntry(true)
{
}

void MainScene::onSceneInit()
{
    debugPrint(DebugFeature::SCENES, "MainScene::init");

    if (_gameContext->characterManager && _gameContext->gameStats)
    {
        _gameContext->characterManager->init(_gameContext->gameStats);
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "ERROR: CharacterManager or GameStats (via context) is null in MainScene init!");
    }

    _isFirstEntry = true;
    showMenus = false;
    currentAnimation.reset();
    _nextIdleAnimTime = 0;

    _iconMenuManager.init(*_gameContext->renderer, *_gameContext->gameStats);
    _idleAnimController.init(*_gameContext->renderer, _gameContext->characterManager, _gameContext->pathGenerator, &_gameContext->rng);
    // _proceduralBackground is initialized in onSceneEnter() once charCoreRect is computed.

    // Initialize Weather exclusively for MainScene
    _weatherManager = std::make_unique<WeatherManager>(*_gameContext);
    _gameContext->weatherManager = _weatherManager.get();
    _weatherManager->init();

    debugPrint(DebugFeature::SCENES, "MainScene Initialized - Ready for onEnter.");
}

void MainScene::registerSceneInputs()
{
    registerInput(EDGE_Button::LEFT, EDGE_Event::CLICK, [this](){ 
        this->onLeftClick(); 
    });
    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this](){ 
        this->onSelectClick(); 
    });
    registerInput(EDGE_Button::RIGHT, EDGE_Event::CLICK, [this](){ 
        this->onRightClick(); 
    });
}
void MainScene::onSceneEnter()
{
    debugPrint(DebugFeature::SCENES, "MainScene::onEnter");

    if (_gameContext->gameStats->isSleeping)
    {
        debugPrint(DebugFeature::SCENES, "MainScene::onEnter - Game is already in sleeping state. Switching to SleepingScene.");
        _gameContext->sceneManager->requestSetCurrentScene("SLEEPING");
        return;
    }

    // Ensure WeatherManager exists when re-entering a stacked MainScene (onSceneExit resets it)
    if (!_weatherManager) {
        _weatherManager = std::make_unique<WeatherManager>(*_gameContext);
        _gameContext->weatherManager = _weatherManager.get();
        _weatherManager->init();
    }

    _gameContext->characterManager->updateLevel(_gameContext->gameStats->age);
    _lastHandledAge = _gameContext->gameStats->age;
    _lastManagedLevel = _gameContext->characterManager->getCurrentManagedLevel();

    _iconMenuManager.setupLayout();
    _iconMenuManager.resetSelection();

    // --- Calculate Character Home Rect and Init Background ---
    const GraphicAssetData* staticAsset = _gameContext->characterManager->getGraphicAssetDataPtr(GraphicType::STATIC_IDLE);
    if (!staticAsset) {
        debugPrint(DebugFeature::SCENES, "ERROR: STATIC_IDLE asset not found in onEnter!");
        return;
    }

    targetEggX = (_gameContext->renderer->getWidth() - staticAsset->width) / 2;
    targetEggY = (_gameContext->renderer->getHeight() - staticAsset->height) / 2;
    
    // Define a smaller "core" rect for collision to account for transparency
    const int corePaddingX = 4;
    const int corePaddingY = 2;
    Rect charCoreRect = {
        targetEggX + corePaddingX, 
        targetEggY + corePaddingY, 
        staticAsset->width - (corePaddingX * 2), 
        staticAsset->height - (corePaddingY * 2)
    };

    _proceduralBackground.init(*_gameContext, charCoreRect);
    // --- End Background Init ---

    _idleAnimController.reset(); 

    currentAnimation.reset();
    if (getDialogBox())
        getDialogBox()->close();

    const GraphicAssetData* downingAsset = _gameContext->characterManager->getGraphicAssetDataPtr(GraphicType::DOWNING_SHEET);

    showMenus = false; // Default to hidden
    debugPrint(DebugFeature::SCENES, "MainScene::onEnter - showMenus set to false (hidden by default)");

    Renderer& renderer = *_gameContext->renderer;
    float onScreenTopY = static_cast<float>(renderer.getYOffset());
    float onScreenBottomY = static_cast<float>(renderer.getYOffset() + renderer.getHeight() - MENU_BAR_HEIGHT);
    float offScreenTopY = static_cast<float>(renderer.getYOffset() - MENU_BAR_HEIGHT - 1);
    float offScreenBottomY = static_cast<float>(renderer.getYOffset() + renderer.getHeight() + 1);

    const char* previousScene = _gameContext->sceneManager->getPreviousSceneName();
    bool fromSleep = (previousScene && strcmp(previousScene, "SLEEPING") == 0);
    
    debugPrintf(DebugFeature::SCENES, "MainScene: Entering from scene '%s'. Is it from sleep? %s\r\n", previousScene ? previousScene : "NULL", fromSleep ? "Yes" : "No");

    if (_isFirstEntry && !fromSleep)
    {
        debugPrint(DebugFeature::SCENES, "MainScene: Playing entry animation.");
        _isFirstEntry = false;
        currentPhase = AnimationPhase::PHASE_FALLING;
        showMenus = false;
        _topMenuYCurrent = offScreenTopY;
        _bottomMenuYCurrent = offScreenBottomY;
        _topMenuYTarget = offScreenTopY;
        _bottomMenuYTarget = offScreenBottomY;

        if (staticAsset)
        {
            int startX = targetEggX;
            int startY = -staticAsset->height;
            currentAnimation.init(renderer);
            currentAnimation.start(staticAsset, startX, startY, targetEggX, targetEggY, FALLING_ANIMATION_DURATION_MS);
            debugPrint(DebugFeature::SCENES, "MainScene::onEnter - FALLING animation created.");
            unsigned long downingTotalDur = downingAsset && downingAsset->isSpritesheet() ? (downingAsset->frameDurationMs * downingAsset->frameCount) : 0;
            scheduleNextIdleAnimation(millis() + FALLING_ANIMATION_DURATION_MS + downingTotalDur + 1000);
        }
        else
        {
            debugPrint(DebugFeature::SCENES, "ERROR: static assets not available in onEnter, cannot create FALLING animation.");
            currentPhase = AnimationPhase::PHASE_IDLE;
            showMenus = !(_gameContext->gameStats && _gameContext->gameStats->isSleeping);
            _iconMenuManager.resetSelection();
            scheduleNextIdleAnimation(millis());
        }
    }
    else 
    {
        debugPrint(DebugFeature::SCENES, "MainScene: Waking from sleep or re-entering, skipping entry animation.");
        currentPhase = AnimationPhase::PHASE_IDLE;
        scheduleNextIdleAnimation(millis());
        
        if (showMenus)
        { 
            _iconMenuManager.resetSelection();
            _topMenuYCurrent = onScreenTopY;
            _bottomMenuYCurrent = onScreenBottomY;
        }
        else
        { 
            _topMenuYCurrent = offScreenTopY;
            _bottomMenuYCurrent = offScreenBottomY;
        }
        _topMenuYTarget = _topMenuYCurrent;
        _bottomMenuYTarget = _bottomMenuYCurrent;
    }
}

void MainScene::onSceneExit()
{
    debugPrint(DebugFeature::SCENES, "MainScene::onExit");
    currentAnimation.reset();
    _iconMenuManager.resetSelection();
    _idleAnimController.reset(); 
    showMenus = false;
    currentPhase = AnimationPhase::PHASE_IDLE;
    
    // Free weather memory when leaving main scene
    _gameContext->weatherManager = nullptr;
    _weatherManager.reset();
}
void MainScene::scheduleNextIdleAnimation(unsigned long currentTime)
{
    unsigned long randomInterval = _gameContext->rng.next(MIN_IDLE_ANIM_INTERVAL_MS, MAX_IDLE_ANIM_INTERVAL_MS + 1);
    _nextIdleAnimTime = currentTime + randomInterval;
    debugPrintf(DebugFeature::SCENES, "MainScene: Next random idle animation scheduled for %lu ms from now (at %lu)\r\n", randomInterval, _nextIdleAnimTime);
}

bool MainScene::triggerSnoozeAnimation()
{
    if (currentAnimation.isAnimating() || currentPhase != AnimationPhase::PHASE_IDLE || _gameContext->gameStats->isSleeping || showMenus)
    {
        debugPrint(DebugFeature::SCENES, "MainScene: Cannot trigger Snooze: Main animation, sleep, menu active, or not idle.");
        return false;
    }
    bool success = _idleAnimController.triggerSnoozeAnimation(millis(), targetEggX, targetEggY);
    if (success)
        _nextIdleAnimTime = 0; 
    return success;
}
bool MainScene::triggerLeanAnimation()
{
    if (currentAnimation.isAnimating() || currentPhase != AnimationPhase::PHASE_IDLE || _gameContext->gameStats->isSleeping || showMenus)
    {
        debugPrint(DebugFeature::SCENES, "MainScene: Cannot trigger Lean: Main animation, sleep, menu active, or not idle.");
        return false;
    }
    bool success = _idleAnimController.triggerLeanAnimation(millis(), targetEggX, targetEggY);
    if (success)
        _nextIdleAnimTime = 0;
    return success;
}
bool MainScene::triggerPathAnimation()
{
    if (currentAnimation.isAnimating() || currentPhase != AnimationPhase::PHASE_IDLE || _gameContext->gameStats->isSleeping || showMenus)
    {
        debugPrint(DebugFeature::SCENES, "MainScene: Cannot trigger Path: Main animation, sleep, menu active, or not idle.");
        return false;
    }
    bool success = _idleAnimController.triggerPathAnimation(millis());
    if (success)
        _nextIdleAnimTime = 0;
    return success;
}
void MainScene::updateMenuAnimations(float dt)
{
    Renderer& renderer = *_gameContext->renderer;

    float onScreenTopY = static_cast<float>(renderer.getYOffset());
    float onScreenBottomY = static_cast<float>(renderer.getYOffset() + renderer.getHeight() - MENU_BAR_HEIGHT);
    float offScreenTopY = static_cast<float>(renderer.getYOffset() - MENU_BAR_HEIGHT - 1);
    float offScreenBottomY = static_cast<float>(renderer.getYOffset() + renderer.getHeight() + 1);

    if (showMenus)
    {
        _topMenuYTarget = onScreenTopY;
        _bottomMenuYTarget = onScreenBottomY;
    }
    else
    {
        _topMenuYTarget = offScreenTopY;
        _bottomMenuYTarget = offScreenBottomY;
    }

    float interpStep = MENU_ANIMATION_SPEED * dt;
    if (interpStep > 1.0f) interpStep = 1.0f; 

    auto interpolateMenu =[](float& current, float target, float step) {
        if (fabsf(current - target) > 0.5f) current += (target - current) * step;
        else current = target;
    };
    interpolateMenu(_topMenuYCurrent, _topMenuYTarget, interpStep);
    interpolateMenu(_bottomMenuYCurrent, _bottomMenuYTarget, interpStep);

}
void MainScene::onSceneUpdate(unsigned long deltaTime)
{
    unsigned long currentTime = _gameContext ? _gameContext->currentTime : millis();
    float dtSeconds = deltaTime / 1000.0f;

    float currentWind = _weatherManager ? _weatherManager->getActualWindFactor() : 0.0f;
    _proceduralBackground.update(currentTime, currentWind);
    
    if (_weatherManager) {
        _weatherManager->update(currentTime);
    }
    
    updateMenuAnimations(dtSeconds); 

    if (_gameContext->gameStats->age != _lastHandledAge)
    {
        _lastHandledAge = _gameContext->gameStats->age;
        _gameContext->characterManager->updateLevel(_lastHandledAge);
        const uint32_t newManagedLevel = _gameContext->characterManager->getCurrentManagedLevel();
        if (newManagedLevel != _lastManagedLevel)
        {
            _lastManagedLevel = newManagedLevel;
            GraphicAssetData staticAsset;
            if (_gameContext->characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, staticAsset) && staticAsset.isValid()) {
                const int corePaddingX = 4;
                const int corePaddingY = 2;
                Rect charCoreRect = {
                    targetEggX + corePaddingX,
                    targetEggY + corePaddingY,
                    staticAsset.width - (corePaddingX * 2),
                    staticAsset.height - (corePaddingY * 2)
                };
                _proceduralBackground.init(*_gameContext, charCoreRect);
            }
            debugPrintf(DebugFeature::SCENES, "MainScene::update - Character level updated to %lu (age %lu), background regenerated.\r\n",
                        static_cast<unsigned long>(newManagedLevel), static_cast<unsigned long>(_lastHandledAge));
        }
    }

    if (getDialogBox() && getDialogBox()->isActive())
    {
        getDialogBox()->update(currentTime);
    }

    if (currentAnimation.isAnimating())
    { 
        bool stillAnimating = currentAnimation.update(currentTime);
        if (!stillAnimating)
        {
            const GraphicAssetData* downingAsset = _gameContext->characterManager->getGraphicAssetDataPtr(GraphicType::DOWNING_SHEET);

            if (currentPhase == AnimationPhase::PHASE_FALLING)
            {
                currentPhase = AnimationPhase::DOWNING;
                currentAnimation.reset();
                if (_gameContext->renderer && downingAsset && downingAsset->isSpritesheet())
                {
                    currentAnimation.init(*_gameContext->renderer);
                    currentAnimation.start(downingAsset, targetEggX, targetEggY, 1);
                }
                else
                {
                    debugPrint(DebugFeature::SCENES, "Error: Missing assets/renderer for DOWNING animation, skipping to IDLE.");
                    currentPhase = AnimationPhase::PHASE_IDLE;
                    showMenus = false;
                    _iconMenuManager.resetSelection();
                    scheduleNextIdleAnimation(currentTime);
                }
            }
            else if (currentPhase == AnimationPhase::DOWNING)
            {
                currentPhase = AnimationPhase::PHASE_IDLE;
                currentAnimation.reset();
                showMenus = false;
                scheduleNextIdleAnimation(currentTime);
            }
            else
            { 
                currentAnimation.reset();
                currentPhase = AnimationPhase::PHASE_IDLE; 
                scheduleNextIdleAnimation(currentTime);
            }
        }
    }
    else if (currentPhase == AnimationPhase::PHASE_IDLE && !(getDialogBox() && getDialogBox()->isActive()))
    {
        if (_idleAnimController.isAnimating())
        {
            _idleAnimController.update(currentTime);
            if (!_idleAnimController.isAnimating())
            { 
                scheduleNextIdleAnimation(currentTime);
            }
        }
        else
        { 
            if (_nextIdleAnimTime > 0 && currentTime >= _nextIdleAnimTime && !showMenus)
            {
                _idleAnimController.startRandomIdleAnimation(currentTime, targetEggX, targetEggY);
                if (!_idleAnimController.isAnimating())
                { 
                    scheduleNextIdleAnimation(currentTime);
                }
                else
                {
                    _nextIdleAnimTime = 0; 
                }
            }
        }

        _iconMenuManager.update();
        if (_iconMenuManager.getSelectedRow() == IconMenuManager::ROW_NONE && showMenus)
        {
            showMenus = false;
        }
    }
}
void MainScene::attemptToSleep()
{
    if (!_gameContext || !_gameContext->gameStats || !getDialogBox() || !_gameContext->sceneManager)
    {
        debugPrint(DebugFeature::SCENES, "Error: Critical context member null in attemptToSleep");
        return;
    }
    if (_gameContext->gameStats->isSleeping)
    {
        getDialogBox()->showTemporary(loc(StringKey::DIALOG_ALREADY_SLEEPING));
        return;
    }
    if (_gameContext->gameStats->fatigue >= SLEEP_FATIGUE_THRESHOLD)
    {
        debugPrint(DebugFeature::SCENES, "Command: Attempt sleep OK. Switching to SleepingScene.");
        _gameContext->gameStats->setIsSleeping(true);
        _gameContext->gameStats->save();

        _gameContext->sceneManager->requestSetCurrentScene("SLEEPING");

        currentAnimation.reset();
        _idleAnimController.reset(); 
        _nextIdleAnimTime = 0;
        showMenus = false;
    }
    else
    {
        debugPrint(DebugFeature::SCENES, "Command: Attempt sleep FAILED (Not tired).");
        getDialogBox()->showTemporary(loc(StringKey::DIALOG_NOT_TIRED_ENOUGH));
    }
}
void MainScene::drawSicknessOverlay(Renderer &renderer) 
{
    if (!_gameContext || !_gameContext->gameStats || !_gameContext->characterManager) return;
    
    if (!_gameContext->gameStats->isSick()) return;
    
    Sickness currentSickness = _gameContext->gameStats->sickness;
    GraphicAssetData overlayAsset;
    GraphicType sicknessGraphicType;
    switch (currentSickness)
    {
    case Sickness::COLD: sicknessGraphicType = GraphicType::SICKNESS_COLD; break;
    case Sickness::HOT: sicknessGraphicType = GraphicType::SICKNESS_HOT; break;
    case Sickness::DIARRHEA: sicknessGraphicType = GraphicType::SICKNESS_DIARRHEA; break;
    case Sickness::HEADACHE: sicknessGraphicType = GraphicType::SICKNESS_HEADACHE; break;
    default: return;
    }
    if (_gameContext->characterManager->getGraphicAssetData(sicknessGraphicType, overlayAsset) && overlayAsset.isValid())
    {
        U8G2 *u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay()); 
        if (!u8g2) return;
        GraphicAssetData baseAsset;
        int charW = overlayAsset.width; // Default to overlay size if base fails
        int charH = overlayAsset.height; 
        if (_gameContext->characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, baseAsset) && baseAsset.isValid())
        {
            charW = baseAsset.width; charH = baseAsset.height;
        }
        int drawX = targetEggX + (charW - overlayAsset.width) / 2;
        int drawY = targetEggY + (charH - overlayAsset.height) / 2 - 3;
        // Use the unified AssetDrawer which handles RLE_2BPP decompression natively
        AssetDrawer::draw(renderer, drawX, drawY, overlayAsset, 0);
    }
}
void MainScene::drawCharacter(Renderer& renderer) {
    if (currentAnimation.isAnimating() && (currentPhase == AnimationPhase::PHASE_FALLING || currentPhase == AnimationPhase::DOWNING))
    {
        currentAnimation.draw();
    }
    else if (currentPhase == AnimationPhase::PHASE_IDLE)
    {
        bool idleAnimating = _idleAnimController.isAnimating();
        bool isPathAnim = idleAnimating &&
                          _idleAnimController.getActiveAnimType() == IdleAnimationController::CurrentIdleAnimType::PATH;
        if (!idleAnimating || isPathAnim)
        {
            GraphicAssetData baseAsset;
            if (_gameContext->characterManager->getGraphicAssetData(GraphicType::STATIC_IDLE, baseAsset) && baseAsset.isValid()) {
                AssetDrawer::draw(renderer, targetEggX, targetEggY, baseAsset);
            }
            drawSicknessOverlay(renderer);
        }
        if (idleAnimating)
        {
            _idleAnimController.draw();
            if (!isPathAnim)
            {
                drawSicknessOverlay(renderer);
            }
        }
    }
}

void MainScene::onSceneDraw(Renderer& renderer) 
{
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay()); 
    if (!u8g2) return;

    // Screen is already cleared by u8g2->clearBuffer() in the main render loop
    u8g2->setDrawColor(1);
    _proceduralBackground.drawSkyAndCelestialBodies(renderer);

    if (_gameContext->effectsManager) {
        _gameContext->effectsManager->drawShootingStar();
    }

    _proceduralBackground.drawBackgroundLayers(renderer);

    if (_weatherManager) {
        _weatherManager->drawBackground(currentPhase == AnimationPhase::PHASE_IDLE);
    }

    drawCharacter(renderer);
    
    {
        DrawColorGuard colorGuard(u8g2, 2);
        if (_weatherManager) {
            _weatherManager->drawForeground(currentPhase == AnimationPhase::PHASE_IDLE);
        }
    }

    int currentTopMenuDrawY = static_cast<int>(roundf(_topMenuYCurrent));
    if (currentTopMenuDrawY < renderer.getYOffset() + MENU_BAR_HEIGHT)
    {
        u8g2->setDrawColor(0); u8g2->drawBox(renderer.getXOffset(), currentTopMenuDrawY, renderer.getWidth(), MENU_BAR_HEIGHT);
        u8g2->setDrawColor(1); _iconMenuManager.drawRow(IconMenuManager::ROW_TOP, currentTopMenuDrawY);
    }
    int currentBottomMenuDrawY = static_cast<int>(roundf(_bottomMenuYCurrent));
    if (currentBottomMenuDrawY + MENU_BAR_HEIGHT > renderer.getYOffset())
    {
        u8g2->setDrawColor(0); u8g2->drawBox(renderer.getXOffset(), currentBottomMenuDrawY, renderer.getWidth(), MENU_BAR_HEIGHT);
        u8g2->setDrawColor(1); _iconMenuManager.drawRow(IconMenuManager::ROW_BOTTOM, currentBottomMenuDrawY);
    }

    if (getDialogBox() && getDialogBox()->isActive())
    {
        getDialogBox()->draw();
    }
}
void MainScene::handleMenuAction(IconAction action)
{
    if (!_gameContext || !_gameContext->sceneManager) {
        debugPrint(DebugFeature::SCENES, "MainScene Error: Context or SceneManager null in handleMenuAction.");
        return;
    }
    bool requestedChange = false;
    switch (action)
    {
    case IconAction::GOTO_STATS: 
        _gameContext->sceneManager->requestPushScene("STATS", nullptr, &_gameContext->pageFlipTransition);
        requestedChange = true; 
        break;
    case IconAction::GOTO_PARAMS: _gameContext->sceneManager->requestPushScene("PARAMS"); requestedChange = true; break;
    case IconAction::GOTO_ACTION_MENU: _gameContext->sceneManager->requestPushScene("ACTIONS"); requestedChange = true; break;
    case IconAction::ACTION_SLEEP: attemptToSleep(); break;
    case IconAction::ACTION_ICON1: debugPrint(DebugFeature::SCENES, "MainScene: Handling ACTION_ICON1."); showMenus = false; break;
    case IconAction::ACTION_ICON2: debugPrint(DebugFeature::SCENES, "MainScene: Handling ACTION_ICON2."); showMenus = false; break;
    case IconAction::NONE: default: break;
    }
    
    if (requestedChange) {
        _iconMenuManager.resetSelection();
        showMenus = false;
    }
}
void MainScene::onLeftClick()
{
    if (getDialogBox() && getDialogBox()->isTemporary()) { getDialogBox()->close(); return; }
    if (getDialogBox() && getDialogBox()->isActive()) return;
    if (!showMenus) { showMenus = true; _iconMenuManager.resetSelection(); }
    else if (currentPhase == AnimationPhase::PHASE_IDLE && !_idleAnimController.isAnimating())
    {
        handleMenuAction(_iconMenuManager.handleInput(MenuInputKey::LEFT));
    }
}
void MainScene::onRightClick()
{
    if (getDialogBox() && getDialogBox()->isTemporary()) { getDialogBox()->close(); return; }
    if (getDialogBox() && getDialogBox()->isActive()) return;
    if (!showMenus) { showMenus = true; _iconMenuManager.resetSelection(); }
    else if (currentPhase == AnimationPhase::PHASE_IDLE && !_idleAnimController.isAnimating())
    {
        handleMenuAction(_iconMenuManager.handleInput(MenuInputKey::RIGHT));
    }
}
void MainScene::onSelectClick()
{
    if (getDialogBox() && getDialogBox()->isTemporary()) { getDialogBox()->close(); return; }
    if (getDialogBox() && getDialogBox()->isActive()) { if (getDialogBox()->isAtBottom()) getDialogBox()->close(); else getDialogBox()->scrollDown(); return; }
    if (!showMenus) { showMenus = true; _iconMenuManager.resetSelection(); return; }
    if (currentPhase == AnimationPhase::PHASE_IDLE && !_idleAnimController.isAnimating() && showMenus)
    {
        handleMenuAction(_iconMenuManager.handleInput(MenuInputKey::SELECT));
    }
}