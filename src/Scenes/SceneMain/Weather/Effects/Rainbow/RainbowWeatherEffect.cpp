#include "RainbowWeatherEffect.h"
#include "GlobalMappings.h"
#include "ParticleSystem.h"
#include <U8g2lib.h>
#include <cmath>
#include <algorithm>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "SerialForwarder.h"
#include "GameStats.h"
#include "Helper/TrigUtils.h"
#include "Helper/DrawColorGuard.h"

const CloudConfig RainbowWeatherEffect::CLOUD_CONFIG = {
    3, 6,          // minCirclesPerCloud, maxCirclesPerCloud
    8.0f, 15.0f,   // minBaseRadius, maxBaseRadius
    0.8f,          // maxOffsetXFactor
    0.4f, 0.2f,    // maxOffsetYFactorAbove, maxOffsetYFactorBelow
    0.7f, 1.3f,    // minRadiusVariation, maxRadiusVariation
    5, 12,         // speedMinTenths, speedMaxTenths
    100,           // updateIntervalMs
    0,             // wrapBuffer
    0,             // verticalOffset
    30, 45,        // minY, maxY
    1.5f           // windInfluenceMultiplier
};

RainbowWeatherEffect::RainbowWeatherEffect(GameContext& context, CloudRenderer& sharedCloudRenderer)
    : WeatherEffectBase(context), _cloudRenderer(sharedCloudRenderer) {
    debugPrint(DebugFeature::WEATHER, "RainbowWeatherEffect created");
}

void RainbowWeatherEffect::init(unsigned long currentTime) {
    if (!_context.renderer) {
        debugPrint(DebugFeature::WEATHER, "RainbowWeatherEffect Error: Renderer from context is null in init.");
        return;
    }
    debugPrint(DebugFeature::WEATHER, "RainbowWeatherEffect init");

    _rainbowCenterX = _context.renderer->getWidth() / 2;
    _rainbowStartRadius = _context.renderer->getWidth() * 0.55f;
    _rainbowCenterY = _context.renderer->getYOffset() + _context.renderer->getHeight() + 10;
    _rainbowBandThickness = 3; _numRainbowBands = 4; _rainbowBandSpacing = 2;
    rebuildRainbowCache();

    // Initialize clouds using CloudRenderer
    int screenW = _context.renderer->getWidth();
    int numActiveClouds = _context.rng.next(MIN_ACTIVE_CLOUDS_RAINBOW, MAX_CLOUDS_RAINBOW + 1);
    
    _cloudRenderer.init(currentTime, _clouds, MAX_CLOUDS_RAINBOW, numActiveClouds,
                            screenW, CLOUD_CONFIG.minY, CLOUD_CONFIG.maxY,
                            CLOUD_CONFIG.minCirclesPerCloud, CLOUD_CONFIG.maxCirclesPerCloud,
                            CLOUD_CONFIG.minBaseRadius, CLOUD_CONFIG.maxBaseRadius,
                            CLOUD_CONFIG.maxOffsetXFactor, CLOUD_CONFIG.maxOffsetYFactorAbove, CLOUD_CONFIG.maxOffsetYFactorBelow,
                            CLOUD_CONFIG.minRadiusVariation, CLOUD_CONFIG.maxRadiusVariation,
                            CLOUD_CONFIG.speedMinTenths, CLOUD_CONFIG.speedMaxTenths,
                            CLOUD_CONFIG.verticalOffset, 1.5f);
                            
    debugPrintf(DebugFeature::WEATHER, "RainbowWeatherEffect: Clouds initialized (%d active).\r\n", numActiveClouds);
    
    if (_context.particleSystem) _context.particleSystem->reset();
    _lastSparkleSpawnTime = currentTime;
    _lastRainbowUpdate = currentTime;
}

void RainbowWeatherEffect::update(unsigned long currentTime) {
    // Update clouds using CloudRenderer
    if (_context.renderer) {
        int screenW = _context.renderer->getWidth();
        int cloudMaxY = _context.renderer->getHeight() / 2 + 10;
        
        _cloudRenderer.update(currentTime, _clouds, MAX_CLOUDS_RAINBOW,
                               screenW, CLOUD_CONFIG.minY, std::max(CLOUD_CONFIG.minY, cloudMaxY),
                               CLOUD_CONFIG.wrapBuffer, CLOUD_CONFIG.speedMinTenths, CLOUD_CONFIG.speedMaxTenths,
                               _currentWindFactor, CLOUD_CONFIG.windInfluenceMultiplier,
                               CLOUD_CONFIG.updateIntervalMs, _lastCloudUpdateTimeRainbow);
    }
    
    updateSparkles(currentTime);
    if (_context.particleSystem) {
        unsigned long dt = currentTime - _lastRainbowUpdate;
        _lastRainbowUpdate = currentTime;
        _context.particleSystem->update(currentTime, static_cast<float>(dt));
    }
}

