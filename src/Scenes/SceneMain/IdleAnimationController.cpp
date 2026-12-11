#include "IdleAnimationController.h"
#include <U8g2lib.h>
#include <Arduino.h> // For millis()
#include <cmath>     // For PI, cos, sin etc. if needed directly (Animator uses it)
#include "../../Helper/AssetDrawer.h" // Include the asset drawer

IdleAnimationController::IdleAnimationController()
    : _renderer(nullptr), _characterManager(nullptr), _pathGenerator(nullptr), _rng(nullptr),
      _snoozeState(SnoozeStateInternal::NONE), _snoozeFrameEndTime(0),
      _snoozeBitmap1(nullptr), _snoozeBitmap2(nullptr),
      _activeAnimType(CurrentIdleAnimType::NONE)
{
}

IdleAnimationController::IdleAnimationController(Renderer &renderer, CharacterManager *charMgr, PathGenerator *pathGen, FastRNG* rng)
    : IdleAnimationController()
{
    init(renderer, charMgr, pathGen, rng);
}

void IdleAnimationController::init(Renderer &renderer, CharacterManager *charMgr, PathGenerator *pathGen, FastRNG* rng) {
    _renderer = &renderer;
    _characterManager = charMgr;
    _pathGenerator = pathGen;
    _rng = rng;
    _currentAnimator.init(renderer);
}

