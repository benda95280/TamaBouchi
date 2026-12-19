#include "Animator.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "esp_timer.h"
#include "DebugUtils.h"
#include "Helper/AssetDrawer.h"
#include "Helper/FastDraw.h"
#include "Helper/TrigUtils.h"
#include "Helper/FixedPoint.h"
#include "GlobalMappings.h"

// --- Constructors ---

Animator::Animator()
    : _renderer(nullptr), _type(AnimationType::MOVEMENT), _asset(nullptr),
      _currentFrame(0), _loops(0), _currentLoop(0),
      _fixedX(0), _fixedY(0), _startX(0), _startY(0), _endX(0), _endY(0),
      _currentX(0), _currentY(0), _durationMillis(0),
      _startAngle(0), _endAngle(0), _currentAngle(0), _pivotX(0), _pivotY(0),
      _startScale(1.0f), _endScale(1.0f), _currentScale(1.0f),
      _currentPathSegment(0), _segmentDurationMillis(0), _smoothPath(false), 
      _reverseAnimation(false), _reverseDelayMillis(0), _state(AnimState::FINISHED), _pauseStartTimeMillis(0),
      _startTimeMillis(0), _lastFrameUpdateTimeMillis(0), _isAnimating(false),
      _keyframeCount(0), _currentKeyframeIndex(0), _segmentStartTimeMs(0)
{
}

Animator::Animator(Renderer& renderer)
    : Animator()
{
    _renderer = &renderer;
}

void Animator::init(Renderer& renderer) {
    _renderer = &renderer;
}

void Animator::reset() {
    _isAnimating = false;
    _state = AnimState::FINISHED;
}

Animator::Animator(Renderer& renderer, const GraphicAssetData* asset,
                   int startX, int startY, int endX, int endY, unsigned long durationMillis)
    : Animator(renderer)
{
    start(asset, startX, startY, endX, endY, durationMillis);
}

Animator::Animator(Renderer& renderer, const GraphicAssetData* asset,
                   int x, int y, int loops)
    : Animator(renderer)
{
    start(asset, x, y, loops);
}

Animator::Animator(Renderer& renderer, const GraphicAssetData* asset,
                   int startX, int startY, int endX, int endY, unsigned long durationMillis,
                   float startAngle, float endAngle, float pivotX, float pivotY, bool reverse, unsigned long reverseDelay)
    : Animator(renderer)
{
    start(asset, startX, startY, endX, endY, durationMillis, startAngle, endAngle, pivotX, pivotY, reverse, reverseDelay);
}

Animator::Animator(Renderer& renderer, const GraphicAssetData* asset,
                   int x, int y, float startScale, float endScale,
                   unsigned long durationMillis, int loops, bool reverse, unsigned long reverseDelay)
    : Animator(renderer)
{
    start(asset, x, y, startScale, endScale, durationMillis, loops, reverse, reverseDelay);
}

Animator::Animator(Renderer& renderer, const GraphicAssetData* asset,
                   unsigned long totalPathDurationMillis,
                   bool smoothPath,
                   int loops)
    : Animator(renderer)
{
    start(asset, totalPathDurationMillis, smoothPath, loops);
}

// --- Start Methods for Re-use ---

void Animator::start(const GraphicAssetData* asset, int startX, int startY, int endX, int endY, unsigned long durationMillis) {
    _type = AnimationType::MOVEMENT;
    _asset = asset;
    _currentFrame = 0;
    _loops = 0;
    _currentLoop = 0;
    _startX = startX;
    _startY = startY;
    _endX = endX;
    _endY = endY;
    _currentX = static_cast<float>(startX);
    _currentY = static_cast<float>(startY);
    _durationMillis = durationMillis;
    _state = AnimState::FORWARD;
    _startTimeMillis = millis();
    _lastFrameUpdateTimeMillis = 0;
    _isAnimating = true;

    if (_durationMillis == 0) {
        _currentX = static_cast<float>(_endX);
        _currentY = static_cast<float>(_endY);
        _isAnimating = false;
        _state = AnimState::FINISHED;
    }
}

void Animator::start(const GraphicAssetData* asset, int x, int y, int loops) {
    _type = AnimationType::FRAME_SPRITESHEET;
    _asset = asset;
    _currentFrame = 0;
    _loops = loops;
    _currentLoop = 0;
    _fixedX = x;
    _fixedY = y;
    _state = AnimState::FORWARD;
    _startTimeMillis = millis();
    _lastFrameUpdateTimeMillis = _startTimeMillis;
    _isAnimating = true;

    if (!_asset || _asset->frameDurationMs == 0 || _asset->frameCount <= 0) {
        _isAnimating = false;
        _state = AnimState::FINISHED;
    }
}