void RainbowWeatherEffect::drawBackground() {
    drawProgrammaticRainbow();
    
    // Draw clouds using CloudRenderer
    if (_context.renderer && _context.gameStats) {
        // Calculate darkness based on time of day (synchronized with stars)
        float timeOfDay = (float)(_context.gameStats->getActiveRuntimeMs() % GAME_DAY_DURATION_MS) / (float)GAME_DAY_DURATION_MS;
        float darkness = GameMath::getNightDarknessFactor(timeOfDay);

        _cloudRenderer.draw(_clouds, MAX_CLOUDS_RAINBOW, _context.renderer->getYOffset(), _context.renderer->getHeight(), darkness);
    }
}

void RainbowWeatherEffect::drawForeground() {
    if (_context.particleSystem) {
        _context.particleSystem->draw();
    }
}

WeatherType RainbowWeatherEffect::getType() const {
    return WeatherType::RAINBOW;
}

void RainbowWeatherEffect::rebuildRainbowCache() {
    _cachedSegCount = 0;
    const int numSegments = 30;
    const int maxRelY = _context.renderer ? _context.renderer->getHeight() : SCREEN_HEIGHT;
    const int baseCenterY = _rainbowCenterY - (_context.renderer ? _context.renderer->getYOffset() : 0);

    for (int i = 0; i < _numRainbowBands; ++i) {
        int r = _rainbowStartRadius + i * (_rainbowBandThickness + _rainbowBandSpacing);
        int prevX = -1, prevY = -1;

        for (int j = 0; j <= numSegments; ++j) {
            float angle = PI_F + (PI_F * j / numSegments);
            int x = _rainbowCenterX + static_cast<int>(roundf(TrigUtils::fastCos(angle) * r));
            int y = baseCenterY + static_cast<int>(roundf(TrigUtils::fastSin(angle) * r));

            if (y < maxRelY) {
                if (prevX != -1 && _cachedSegCount < MAX_RAINBOW_SEGMENTS) {
                    _cachedSegments[_cachedSegCount++] = {
                        static_cast<int16_t>(prevX), static_cast<int16_t>(prevY),
                        static_cast<int16_t>(x),     static_cast<int16_t>(y)
                    };
                }
                prevX = x;
                prevY = y;
            } else {
                prevX = -1;
            }
        }
    }
}

void RainbowWeatherEffect::drawProgrammaticRainbow() {
    if (!_context.display || !_context.renderer) return;
    U8G2* u8g2 = _context.display;

    DrawColorGuard colorGuard(u8g2, 1);
    int renderOffsetX = _context.renderer->getXOffset();
    int renderOffsetY = _context.renderer->getYOffset();

    for (uint8_t i = 0; i < _cachedSegCount; ++i) {
        const auto& seg = _cachedSegments[i];
        int x1 = renderOffsetX + seg.x1;
        int y1 = renderOffsetY + seg.y1;
        int x2 = renderOffsetX + seg.x2;
        int y2 = renderOffsetY + seg.y2;
        u8g2->drawLine(x1, y1, x2, y2);
        for (int t = 1; t < _rainbowBandThickness; ++t) {
            u8g2->drawLine(x1, y1 - t, x2, y2 - t);
        }
    }
}

void RainbowWeatherEffect::updateSparkles(unsigned long currentTime) {
    if (!_context.particleSystem || currentTime - _lastSparkleSpawnTime < SPARKLE_SPAWN_INTERVAL_MS) return;

    if (_context.rng.next(100) < 40) { // 40% chance to spawn sparkles each interval
        int numSparkles = _context.rng.next(1, MAX_SPARKLES_PER_BURST + 1);
        for (int i = 0; i < numSparkles; ++i) {
            // Find a random point that is likely to be near the rainbow
            int r = _rainbowStartRadius + (int)_context.rng.next(0, _numRainbowBands * (_rainbowBandThickness + _rainbowBandSpacing));
            float angle = PI_F + (PI_F * _context.rng.nextFloat());
            
            int x = _rainbowCenterX + static_cast<int>(roundf(TrigUtils::fastCos(angle) * r));
            int y = _rainbowCenterY + static_cast<int>(roundf(TrigUtils::fastSin(angle) * r));

            if (y > 0 && y < _context.renderer->getHeight()) {
                _context.particleSystem->spawnParticle(
                    x, y, 
                    _context.rng.nextFloat(-0.1f, 0.11f), _context.rng.nextFloat(-0.05f, 0.06f),
                    _context.rng.next(500, 1201), '*', FONT_MEDIUM, DrawMode::Solid
                );
            }
        }
    }
    _lastSparkleSpawnTime = currentTime;
}