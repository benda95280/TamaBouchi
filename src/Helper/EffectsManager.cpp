#include "EffectsManager.h"
#include "Renderer.h" 
#include "SerialForwarder.h" 
#include <U8g2lib.h> 
#include <algorithm> // For std::min, std::max, std::swap, std::clamp
#include <vector>    
#include <cmath>     // For std::roundf
#include "../DebugUtils.h"
#include "FastDraw.h"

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
    _fadeOutTargetCoverage(0.0f),
    _processedChunkIndex(0)
{
    _fadeMaskWidthChunks = (_renderer.getWidth() + FADE_PIXEL_CHUNK_SIZE - 1) / FADE_PIXEL_CHUNK_SIZE;
    _fadeMaskHeightChunks = (_renderer.getHeight() + FADE_PIXEL_CHUNK_SIZE - 1) / FADE_PIXEL_CHUNK_SIZE;
    
    if (_fadeMaskWidthChunks > 0 && _fadeMaskHeightChunks > 0) {
        _fadeOverlayMask.resize(_fadeMaskWidthChunks * _fadeMaskHeightChunks, false); 
        _shuffledChunkIndices.resize(_fadeMaskWidthChunks * _fadeMaskHeightChunks); // Resize shuffled indices too
    } else {
        // Handle edge case where dimensions are too small for any chunks
        _fadeMaskWidthChunks = 0;
        _fadeMaskHeightChunks = 0;
    }
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Fade mask initialized to %d x %d chunks.\r\n", _fadeMaskWidthChunks, _fadeMaskHeightChunks);
}

void EffectsManager::triggerScreenShake(ShakePower power, unsigned long durationMs) {
    _isShaking = true;
    _shakeStartTime = millis();
    _shakeEndTime = _shakeStartTime + durationMs;
    _baseShakeMagnitude = static_cast<float>(power) * SHAKE_BASE_MULTIPLIER;
    _currentShakeMagnitude = _baseShakeMagnitude;
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Screen Shake Triggered (Power: %u, BaseMag: %.2f, Dur: %lu ms)\r\n", 
                static_cast<uint8_t>(power), _baseShakeMagnitude, durationMs);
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
            xOffset += random(-currentMagInt, currentMagInt + 1);
            yOffset += random(-currentMagInt, currentMagInt + 1);
        }
    }
}

bool EffectsManager::isShaking() const {
    return _isShaking;
}

