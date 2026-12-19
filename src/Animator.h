#ifndef ANIMATOR_H
#define ANIMATOR_H

#include <Arduino.h>
#include <cstdint>
#include <functional>
#include <memory>
#include "Renderer.h"
#include <cmath>
#include "Helper/PathGenerator.h" 
#include "Helper/GraphicAssetTypes.h" 


// Pivot Point Definitions
inline constexpr float PIVOT_CENTER = -9999.0f;
inline constexpr float PIVOT_TOP_LEFT = 0.0f;


class Animator {
public:
    enum class AnimationType {
        MOVEMENT,
        FRAME_SPRITESHEET,
        ROTATION_MOVEMENT,
        PATH_MOVEMENT, 
        SCALE,
        KEYFRAME_SEQUENCE
    };

    enum class EasingType : uint8_t {
        LINEAR,
        EASE_IN_QUAD,
        EASE_OUT_QUAD,
        EASE_IN_OUT_QUAD
    };

    struct Keyframe {
        float x = 0.0f;
        float y = 0.0f;
        float scale = 1.0f;
        float angle = 0.0f;          // In degrees
        unsigned long durationMs = 0; // Time from previous keyframe to this one
        EasingType easing = EasingType::LINEAR;
        std::function<void()> onReachCallback = nullptr; 
    };

    // Constructors now take GraphicAssetData pointer for memory efficiency
    Animator();
    Animator(Renderer& renderer);

    void init(Renderer& renderer);

    void reset();

    Animator(Renderer& renderer, const GraphicAssetData* asset,
             int startX, int startY, int endX, int endY, unsigned long durationMillis);
    
    Animator(Renderer& renderer, const GraphicAssetData* asset,
             int x, int y, int loops = 1);
    
    Animator(Renderer& renderer, const GraphicAssetData* asset,
             int startX, int startY, int endX, int endY, unsigned long durationMillis,
             float startAngle, float endAngle,
             float pivotX = PIVOT_CENTER, float pivotY = PIVOT_CENTER,
             bool reverse = false, unsigned long reverseDelay = 0);
    
    Animator(Renderer& renderer, const GraphicAssetData* asset,
             int x, int y, float startScale, float endScale,
             unsigned long durationMillis, int loops = 1,
             bool reverse = false, unsigned long reverseDelay = 0);

    Animator(Renderer& renderer, const GraphicAssetData* asset,
             unsigned long totalPathDurationMillis, 
             bool smoothPath = false,
             int loops = 1); 

    // Start methods for re-use
    void start(const GraphicAssetData* asset,
             int startX, int startY, int endX, int endY, unsigned long durationMillis);
    
    void start(const GraphicAssetData* asset,
             int x, int y, int loops = 1);
    
    void start(const GraphicAssetData* asset,
             int startX, int startY, int endX, int endY, unsigned long durationMillis,
             float startAngle, float endAngle,
             float pivotX = PIVOT_CENTER, float pivotY = PIVOT_CENTER,
             bool reverse = false, unsigned long reverseDelay = 0);
    
    void start(const GraphicAssetData* asset,
             int x, int y, float startScale, float endScale,
             unsigned long durationMillis, int loops = 1,
             bool reverse = false, unsigned long reverseDelay = 0);

    void start(const GraphicAssetData* asset,
             unsigned long totalPathDurationMillis, 
             bool smoothPath = false,
             int loops = 1); 

    // Builder API for keyframe sequences
    Animator& startKeyframeSequence(const GraphicAssetData* asset);
    Animator& addKeyframe(const Keyframe& kf);
    void play();

    ~Animator() = default;

    void setGeneratedPath(const FixedPath& pathPoints);

    bool update(unsigned long currentTime = 0);
    void draw();
    [[nodiscard]] bool isFinished() const;
    [[nodiscard]] bool isAnimating() const { return _isAnimating; }
    [[nodiscard]] AnimationType getType() const { return _type; }

private:
    Renderer* _renderer;
    AnimationType _type;

    const GraphicAssetData* _asset = nullptr;

    int _currentFrame = 0;
    int _loops = 0;
    int _currentLoop = 0;

    int _fixedX, _fixedY;

    int _startX, _startY;
    int _endX, _endY;
    float _currentX, _currentY;
    unsigned long _durationMillis; 

    float _startAngle = 0.0f;
    float _endAngle = 0.0f;
    float _currentAngle = 0.0f;
    float _pivotX = 0.0f;
    float _pivotY = 0.0f;

    float _startScale = 1.0f;
    float _endScale = 1.0f;
    float _currentScale = 1.0f;

    FixedPath _pathPoints{}; 
    int _currentPathSegment = 0;
    unsigned long _segmentDurationMillis = 0;
    bool _smoothPath = false;

    bool _reverseAnimation = false;
    unsigned long _reverseDelayMillis = 0;
    enum class AnimState { FORWARD, PAUSED_BEFORE_REVERSE, REVERSING, FINISHED };
    AnimState _state = AnimState::FORWARD;
    unsigned long _pauseStartTimeMillis = 0;

    unsigned long _startTimeMillis;
    unsigned long _lastFrameUpdateTimeMillis;

    bool _isAnimating = false;

    // Keyframe State Variables (lazily allocated only when startKeyframeSequence() is called)
    static constexpr size_t MAX_KEYFRAMES = 10;
    std::unique_ptr<Keyframe[]> _keyframes;
    size_t _keyframeCount = 0;
    size_t _currentKeyframeIndex = 0;
    unsigned long _segmentStartTimeMs = 0;

    void drawTransformedBitmap();
    float catmullRom(float t, float p0, float p1, float p2, float p3);
    void calculateSegmentDuration();
    void startReversePhase(unsigned long currentTime);
    bool tryStartReverse(unsigned long currentTime);
    bool advanceSpritesheetFrame(unsigned long currentTime, bool countLoops);
};

#endif // ANIMATOR_H