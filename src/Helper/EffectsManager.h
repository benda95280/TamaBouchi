#ifndef EFFECTS_MANAGER_H
#define EFFECTS_MANAGER_H

#include <Arduino.h> 
#include <algorithm>
#include <cstdint>
#include "GlobalMappings.h"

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
    void drawFadeOverlay();
    void resetFade();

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

    static constexpr int FADE_PIXEL_CHUNK_SIZE = 2; // Try 4 or 8 if still laggy
    static constexpr int MAX_FADE_CHUNKS = (SCREEN_WIDTH / FADE_PIXEL_CHUNK_SIZE) * (SCREEN_HEIGHT / FADE_PIXEL_CHUNK_SIZE);
    uint8_t _fadeOverlayMask[(MAX_FADE_CHUNKS + 7) / 8]{};
    int _fadeMaskWidthChunks = 0;
    int _fadeMaskHeightChunks = 0;

    // 0-byte full-period LCG permutation state over [0, 2048)
    uint16_t _permState = 0;
    uint16_t _permMultiplier = 137;
    uint16_t _permIncrement = 1;
    uint16_t _permXor = 0;
    int _processedChunkIndex = 0;

    void startFade(FadeMode mode, unsigned long durationMs, bool initialMaskState);
    inline void setChunkMask(int idx, bool val) {
        if (val) _fadeOverlayMask[idx >> 3] |= static_cast<uint8_t>(1u << (idx & 7));
        else _fadeOverlayMask[idx >> 3] &= static_cast<uint8_t>(~(1u << (idx & 7)));
    }
    [[nodiscard]] inline bool getChunkMask(int idx) const {
        return (_fadeOverlayMask[idx >> 3] & static_cast<uint8_t>(1u << (idx & 7))) != 0;
    }
};

#endif // EFFECTS_MANAGER_H