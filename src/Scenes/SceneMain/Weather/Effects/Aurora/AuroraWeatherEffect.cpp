#include "AuroraWeatherEffect.h"
#include "Helper/TrigUtils.h"
#include "Helper/FastDraw.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "Renderer.h"

AuroraWeatherEffect::AuroraWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
    debugPrint(DebugFeature::WEATHER, "AuroraWeatherEffect created");
}

void AuroraWeatherEffect::init(unsigned long currentTime) {
    if (!_context.renderer) return;
    int screenH = _context.renderer->getHeight();

    for(int i = 0; i < MAX_CURTAINS; ++i) {
        _curtains[i].baseY = (float)_context.rng.next(5, screenH / 3); // Start Y position
        _curtains[i].amplitude = (float)_context.rng.next(4, 12);
        _curtains[i].frequency = (float)_context.rng.next(4, 10) / 100.0f;
        _curtains[i].speed = ((float)_context.rng.next(3, 11) / 100.0f) * 0.7f; // Reduced speed by 30%
        _curtains[i].timeOffset = (float)_context.rng.next(0, 1000);
        _curtains[i].thickness = (float)_context.rng.next(2, 5);
    }
    _globalAlpha = 1.0f;
    _fadeController = FadeController();
    debugPrint(DebugFeature::WEATHER, "AuroraWeatherEffect initialized.");
}

void AuroraWeatherEffect::startFadeOut(unsigned long duration) {
    if (_fadeController.isFadingOut()) return;
    _fadeController.startFadeOut(duration);
}

void AuroraWeatherEffect::update(unsigned long currentTime) {
    if (_fadeController.isFadingOut()) {
        _fadeController.update(currentTime);
        _globalAlpha = 1.0f - _fadeController.getProgress();
    } else {
        _globalAlpha = 1.0f;
    }

    for(int i = 0; i < MAX_CURTAINS; ++i) {
        _curtains[i].timeOffset += _curtains[i].speed;
    }
}

void AuroraWeatherEffect::drawBackground() {
    if (!_context.renderer || !_context.display || _globalAlpha <= 0.0f) return;
    U8G2* u8g2 = _context.display;
    Renderer& renderer = *_context.renderer;

    FastDraw::init(u8g2);
    const int screenW = renderer.getWidth();
    const int offsetX = renderer.getXOffset();
    const int offsetY = renderer.getYOffset();
    const float invScreenW = (screenW > 0) ? (1.0f / static_cast<float>(screenW)) : 0.0f;

    for (int i = 0; i < MAX_CURTAINS; ++i) {
        const auto& curtain = _curtains[i];
        const float halfThick = curtain.thickness * 0.5f;
        float phase = curtain.timeOffset;
        const int animSeed = static_cast<int>(curtain.timeOffset * 16.0f) + i * 31;
        for (int x = 0; x < screenW; ++x) {
            // Spatial hash dither based on X position and global alpha (avoids RNG + roundf per column)
            float thresh01 = (static_cast<float>(x) * invScreenW * 0.70f + 0.30f) * _globalAlpha;
            if (FastDraw::spatialDither01(x + animSeed, static_cast<int>(curtain.baseY)) > thresh01) {
                phase += curtain.frequency;
                continue;
            }

            float y_pos = curtain.baseY + TrigUtils::fastSin(phase) * curtain.amplitude;
            int startY = static_cast<int>(y_pos - halfThick);
            FastDraw::drawVLine(offsetX + x, offsetY + startY, curtain.thickness, DrawMode::XOR);
            phase += curtain.frequency;
        }
    }
}

void AuroraWeatherEffect::drawForeground() {}

WeatherType AuroraWeatherEffect::getType() const {
    return WeatherType::AURORA;
}