void Animator::start(const GraphicAssetData* asset, int startX, int startY, int endX, int endY, unsigned long durationMillis,
                   float startAngle, float endAngle, float pivotX, float pivotY, bool reverse, unsigned long reverseDelay) {
    _type = AnimationType::ROTATION_MOVEMENT;
    _asset = asset;
    _currentFrame = 0;
    _loops = 0;
    _currentLoop = 0;
    _startX = startX;
    _startY = startY;
    _endX = endX;
    _endY = endY;
    _currentX = static_cast<float>(startX);
    _currentY = static_cast<float>(startY);
    _durationMillis = durationMillis;
    _startAngle = startAngle;
    _endAngle = endAngle;
    _currentAngle = startAngle;
    _pivotX = pivotX;
    _pivotY = pivotY;
    _reverseAnimation = reverse;
    _reverseDelayMillis = reverseDelay;
    _state = AnimState::FORWARD;
    _startTimeMillis = millis();
    _lastFrameUpdateTimeMillis = 0;
    _isAnimating = true;

    if (_asset) {
        if (_pivotX == PIVOT_CENTER) _pivotX = static_cast<float>(_asset->width) / 2.0f;
        if (_pivotY == PIVOT_CENTER) _pivotY = static_cast<float>(_asset->height) / 2.0f;
    }
    if (_durationMillis == 0) {
        _currentX = static_cast<float>(_endX); _currentY = static_cast<float>(_endY); _currentAngle = _endAngle;
        tryStartReverse(_startTimeMillis);
    }
}

void Animator::start(const GraphicAssetData* asset, int x, int y, float startScale, float endScale,
                   unsigned long durationMillis, int loops, bool reverse, unsigned long reverseDelay) {
    _type = AnimationType::SCALE;
    _asset = asset;
    _currentFrame = 0;
    _loops = loops;
    _currentLoop = 0;
    _fixedX = x;
    _fixedY = y;
    _currentX = static_cast<float>(x);
    _currentY = static_cast<float>(y);
    _durationMillis = durationMillis;
    _startScale = startScale;
    _endScale = endScale;
    _currentScale = startScale;
    _reverseAnimation = reverse;
    _reverseDelayMillis = reverseDelay;
    _state = AnimState::FORWARD;
    _startTimeMillis = millis();
    _lastFrameUpdateTimeMillis = 0;
    _isAnimating = true;

    if (_durationMillis == 0) {
        _currentScale = _endScale;
        tryStartReverse(_startTimeMillis);
    }
}

void Animator::start(const GraphicAssetData* asset, unsigned long totalPathDurationMillis, bool smoothPath, int loops) {
    _type = AnimationType::PATH_MOVEMENT;
    _asset = asset;
    _currentFrame = 0;
    _loops = loops;
    _currentLoop = 0;
    _durationMillis = totalPathDurationMillis;
    _smoothPath = smoothPath;
    _state = AnimState::FORWARD;
    _startTimeMillis = millis();
    _lastFrameUpdateTimeMillis = _startTimeMillis;
    _isAnimating = false; // Waiting for path data
    _pathPoints.clear();
}

// --- Builder API for Keyframe Sequences ---

Animator& Animator::startKeyframeSequence(const GraphicAssetData* asset) {
    _type = AnimationType::KEYFRAME_SEQUENCE;
    _asset = asset;
    if (!_keyframes) {
        _keyframes = std::make_unique<Keyframe[]>(MAX_KEYFRAMES);
    }
    _keyframeCount = 0;
    _currentFrame = 0;
    _isAnimating = false;
    _state = AnimState::FINISHED;
    return *this;
}

Animator& Animator::addKeyframe(const Keyframe& kf) {
    if (_keyframes && _keyframeCount < MAX_KEYFRAMES) {
        _keyframes[_keyframeCount++] = kf;
    } else {
        debugPrint(DebugFeature::ANIMATOR, "WARNING: Max keyframes reached or sequence not started.");
    }
    return *this;
}

