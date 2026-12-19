#include "EffectsManager.h"
#include "Renderer.h"
#include <U8g2lib.h> 
#include <algorithm> // For std::min, std::max, std::clamp
#include <cmath>     // For std::roundf
#include <cstring>
#include "../DebugUtils.h"
#include "FastDraw.h"
#include "FastRNG.h"

constexpr float SHAKE_BASE_MULTIPLIER = 1.5f;

EffectsManager::EffectsManager(Renderer& renderer) : 
    _renderer(renderer),
    _isShaking(false),
    _shakeStartTime(0),
    _shakeEndTime(0),
    _baseShakeMagnitude(0.0f),
    _currentShakeMagnitude(0.0f),
    _fadeMode(FadeMode::NONE),
    _fadeStartTime(0),
    _fadeDurationMs(2000),
    _processedChunkIndex(0)
{
    _fadeMaskWidthChunks = (_renderer.getWidth() + FADE_PIXEL_CHUNK_SIZE - 1) / FADE_PIXEL_CHUNK_SIZE;
    _fadeMaskHeightChunks = (_renderer.getHeight() + FADE_PIXEL_CHUNK_SIZE - 1) / FADE_PIXEL_CHUNK_SIZE;
    
    int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
    if (totalChunks <= 0 || totalChunks > MAX_FADE_CHUNKS) {
        _fadeMaskWidthChunks = 0;
        _fadeMaskHeightChunks = 0;
    }
    memset(_fadeOverlayMask, 0, sizeof(_fadeOverlayMask));
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Fade mask initialized to %d x %d chunks.\r\n", _fadeMaskWidthChunks, _fadeMaskHeightChunks);
}

void EffectsManager::triggerScreenShake(ShakePower power, unsigned long durationMs) {
    _isShaking = true;
    _shakeStartTime = millis();
    _shakeEndTime = _shakeStartTime + durationMs;
    _baseShakeMagnitude = static_cast<float>(power) * SHAKE_BASE_MULTIPLIER;
    _currentShakeMagnitude = _baseShakeMagnitude;
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Screen Shake Triggered (Power: %u, BaseMag: %.2f, Dur: %lu ms)\r\n", 
                static_cast<uint8_t>(power), static_cast<double>(_baseShakeMagnitude), durationMs);
}

void EffectsManager::triggerScreenShake(int magnitude, unsigned long durationMs) {
    ShakePower power;
    if (magnitude <= 1) power = ShakePower::VERY_LIGHT;
    else if (magnitude == 2) power = ShakePower::LIGHT;
    else if (magnitude == 3) power = ShakePower::MEDIUM;
    else if (magnitude == 4) power = ShakePower::HEAVY;
    else power = ShakePower::EXTREME;
    
    triggerScreenShake(power, durationMs);
}

void EffectsManager::applyEffectOffset(int& xOffset, int& yOffset) {
    if (_isShaking) {
        int currentMagInt = static_cast<int>(std::roundf(_currentShakeMagnitude));
        if (currentMagInt > 0) {
            FastRNG& rng = FastRNG::fallback();
            xOffset += rng.next(-currentMagInt, currentMagInt + 1);
            yOffset += rng.next(-currentMagInt, currentMagInt + 1);
        }
    }
}

bool EffectsManager::isShaking() const {
    return _isShaking;
}

void EffectsManager::resetFade() {
    _fadeMode = FadeMode::NONE;
    memset(_fadeOverlayMask, 0, sizeof(_fadeOverlayMask));
    _processedChunkIndex = 0; // Reset shuffle progress
    debugPrint(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Fade reset.");
}

bool EffectsManager::triggerShootingStar() {
    if (_shootingStar.active) return false;
    _shootingStar.active = true;
    FastRNG& rng = FastRNG::fallback();
    _shootingStar.x = static_cast<float>(rng.next(0, _renderer.getWidth()));
    _shootingStar.y = 0;
    _shootingStar.vx = (static_cast<float>(rng.next(15, 30)) / 10.0f) * (rng.next(2) == 0 ? 1.0f : -1.0f);
    _shootingStar.vy = static_cast<float>(rng.next(10, 25)) / 10.0f;
    _shootingStar.tailLength = rng.next(10, 20);
    return true;
}

void EffectsManager::drawShootingStar() {
    if (!_shootingStar.active) return;
    U8G2* u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2) return;
    
    int rOffsetX = _renderer.getXOffset();
    int rOffsetY = _renderer.getYOffset();
    applyEffectOffset(rOffsetX, rOffsetY);
    
    int startX = rOffsetX + (int)_shootingStar.x;
    int startY = rOffsetY + (int)_shootingStar.y;
    int endX = startX - (int)(_shootingStar.vx * _shootingStar.tailLength);
    int endY = startY - (int)(_shootingStar.vy * _shootingStar.tailLength);
    
    u8g2->drawLine(startX, startY, endX, endY);
}

void EffectsManager::startFade(FadeMode mode, unsigned long durationMs, bool initialMaskState) {
    _fadeMode = mode;
    _fadeDurationMs = durationMs > 0 ? durationMs : 1;
    _fadeStartTime = millis();
    memset(_fadeOverlayMask, initialMaskState ? 0xFF : 0x00, sizeof(_fadeOverlayMask));

    // Seed 0-byte full-period LCG permutation over [0, 2048): a % 4 == 1, c odd
    uint32_t rnd = esp_random();
    _permMultiplier = static_cast<uint16_t>(((rnd & 0x7Fu) << 2) + 137u);
    _permIncrement = static_cast<uint16_t>(((rnd >> 7) & 0x7FEu) | 1u);
    _permState = static_cast<uint16_t>((rnd >> 18) & 0x7FFu);
    _permXor = static_cast<uint16_t>((rnd >> 20) & 0x7FFu);
    _processedChunkIndex = 0;
}

