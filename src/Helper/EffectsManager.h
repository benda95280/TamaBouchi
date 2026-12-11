#ifndef EFFECTS_MANAGER_H
#define EFFECTS_MANAGER_H

#include <Arduino.h> 
#include <vector> 
#include <algorithm> // <<< NEW INCLUDE for std::swap (or use a manual swap)

// Forward declaration
class Renderer;
// class U8G2; // U8G2 is accessed via Renderer, so not needed here

class EffectsManager {
public:
    EffectsManager(Renderer& renderer);

    // --- Screen Shake ---
    enum class ShakePower : uint8_t {
        VERY_LIGHT = 1,
        LIGHT = 2,
        MEDIUM = 3,
        HEAVY = 4,
        EXTREME = 5
    };
    void triggerScreenShake(ShakePower power = ShakePower::LIGHT, unsigned long durationMs = 200);
    void triggerScreenShake(int magnitude, unsigned long durationMs = 200); // Legacy support
    void applyEffectOffset(int& xOffset, int& yOffset); 
    bool isShaking() const;

    // --- Fade In / Fade Out Screen Effect ---
    void triggerFadeOutToBlack(unsigned long durationMs = 2000);
    void triggerFadeInFromBlack(unsigned long durationMs = 2000);
    bool isFading() const; 
    bool isFadeOutComplete() const;
    bool isFadeInComplete() const;
    void drawFadeOverlay();
    void resetFade(); 
    void resetFadeOut(); // Aliased to resetFade for backward compatibility

    // --- Shooting Star ---
    bool triggerShootingStar();
    void drawShootingStar();

    void update(unsigned long currentTime); 

private:
    Renderer& _renderer; 

    // Shooting Star State
    struct ShootingStar {
        bool active = false;
        float x = 0, y = 0;
        float vx = 0, vy = 0;
        int tailLength = 0;
    };
    ShootingStar _shootingStar;

    // Screen Shake State
    bool _isShaking = false;
    unsigned long _shakeStartTime = 0;
    unsigned long _shakeEndTime = 0;
    float _baseShakeMagnitude = 0.0f;
    float _currentShakeMagnitude = 0.0f;
    static const unsigned long SCREEN_SHAKE_DEFAULT_DURATION_MS = 200;

    // Fade In/Out State
    enum class FadeMode : uint8_t {
        NONE,
        FADING_OUT,
        FADE_OUT_COMPLETE,
        FADING_IN,
        FADE_IN_COMPLETE
    };
    FadeMode _fadeMode = FadeMode::NONE;
    unsigned long _fadeStartTime = 0;
    unsigned long _fadeDurationMs = 2000;
    float _fadeOutTargetCoverage = 0.0f; 

    std::vector<bool> _fadeOverlayMask; 
    int _fadeMaskWidthChunks = 0;
    int _fadeMaskHeightChunks = 0;
    static const int FADE_PIXEL_CHUNK_SIZE = 2; // Try 4 or 8 if still laggy

    std::vector<int> _shuffledChunkIndices;
    int _processedChunkIndex = 0;
};

#endif // EFFECTS_MANAGER_H