void Animator::play() {
    if (_keyframeCount == 0 || !_keyframes || !_asset) return;
    
    // Snap to initial state (Index 0)
    _currentX = _keyframes[0].x;
    _currentY = _keyframes[0].y;
    _currentScale = _keyframes[0].scale;
    _currentAngle = _keyframes[0].angle;
    
    if (_keyframeCount > 1) {
        _currentKeyframeIndex = 1;
        _segmentStartTimeMs = millis();
        _isAnimating = true;
        _state = AnimState::FORWARD;
    } else {
        // Only 1 frame provided, instantly finish
        _isAnimating = false;
        _state = AnimState::FINISHED;
        if (_keyframes[0].onReachCallback) _keyframes[0].onReachCallback();
    }
}

// --- Easing Helper ---

static float applyEasing(float t, Animator::EasingType type) {
    switch (type) {
        case Animator::EasingType::EASE_IN_QUAD:     return t * t;
        case Animator::EasingType::EASE_OUT_QUAD:    return t * (2.0f - t);
        case Animator::EasingType::EASE_IN_OUT_QUAD: return (t < 0.5f) ? 2.0f * t * t : -1.0f + (4.0f - 2.0f * t) * t;
        case Animator::EasingType::LINEAR:
        default:                                     return t;
    }
}

void Animator::setGeneratedPath(const FixedPath& pathPoints) {
    if (pathPoints.size() < 2) {
        _isAnimating = false;
        _state = AnimState::FINISHED;
        return;
    }
    _pathPoints = pathPoints; 
    _currentX = static_cast<float>(_pathPoints[0].x);
    _currentY = static_cast<float>(_pathPoints[0].y);
    calculateSegmentDuration(); 
    _startTimeMillis = millis();
    _lastFrameUpdateTimeMillis = _startTimeMillis;
    _currentLoop = 0;
    _currentPathSegment = 0;
    _state = AnimState::FORWARD;
    _isAnimating = true;
}

void Animator::calculateSegmentDuration() {
    if (_durationMillis == 0 || _pathPoints.empty()) {
        _segmentDurationMillis = 0;
        return;
    }
    size_t numSegments = _pathPoints.size() - 1;
    if (numSegments > 0) {
        _segmentDurationMillis = _durationMillis / numSegments;
    } else {
        _segmentDurationMillis = _durationMillis;
    }
}