void EffectsManager::triggerFadeOutToBlack(unsigned long durationMs) {
    startFade(FadeMode::FADING_OUT, durationMs, false);
    int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: FadeOutToBlack Triggered (Dur: %lu ms, %d total chunks)\r\n", _fadeDurationMs, totalChunks);
}

void EffectsManager::triggerFadeInFromBlack(unsigned long durationMs) {
    startFade(FadeMode::FADING_IN, durationMs, true);
    int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: FadeInFromBlack Triggered (Dur: %lu ms, %d total chunks)\r\n", _fadeDurationMs, totalChunks);
}

bool EffectsManager::isFading() const {
    return _fadeMode == FadeMode::FADING_OUT || _fadeMode == FadeMode::FADING_IN;
}

bool EffectsManager::isFadeOutComplete() const {
    return _fadeMode == FadeMode::FADE_OUT_COMPLETE;
}

void EffectsManager::drawFadeOverlay() {
    if (_fadeMode == FadeMode::NONE || _fadeMode == FadeMode::FADE_IN_COMPLETE || _fadeMaskWidthChunks == 0) { 
        return;
    }

    U8G2* u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2) return;

    if (_fadeMode == FadeMode::FADE_OUT_COMPLETE) {
        memset(u8g2->getBufferPtr(), 0, SCREEN_BUFFER_SIZE);
        return;
    }

    // Initialize the FastDraw buffer pointer before rendering
    FastDraw::init(u8g2);

    int screenW = _renderer.getWidth();
    int screenH = _renderer.getHeight();

    // Iterate through the chunk grid
    for (int y_chunk = 0; y_chunk < _fadeMaskHeightChunks; ++y_chunk) {
        int logY = y_chunk * FADE_PIXEL_CHUNK_SIZE;
        int rowOffset = y_chunk * _fadeMaskWidthChunks;
        for (int x_chunk = 0; x_chunk < _fadeMaskWidthChunks; ) {
            const int bitIdx = rowOffset + x_chunk;
            if ((bitIdx & 7) == 0 && x_chunk + 8 <= _fadeMaskWidthChunks && _fadeOverlayMask[bitIdx >> 3] == 0) {
                x_chunk += 8;
                continue;
            }
            if (getChunkMask(bitIdx)) {
                int logX = x_chunk * FADE_PIXEL_CHUNK_SIZE;
                if constexpr (FADE_PIXEL_CHUNK_SIZE == 2) {
                    if (logX + 1 < screenW && logY + 1 < screenH) {
                        FastDraw::clearAligned2x2(logX, logY);
                        ++x_chunk;
                        continue;
                    }
                }
                for (int dy = 0; dy < FADE_PIXEL_CHUNK_SIZE; dy++) {
                    int py = logY + dy;
                    if (py >= screenH) continue;
                    for (int dx = 0; dx < FADE_PIXEL_CHUNK_SIZE; dx++) {
                        int px = logX + dx;
                        if (px >= screenW) continue;
                        FastDraw::drawPixel(px, py, DrawMode::Clear);
                    }
                }
            }
            ++x_chunk;
        }
    }
}

void EffectsManager::update(unsigned long currentTime) {
    if (_isShaking) {
        unsigned long totalShakeDuration = _shakeEndTime - _shakeStartTime;
        if (currentTime >= _shakeEndTime || totalShakeDuration == 0) {
            _isShaking = false;
            _currentShakeMagnitude = 0.0f;
        } else {
            float progress = static_cast<float>(currentTime - _shakeStartTime) / static_cast<float>(totalShakeDuration);
            _currentShakeMagnitude = _baseShakeMagnitude * (1.0f - progress);
        }
    }

    if (_shootingStar.active) {
        _shootingStar.x += _shootingStar.vx;
        _shootingStar.y += _shootingStar.vy;
        if (_shootingStar.x < 0 || _shootingStar.x > _renderer.getWidth() || _shootingStar.y > _renderer.getHeight()) {
            _shootingStar.active = false;
        }
    }

    if (_fadeMode == FadeMode::FADING_OUT || _fadeMode == FadeMode::FADING_IN) {
        float progress = 0.0f;
        if (_fadeDurationMs > 0) {
            progress = static_cast<float>(currentTime - _fadeStartTime) / static_cast<float>(_fadeDurationMs);
        } else {
            progress = 1.0f;
        }
        progress = std::clamp(progress, 0.0f, 1.0f);

        int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
        if (totalChunks == 0) { 
            _fadeMode = (_fadeMode == FadeMode::FADING_OUT) ? FadeMode::FADE_OUT_COMPLETE : FadeMode::FADE_IN_COMPLETE;
            return;
        }

        int targetProcessedChunks = (progress >= 1.0f)
            ? totalChunks
            : static_cast<int>(progress * static_cast<float>(totalChunks));
        bool targetState = (_fadeMode == FadeMode::FADING_OUT);

        while (_processedChunkIndex < targetProcessedChunks && _processedChunkIndex < totalChunks) {
            int idx;
            do {
                _permState = static_cast<uint16_t>((_permState * _permMultiplier + _permIncrement) & 0x7FFu);
                idx = static_cast<int>(_permState ^ _permXor);
            } while (idx >= totalChunks);
            setChunkMask(idx, targetState);
            _processedChunkIndex++;
        }
        
        if (progress >= 1.0f) {
            _fadeMode = (_fadeMode == FadeMode::FADING_OUT) ? FadeMode::FADE_OUT_COMPLETE : FadeMode::FADE_IN_COMPLETE;
            debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Fade %s Reached Full Completion.\r\n", 
                        (_fadeMode == FadeMode::FADE_OUT_COMPLETE) ? "Out" : "In");
        }
    }
}