void EffectsManager::resetFade() {
    _fadeMode = FadeMode::NONE;
    if (!_fadeOverlayMask.empty()) { 
        _fadeOverlayMask.assign(_fadeOverlayMask.size(), false); // Reset all to transparent
    }
    _processedChunkIndex = 0; // Reset shuffle progress
    debugPrint(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Fade reset.");
}

void EffectsManager::resetFadeOut() {
    resetFade();
}

bool EffectsManager::triggerShootingStar() {
    if (_shootingStar.active) return false;
    _shootingStar.active = true;
    _shootingStar.x = random(0, _renderer.getWidth());
    _shootingStar.y = 0;
    _shootingStar.vx = ((float)random(15, 30) / 10.0f) * (random(0,2) == 0 ? 1 : -1);
    _shootingStar.vy = (float)random(10, 25) / 10.0f;
    _shootingStar.tailLength = random(10, 20);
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

void EffectsManager::triggerFadeOutToBlack(unsigned long durationMs) {
    _fadeMode = FadeMode::FADING_OUT;
    _fadeDurationMs = durationMs > 0 ? durationMs : 1; 
    _fadeStartTime = millis();
    _fadeOutTargetCoverage = 0.0f; 
    
    if (!_fadeOverlayMask.empty()) {
        std::fill(_fadeOverlayMask.begin(), _fadeOverlayMask.end(), false); 
    }

    // --- Initialize and Shuffle Indices ---
    int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
    if (totalChunks > 0) {
        for(int i = 0; i < totalChunks; ++i) {
            _shuffledChunkIndices[i] = i;
        }
        // Fisher-Yates Shuffle
        for (int i = totalChunks - 1; i > 0; --i) {
            int j = (uint32_t)(((uint64_t)esp_random() * (i + 1)) >> 32); 
            std::swap(_shuffledChunkIndices[i], _shuffledChunkIndices[j]);
        }
    }
    _processedChunkIndex = 0;
    
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: FadeOutToBlack Triggered (Dur: %lu ms, %d total chunks)\r\n", _fadeDurationMs, totalChunks);
}

void EffectsManager::triggerFadeInFromBlack(unsigned long durationMs) {
    _fadeMode = FadeMode::FADING_IN;
    _fadeDurationMs = durationMs > 0 ? durationMs : 1;
    _fadeStartTime = millis();
    _fadeOutTargetCoverage = 0.0f;
    
    if (!_fadeOverlayMask.empty()) {
        std::fill(_fadeOverlayMask.begin(), _fadeOverlayMask.end(), true); // Start fully black
    }

    // --- Initialize and Shuffle Indices ---
    int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
    if (totalChunks > 0) {
        for(int i = 0; i < totalChunks; ++i) {
            _shuffledChunkIndices[i] = i;
        }
        // Fisher-Yates Shuffle
        for (int i = totalChunks - 1; i > 0; --i) {
            int j = (uint32_t)(((uint64_t)esp_random() * (i + 1)) >> 32); 
            std::swap(_shuffledChunkIndices[i], _shuffledChunkIndices[j]);
        }
    }
    _processedChunkIndex = 0;
    
    debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: FadeInFromBlack Triggered (Dur: %lu ms, %d total chunks)\r\n", _fadeDurationMs, totalChunks);
}

bool EffectsManager::isFading() const {
    return _fadeMode == FadeMode::FADING_OUT || _fadeMode == FadeMode::FADING_IN;
}

bool EffectsManager::isFadeOutComplete() const {
    return _fadeMode == FadeMode::FADE_OUT_COMPLETE;
}

bool EffectsManager::isFadeInComplete() const {
    return _fadeMode == FadeMode::FADE_IN_COMPLETE;
}

void EffectsManager::drawFadeOverlay() {
    if (_fadeMode == FadeMode::NONE || _fadeMode == FadeMode::FADE_IN_COMPLETE || _fadeOverlayMask.empty()) { 
        return;
    }

    U8G2* u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2) return;

    // Initialize the FastDraw buffer pointer before rendering
    FastDraw::init(u8g2);

    int screenW = _renderer.getWidth();
    int screenH = _renderer.getHeight();

    // Iterate through the chunk grid
    for (int y_chunk = 0; y_chunk < _fadeMaskHeightChunks; ++y_chunk) {
        for (int x_chunk = 0; x_chunk < _fadeMaskWidthChunks; ++x_chunk) {
            if (_fadeOverlayMask[y_chunk * _fadeMaskWidthChunks + x_chunk]) { 
                // Logical starting pixel for this chunk
                int logX = x_chunk * FADE_PIXEL_CHUNK_SIZE;
                int logY = y_chunk * FADE_PIXEL_CHUNK_SIZE;

                for (int dy = 0; dy < FADE_PIXEL_CHUNK_SIZE; dy++) {
                    int py = logY + dy;
                    if (py >= screenH) continue;

                    for (int dx = 0; dx < FADE_PIXEL_CHUNK_SIZE; dx++) {
                        int px = logX + dx;
                        if (px >= screenW) continue;

                        FastDraw::drawPixel(px, py, DrawMode::Clear); // Clear bit (Black)
                    }
                }
            }
        }
    }
}

void EffectsManager::update(unsigned long currentTime) {
    if (_isShaking) {
        if (currentTime >= _shakeEndTime) {
            _isShaking = false;
            _currentShakeMagnitude = 0.0f;
        } else {
            unsigned long totalShakeDuration = _shakeEndTime - _shakeStartTime;
            if (totalShakeDuration == 0) {
                _isShaking = false;
                _currentShakeMagnitude = 0.0f;
            } else {
                float progress = static_cast<float>(currentTime - _shakeStartTime) / static_cast<float>(totalShakeDuration);
                _currentShakeMagnitude = _baseShakeMagnitude * (1.0f - progress);
            }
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
        _fadeOutTargetCoverage = progress; 

        int totalChunks = _fadeMaskWidthChunks * _fadeMaskHeightChunks;
        if (totalChunks == 0) { 
            _fadeMode = (_fadeMode == FadeMode::FADING_OUT) ? FadeMode::FADE_OUT_COMPLETE : FadeMode::FADE_IN_COMPLETE;
            return;
        }

        int targetProcessedChunks = static_cast<int>(progress * static_cast<float>(totalChunks));
        int chunksToProcessThisUpdate = targetProcessedChunks - _processedChunkIndex;

        if (chunksToProcessThisUpdate > 0 && _processedChunkIndex < totalChunks) {
            for (int k = 0; k < chunksToProcessThisUpdate; ++k) {
                if (_processedChunkIndex >= totalChunks) break;
                
                // If fading out, set to true (black). If fading in, set to false (transparent).
                bool targetState = (_fadeMode == FadeMode::FADING_OUT);
                _fadeOverlayMask[_shuffledChunkIndices[_processedChunkIndex]] = targetState;
                _processedChunkIndex++;
            }
        }
        
        if (progress >= 1.0f) {
            // Ensure all remaining chunks are processed if progress is 100%
            while(_processedChunkIndex < totalChunks) {
                 bool targetState = (_fadeMode == FadeMode::FADING_OUT);
                 _fadeOverlayMask[_shuffledChunkIndices[_processedChunkIndex]] = targetState;
                 _processedChunkIndex++;
            }
            _fadeMode = (_fadeMode == FadeMode::FADING_OUT) ? FadeMode::FADE_OUT_COMPLETE : FadeMode::FADE_IN_COMPLETE;
            debugPrintf(DebugFeature::EFFECTS_MANAGER, "EffectsManager: Fade %s Reached Full Completion.\r\n", 
                        (_fadeMode == FadeMode::FADE_OUT_COMPLETE) ? "Out" : "In");
        }
    }
}