float Animator::catmullRom(float t, float p0, float p1, float p2, float p3) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ( (2.0f * p1) +
                    (-p0 + p2) * t +
                    (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                    (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3 );
}

void Animator::startReversePhase(unsigned long currentTime) {
    _state = AnimState::REVERSING;
    _startTimeMillis = currentTime;
    if (_type == AnimationType::ROTATION_MOVEMENT) {
        std::swap(_startX, _endX);
        std::swap(_startY, _endY);
        std::swap(_startAngle, _endAngle);
        _currentX = static_cast<float>(_startX);
        _currentY = static_cast<float>(_startY);
        _currentAngle = _startAngle;
    } else if (_type == AnimationType::SCALE) {
        std::swap(_startScale, _endScale);
        _currentScale = _startScale;
    }
}

bool Animator::tryStartReverse(unsigned long currentTime) {
    if (!_reverseAnimation) {
        _isAnimating = false;
        _state = AnimState::FINISHED;
        return false;
    }
    if (_reverseDelayMillis > 0) {
        _state = AnimState::PAUSED_BEFORE_REVERSE;
        _pauseStartTimeMillis = currentTime;
    } else {
        startReversePhase(currentTime);
    }
    return true;
}

bool Animator::advanceSpritesheetFrame(unsigned long currentTime, bool countLoops) {
    if (!_asset || _asset->frameDurationMs == 0) return true;
    if (_lastFrameUpdateTimeMillis == 0) {
        _lastFrameUpdateTimeMillis = currentTime;
    }
    if (currentTime - _lastFrameUpdateTimeMillis < _asset->frameDurationMs) return true;

    _lastFrameUpdateTimeMillis += _asset->frameDurationMs;
    _currentFrame++;
    if (_currentFrame >= _asset->frameCount) {
        if (countLoops) {
            _currentLoop++;
            if (_loops > 0 && _currentLoop >= _loops) {
                _isAnimating = false;
                _state = AnimState::FINISHED;
                _currentFrame = _asset->frameCount - 1;
                return false;
            }
        }
        _currentFrame = 0;
    }
    return true;
}

bool Animator::update(unsigned long currentTime) {
    if (!_isAnimating || _state == AnimState::FINISHED) { return false; }
    if (currentTime == 0) currentTime = millis();

    // 1. Branch for KEYFRAME_SEQUENCE
    if (_type == AnimationType::KEYFRAME_SEQUENCE) {
        if (!_keyframes || _keyframeCount < 2 || _currentKeyframeIndex >= _keyframeCount) {
            _isAnimating = false;
            _state = AnimState::FINISHED;
            return false;
        }

        unsigned long elapsed = currentTime - _segmentStartTimeMs;
        const Keyframe& prev = _keyframes[_currentKeyframeIndex - 1];
        const Keyframe& target = _keyframes[_currentKeyframeIndex];

        float t = 1.0f;
        if (target.durationMs > 0) {
            t = static_cast<float>(elapsed) / static_cast<float>(target.durationMs);
        }
        t = std::clamp(t, 0.0f, 1.0f);

        float easedT = applyEasing(t, target.easing);

        _currentX = prev.x + (target.x - prev.x) * easedT;
        _currentY = prev.y + (target.y - prev.y) * easedT;
        _currentScale = prev.scale + (target.scale - prev.scale) * easedT;
        _currentAngle = prev.angle + (target.angle - prev.angle) * easedT;

        // Spritesheet frame updating within KEYFRAME_SEQUENCE if asset is animated
        if (_asset && _asset->isSpritesheet()) {
            advanceSpritesheetFrame(currentTime, false);
        }

        if (t >= 1.0f) {
            if (target.onReachCallback) {
                target.onReachCallback();
            }
            _currentKeyframeIndex++;
            if (_currentKeyframeIndex >= _keyframeCount) {
                _isAnimating = false;
                _state = AnimState::FINISHED;
                return false;
            } else {
                _segmentStartTimeMs = currentTime;
            }
        }
        return true;
    }

    if (_state == AnimState::PAUSED_BEFORE_REVERSE) {
        if (currentTime - _pauseStartTimeMillis >= _reverseDelayMillis) {
            startReversePhase(currentTime);
        } else {
            return true;
        }
    }
    unsigned long elapsedTime = currentTime - _startTimeMillis;
    float progress = 0.0f;
    bool phaseComplete = false;
    
    if (_asset && (_type == AnimationType::FRAME_SPRITESHEET || (_type == AnimationType::PATH_MOVEMENT && _asset->isSpritesheet()))) {
        if (!advanceSpritesheetFrame(currentTime, _type == AnimationType::FRAME_SPRITESHEET)) {
            return false;
        }
        if (_type == AnimationType::FRAME_SPRITESHEET) return true;
    }
    if (_type != AnimationType::FRAME_SPRITESHEET) {
        if (_durationMillis == 0 && _type != AnimationType::PATH_MOVEMENT) { 
             progress = 1.0f; phaseComplete = true;
         } else if (_durationMillis > 0) { 
            if (elapsedTime >= _durationMillis) { progress = 1.0f; phaseComplete = true; }
            else { progress = static_cast<float>(elapsedTime) / static_cast<float>(_durationMillis); }
         } else {
             phaseComplete = (_type != AnimationType::PATH_MOVEMENT); 
             progress = 1.0f;
         }
    }
    if (_type == AnimationType::MOVEMENT || _type == AnimationType::ROTATION_MOVEMENT) {
        _currentX = static_cast<float>(_startX) + (static_cast<float>(_endX - _startX) * progress);
        _currentY = static_cast<float>(_startY) + (static_cast<float>(_endY - _startY) * progress);
        if (_type == AnimationType::ROTATION_MOVEMENT) {
            _currentAngle = _startAngle + (_endAngle - _startAngle) * progress;
        }
    } else if (_type == AnimationType::PATH_MOVEMENT) {
        if (_pathPoints.size() < 2) { _isAnimating = false; _state = AnimState::FINISHED; return false; }
        size_t numSegments = _pathPoints.size() - 1;
        unsigned long totalLoopDuration = numSegments * _segmentDurationMillis;
        if (totalLoopDuration == 0 && numSegments > 0) totalLoopDuration = 1;
        bool pathLoopComplete = (totalLoopDuration > 0 && elapsedTime >= totalLoopDuration);
        if (pathLoopComplete) {
             _currentLoop++;
             if (_loops > 0 && _currentLoop >= _loops) {
                 _isAnimating = false; _state = AnimState::FINISHED;
                 _currentX = (float)_pathPoints.back().x; _currentY = (float)_pathPoints.back().y;
                 return false;
             } else { 
                 _startTimeMillis = currentTime; elapsedTime = 0; _currentPathSegment = 0;
                 _currentX = (float)_pathPoints[0].x; _currentY = (float)_pathPoints[0].y;
                 pathLoopComplete = false;
             }
        }
        if (!pathLoopComplete) {
            if (_segmentDurationMillis > 0) {
                 _currentPathSegment = std::min((size_t)(elapsedTime / _segmentDurationMillis), numSegments - 1);
            } else {
                 _currentPathSegment = numSegments - 1;
            }
            unsigned long timeIntoSegment = (_segmentDurationMillis > 0) ? (elapsedTime % _segmentDurationMillis) : _segmentDurationMillis;
            float segmentProgress = (_segmentDurationMillis > 0) ? ((float)timeIntoSegment / (float)_segmentDurationMillis) : 1.0f;
            if (_smoothPath && _pathPoints.size() >= 2) {
                PathPoint p0_data, p1_data, p2_data, p3_data;
                int p1_idx = _currentPathSegment;
                int p2_idx = p1_idx + 1;
                int p0_idx = (p1_idx == 0) ? p1_idx : p1_idx - 1; 
                int p3_idx = (p2_idx >= (int)numSegments) ? p2_idx : p2_idx + 1; 
                p0_idx = std::max(0, std::min((int)_pathPoints.size() - 1, p0_idx));
                p1_idx = std::max(0, std::min((int)_pathPoints.size() - 1, p1_idx));
                p2_idx = std::max(0, std::min((int)_pathPoints.size() - 1, p2_idx));
                p3_idx = std::max(0, std::min((int)_pathPoints.size() - 1, p3_idx));
                p0_data = _pathPoints[p0_idx];
                p1_data = _pathPoints[p1_idx];
                p2_data = _pathPoints[p2_idx];
                p3_data = _pathPoints[p3_idx];
                _currentX = catmullRom(segmentProgress, (float)p0_data.x, (float)p1_data.x, (float)p2_data.x, (float)p3_data.x);
                _currentY = catmullRom(segmentProgress, (float)p0_data.y, (float)p1_data.y, (float)p2_data.y, (float)p3_data.y);
            } else { 
                const PathPoint& p1 = _pathPoints[_currentPathSegment];
                const PathPoint& p2 = _pathPoints[_currentPathSegment + 1];
                _currentX = (float)p1.x + ((float)p2.x - (float)p1.x) * segmentProgress;
                _currentY = (float)p1.y + ((float)p2.y - (float)p1.y) * segmentProgress;
            }
        }
        return true;
    } else if (_type == AnimationType::SCALE) {
        _currentScale = _startScale + (_endScale - _startScale) * progress;
    }
    if (phaseComplete && _type != AnimationType::PATH_MOVEMENT) {
        if (_state == AnimState::FORWARD) {
            return tryStartReverse(currentTime);
        }
        _state = AnimState::FINISHED;
        _isAnimating = false;
        return false;
    }
    return true; 
}

void Animator::draw() {
    if (!_renderer || _state == AnimState::FINISHED || !_isAnimating || !_asset || !_asset->isValid()) return;

    int drawX = (_type == AnimationType::FRAME_SPRITESHEET || _type == AnimationType::SCALE) ? _fixedX : static_cast<int>(roundf(_currentX));
    int drawY = (_type == AnimationType::FRAME_SPRITESHEET || _type == AnimationType::SCALE) ? _fixedY : static_cast<int>(roundf(_currentY));

    if (_type == AnimationType::KEYFRAME_SEQUENCE) {
        if (_currentScale == 1.0f && _currentAngle == 0.0f) {
            AssetDrawer::draw(*_renderer, drawX, drawY, *_asset, _currentFrame);
        } else {
            drawTransformedBitmap();
        }
    } else if (_type == AnimationType::ROTATION_MOVEMENT) {
        drawTransformedBitmap();
    } else if (_type == AnimationType::SCALE) {
        drawTransformedBitmap();
    } else {
        AssetDrawer::draw(*_renderer, drawX, drawY, *_asset, _currentFrame);
    }
}

void Animator::drawTransformedBitmap() {
    if (!_renderer || !_asset || !_asset->isValid() || _currentScale <= 0.01f) return;
    AssetDrawer::drawTransformed(
        *_renderer,
        static_cast<int>(roundf(_currentX)),
        static_cast<int>(roundf(_currentY)),
        *_asset,
        _currentFrame,
        _currentScale,
        _currentAngle,
        _type == AnimationType::ROTATION_MOVEMENT,
        _pivotX,
        _pivotY);
}

bool Animator::isFinished() const {
    return _state == AnimState::FINISHED;
}