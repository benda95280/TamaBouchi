#include "AuroraWeatherEffect.h"
#include "Helper/TrigUtils.h"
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
    int screenW = _context.renderer->getWidth();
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

    uint8_t originalColor = u8g2->getDrawColor();
    u8g2->setDrawColor(2); // Use XOR for transparency

    int screenW = renderer.getWidth();

    for(int i = 0; i < MAX_CURTAINS; ++i) {
        const auto& curtain = _curtains[i];
        for (float x = 0; x < screenW; x += 1.0f) {
            // Dither based on X position and global alpha
            if (_context.rng.next(100) > (x / screenW * 70 + 30) * _globalAlpha) continue;

            float y_offset = TrigUtils::fastSin(x * curtain.frequency + curtain.timeOffset) * curtain.amplitude;
            float y_pos = curtain.baseY + y_offset;

            for(int t = 0; t < curtain.thickness; ++t) {
                int drawX = renderer.getXOffset() + static_cast<int>(roundf(x));
                int drawY = renderer.getYOffset() + static_cast<int>(roundf(y_pos + t - curtain.thickness / 2.0f));
                u8g2->drawPixel(drawX, drawY);
            }
        }
    }
    u8g2->setDrawColor(originalColor);
}

void AuroraWeatherEffect::drawForeground() {}

WeatherType AuroraWeatherEffect::getType() const {
    return WeatherType::AURORA;
}