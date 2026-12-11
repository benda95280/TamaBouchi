#include "RainbowWeatherEffect.h"
#include "GlobalMappings.h"
#include <U8g2lib.h>
#include <cmath>
#include <algorithm>
#include <memory>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "SerialForwarder.h"
#include "GameStats.h"
#include "Helper/TrigUtils.h"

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

RainbowWeatherEffect::RainbowWeatherEffect(GameContext& context)
    : WeatherEffectBase(context), _cloudRenderer() {
    if (_context.renderer && _context.display) {
        _cloudRenderer.init(*_context.renderer, *_context.display, &_context.rng);
    }
    if (_context.serialForwarder) _context.serialForwarder->println("RainbowWeatherEffect created");
}

void RainbowWeatherEffect::init(unsigned long currentTime) {
    if (!_context.renderer) {
        if (_context.serialForwarder) _context.serialForwarder->println("RainbowWeatherEffect Error: Renderer from context is null in init.");
        return;
    }
    if (_context.serialForwarder) _context.serialForwarder->println("RainbowWeatherEffect init");

    _rainbowCenterX = _context.renderer->getWidth() / 2;
    _rainbowStartRadius = _context.renderer->getWidth() * 0.55f;
    _rainbowCenterY = _context.renderer->getYOffset() + _context.renderer->getHeight() + 10;
    _rainbowBandThickness = 3; _numRainbowBands = 4; _rainbowBandSpacing = 2;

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
                            
    if (_context.serialForwarder) _context.serialForwarder->printf("RainbowWeatherEffect: Clouds initialized (%d active).\n", numActiveClouds);
    
    if (_context.particleSystem) _context.particleSystem->reset();
    _lastSparkleSpawnTime = currentTime;
}

void RainbowWeatherEffect::update(unsigned long currentTime) {
    // Update clouds using CloudRenderer
    if (_context.renderer) {
        int screenW = _context.renderer->getWidth();
        int cloudMaxY = _context.renderer->getHeight() / 2 + 10;
        
        _cloudRenderer.update(currentTime, _clouds, MAX_CLOUDS_RAINBOW,
                               screenW, CLOUD_CONFIG.maxY, cloudMaxY,
                               CLOUD_CONFIG.wrapBuffer, CLOUD_CONFIG.speedMinTenths, CLOUD_CONFIG.speedMaxTenths,
                               _currentWindFactor, CLOUD_CONFIG.windInfluenceMultiplier,
                               CLOUD_CONFIG.updateIntervalMs, _lastCloudUpdateTimeRainbow);
    }
    
    updateSparkles(currentTime);
    if (_context.particleSystem) {
        static unsigned long lastRainbowUpdate = currentTime;
        unsigned long dt = currentTime - lastRainbowUpdate;
        lastRainbowUpdate = currentTime;
        _context.particleSystem->update(currentTime, dt);
    }
}

void RainbowWeatherEffect::drawBackground() {
    drawProgrammaticRainbow();
    
    // Draw clouds using CloudRenderer
    if (_context.renderer && _context.gameStats) {
        // Calculate darkness based on time of day (synchronized with stars)
        float timeOfDay = (float)(_context.gameStats->getActiveRuntimeMs() % GAME_DAY_DURATION_MS) / (float)GAME_DAY_DURATION_MS;
        float darkness = 0.0f;
        if (timeOfDay < 0.19166f || timeOfDay > 0.85f) {
            darkness = 1.0f;
        } else if (timeOfDay >= 0.19166f && timeOfDay <= 0.29166f) {
            darkness = 1.0f - ((timeOfDay - 0.19166f) * 10.0f);
        } else if (timeOfDay >= 0.75f && timeOfDay <= 0.85f) {
            darkness = (timeOfDay - 0.75f) * 10.0f;
        }

        _cloudRenderer.draw(_clouds, MAX_CLOUDS_RAINBOW, _context.renderer->getYOffset(), _context.renderer->getHeight(), 0.0f, false, nullptr, darkness);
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

void RainbowWeatherEffect::drawProgrammaticRainbow() {
    if (!_context.display || !_context.renderer) return;
    U8G2* u8g2 = _context.display;

    uint8_t originalColor = u8g2->getDrawColor();
    int renderOffsetX = _context.renderer->getXOffset();
    int renderOffsetY = _context.renderer->getYOffset();

    for (int i = 0; i < _numRainbowBands; ++i) {
        int r = _rainbowStartRadius + i * (_rainbowBandThickness + _rainbowBandSpacing);
        u8g2->setDrawColor(1);
        
        // Use more segments for a smoother rainbow
        const int numSegments = 30;
        int prevX = -1, prevY = -1;
        
        for (int j = 0; j <= numSegments; ++j) {
            float angle = PI_F + (PI_F * j / numSegments);
            int x = renderOffsetX + _rainbowCenterX + static_cast<int>(roundf(TrigUtils::fastCos(angle) * r));
            int y = renderOffsetY + _rainbowCenterY + static_cast<int>(roundf(TrigUtils::fastSin(angle) * r));
            
            if (y < renderOffsetY + _context.renderer->getHeight()) {
                if (prevX != -1) {
                    u8g2->drawLine(prevX, prevY, x, y);
                    // Add thickness
                    for (int t = 1; t < _rainbowBandThickness; ++t) {
                        u8g2->drawLine(prevX, prevY - t, x, y - t);
                    }
                }
                prevX = x;
                prevY = y;
            } else {
                prevX = -1;
            }
        }
    }
    u8g2->setDrawColor(originalColor);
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

bool RainbowWeatherEffect::isCoordOverRainbow(int x, int y) const {
    int dx = x - _rainbowCenterX;
    int dy = y - _rainbowCenterY;
    int distSq = dx * dx + dy * dy;
    
    int minR = _rainbowStartRadius - 2;
    int maxR = _rainbowStartRadius + _numRainbowBands * (_rainbowBandThickness + _rainbowBandSpacing) + 2;
    
    return (distSq >= minR * minR && distSq <= maxR * maxR && y < _rainbowCenterY);
}