IdleAnimationController::~IdleAnimationController()
{
    debugPrint(DebugFeature::SCENES, "IdleAnimationController destroyed.");
}
void IdleAnimationController::reset()
{
    _currentAnimator.reset();
    _snoozeState = SnoozeStateInternal::NONE;
    _snoozeBitmap1 = nullptr;
    _snoozeBitmap2 = nullptr;
    _activeAnimType = CurrentIdleAnimType::NONE;
    debugPrint(DebugFeature::SCENES, "IdleAnimationController reset.");
}
bool IdleAnimationController::isAnimating() const
{
    return _currentAnimator.isAnimating() || _snoozeState != SnoozeStateInternal::NONE;
}
void IdleAnimationController::startRandomIdleAnimation(unsigned long currentTime, int targetX, int targetY)
{
    if (isAnimating())
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimController: Called startRandomIdleAnimation while already animating. Ignoring.");
        return;
    }
    reset(); // Ensure clean state

    int choice = _rng ? _rng->next(0, 3) : random(0, 3); // 0 for Snooze, 1 for Lean, 2 for Path
    debugPrintf(DebugFeature::SCENES, "IdleAnimController: Random choice for idle anim: %d\r\n", choice);

    bool success = false;
    switch (choice)
    {
    case 0:
        success = triggerSnoozeAnimation(currentTime, targetX, targetY);
        break;
    case 1:
        success = triggerLeanAnimation(currentTime, targetX, targetY);
        break;
    case 2:
        success = triggerPathAnimation(currentTime);
        break;
    }
    if (!success)
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimController: Failed to start chosen random animation. Trying another...");
        int fallbackChoice = (choice + 1) % 3;
        switch (fallbackChoice)
        {
        case 0:
            success = triggerSnoozeAnimation(currentTime, targetX, targetY);
            break;
        case 1:
            success = triggerLeanAnimation(currentTime, targetX, targetY);
            break;
        case 2:
            success = triggerPathAnimation(currentTime);
            break;
        }
        if (!success)
        {
            debugPrint(DebugFeature::SCENES, "IdleAnimController: Fallback animation also failed to start.");
        }
    }
}
bool IdleAnimationController::triggerSnoozeAnimation(unsigned long currentTime, int targetX, int targetY)
{
    if (isAnimating())
        return false;
    if (!_characterManager)
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl Error: CharacterManager is null (Snooze).");
        return false;
    }

    _snoozeState = SnoozeStateInternal::SNOOZE_1;
    _snoozeFrameEndTime = currentTime + SNOOZE_FRAME_DURATION_MS;

    GraphicAssetData asset1, asset2;
    bool snooze1Ok = _characterManager->getGraphicAssetData(GraphicType::SNOOZE_1, asset1);
    bool snooze2Ok = _characterManager->getGraphicAssetData(GraphicType::SNOOZE_2, asset2);

    if (!snooze1Ok || !snooze2Ok || !asset1.isValid() || !asset2.isValid())
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl Error: Snooze assets not available.");
        _snoozeState = SnoozeStateInternal::NONE;
        return false;
    }
    if (_rng ? (_rng->next(0, 2) == 0) : (random(0, 2) == 0))
    {
        _snoozeBitmap1 = asset1.bitmap;
        _snoozeBitmap2 = asset2.bitmap;
    }
    else
    {
        _snoozeBitmap1 = asset2.bitmap;
        _snoozeBitmap2 = asset1.bitmap;
    }
    _activeAnimType = CurrentIdleAnimType::SNOOZE;
    debugPrintf(DebugFeature::SCENES, "IdleAnimCtrl: Starting SNOOZE sequence until %lu (frame 1)\r\n", _snoozeFrameEndTime);
    return true;
}
bool IdleAnimationController::triggerLeanAnimation(unsigned long currentTime, int targetX, int targetY)
{
    if (isAnimating())
        return false;
    if (!_characterManager)
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl Error: CharacterManager is null (Lean).");
        return false;
    }

    int leanDirection = (_rng ? (_rng->next(0, 2) == 0) : (random(0, 2) == 0)) ? -1 : 1;
    int leanOffsetX = leanDirection * (_rng ? _rng->next(2, MAX_LEAN_OFFSET_X + 1) : random(2, MAX_LEAN_OFFSET_X + 1));
    float leanAngle;
    if (_rng) {
        leanAngle = static_cast<float>(leanDirection * (_rng->next(50, static_cast<int>(MAX_LEAN_ANGLE * 10) + 1)) / 10.0f);
    } else {
        leanAngle = static_cast<float>(leanDirection * (random(50, static_cast<int>(MAX_LEAN_ANGLE * 10) + 1)) / 10.0f);
    }

    const GraphicAssetData* asset = (_rng ? (_rng->next(0, 2) == 0) : (random(0, 2) == 0))
                         ? _characterManager->getGraphicAssetDataPtr(GraphicType::SNOOZE_1)
                         : _characterManager->getGraphicAssetDataPtr(GraphicType::SNOOZE_2);

    if (!asset)
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl Error: Cannot start LEAN anim - missing assets.");
        return false;
    }
    debugPrintf(DebugFeature::SCENES, "IdleAnimCtrl: Starting LEAN animation (Offset: %d, Angle: %.1f)\r\n", leanOffsetX, leanAngle);
    _currentAnimator.start(asset,
                        targetX, targetY, targetX + leanOffsetX, targetY, LEAN_DURATION_MS,
                        0.0f, leanAngle, PIVOT_CENTER, static_cast<float>(asset->height),
                        true, LEAN_REVERSE_DELAY_MS);
    _activeAnimType = CurrentIdleAnimType::LEAN;
    return true;
}
bool IdleAnimationController::triggerPathAnimation(unsigned long currentTime)
{
    if (isAnimating())
        return false;
    if (!_characterManager || !_pathGenerator || !_renderer)
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl Error: CharacterManager, PathGenerator or Renderer is null (Path).");
        return false;
    }

    std::vector<PathPoint> generatedPath;
    unsigned long estimatedDuration;
    PathGenConfig config{
        .minPoints = 3,
        .maxPoints = 5,
        .minStepDistance = 10,
        .maxStepDistance = 20,
        .baseDurationMs = 3000,
        .minDurationMs = 2000,
        .maxDurationMs = 5000
    };

    if (!_pathGenerator->generateFlyingPath(generatedPath, estimatedDuration, _renderer->getWidth(), _renderer->getHeight(), config))
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl: Failed to generate a valid dynamic path.");
        return false;
    }
    debugPrintf(DebugFeature::SCENES, "IdleAnimCtrl: Triggering dynamic PATH animation (%d points, est duration %lu ms).\r\n", (int)generatedPath.size(), estimatedDuration);

    int spriteChoice = _rng ? _rng->next(0, 3) : random(0, 3);
    const GraphicAssetData* spriteAsset = nullptr;
    GraphicType spriteTypeToLoad;
    switch (spriteChoice)
    {
    case 0:
        spriteTypeToLoad = GraphicType::FLYING_BEE;
        debugPrint(DebugFeature::SCENES, "  Using Bee sprite.");
        break;
    case 1:
        spriteTypeToLoad = GraphicType::FLYING_BUTTERFLY;
        debugPrint(DebugFeature::SCENES, "  Using Butterfly sprite.");
        break;
    case 2:
        spriteTypeToLoad = GraphicType::FLYING_VEHICLE;
        debugPrint(DebugFeature::SCENES, "  Using Space Vehicle sprite.");
        break;
    default:
        return false;
    }
    spriteAsset = _characterManager->getGraphicAssetDataPtr(spriteTypeToLoad);

    if (!spriteAsset || !spriteAsset->isSpritesheet())
    {
        debugPrint(DebugFeature::SCENES, "IdleAnimCtrl Error: Failed to get valid sprite asset data for path.");
        return false;
    }
    _currentAnimator.start(spriteAsset,
                        estimatedDuration, true, 1);
    _currentAnimator.setGeneratedPath(std::move(generatedPath));
    _activeAnimType = CurrentIdleAnimType::PATH;
    return true;
}
bool IdleAnimationController::update(unsigned long currentTime)
{
    if (_currentAnimator.isAnimating())
    {
        if (!_currentAnimator.update())
        { 
            _activeAnimType = CurrentIdleAnimType::NONE;
            return false;
        }
        return true; 
    }
    else if (_snoozeState != SnoozeStateInternal::NONE)
    {
        if (currentTime >= _snoozeFrameEndTime)
        {
            if (_snoozeState == SnoozeStateInternal::SNOOZE_1)
            {
                _snoozeState = SnoozeStateInternal::SNOOZE_2;
                _snoozeFrameEndTime = currentTime + SNOOZE_FRAME_DURATION_MS;
            }
            else
            { 
                _snoozeState = SnoozeStateInternal::NONE;
                _snoozeBitmap1 = nullptr;
                _snoozeBitmap2 = nullptr;
                _activeAnimType = CurrentIdleAnimType::NONE;
                return false; 
            }
        }
        return true;
    }
    _activeAnimType = CurrentIdleAnimType::NONE;
    return false;
}

void IdleAnimationController::draw()
{
    if (!_renderer) return;
    if (_currentAnimator.isAnimating())
    {
        _currentAnimator.draw();
    }
    else if (_snoozeState != SnoozeStateInternal::NONE)
    {
        GraphicAssetData asset;
        bool assetOk = false;

        if (_snoozeState == SnoozeStateInternal::SNOOZE_1) {
            assetOk = _characterManager && _characterManager->getGraphicAssetData(GraphicType::SNOOZE_1, asset);
        } else if (_snoozeState == SnoozeStateInternal::SNOOZE_2) {
            assetOk = _characterManager && _characterManager->getGraphicAssetData(GraphicType::SNOOZE_2, asset);
        }

        if (assetOk && asset.isValid()) {
            int charX = (_renderer->getWidth() - asset.width) / 2;
            int charY = (_renderer->getHeight() - asset.height) / 2;
            U8G2* u8g2 = static_cast<U8G2*>(_renderer->getNativeDisplay());
            if (u8g2) {
                AssetDrawer::draw(*_renderer, charX, charY, asset);
            }
        }
    }
}
