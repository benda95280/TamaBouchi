#include "CloudyWeatherEffect.h"
#include <cmath>
#include <algorithm>
#include <U8g2lib.h>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "SerialForwarder.h"
#include "Renderer.h"
#include "Scenes/SceneMain/Weather/Helpers/CloudConfig.h"
#include "GameStats.h"

static const CloudConfig CONFIG = CloudConfig::cloudyDefaults();

CloudyWeatherEffect::CloudyWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
    if (_context.serialForwarder) _context.serialForwarder->println("CloudyWeatherEffect created");
    if (_context.renderer && _context.display) {
        _cloudRenderer = std::make_unique<CloudRenderer>(*_context.renderer, *_context.display, &_context.rng);
    }
}

void CloudyWeatherEffect::init(unsigned long currentTime) {
    if (!_context.renderer || !_context.display || !_cloudRenderer) return;
    
    _lastCloudUpdateTime = currentTime;
    int screenW = _context.renderer->getWidth();
    int screenH_half = _context.renderer->getHeight() / 2;
    int numActiveClouds = 2;
    
    _cloudRenderer->init(currentTime, _clouds, MAX_CLOUDS, numActiveClouds,
                         screenW, CONFIG.minY, screenH_half - (int)(CONFIG.maxBaseRadius * 1.5f) - 10 + CONFIG.verticalOffset,
                         CONFIG.minCirclesPerCloud, CONFIG.maxCirclesPerCloud,
                         CONFIG.minBaseRadius, CONFIG.maxBaseRadius,
                         CONFIG.maxOffsetXFactor, CONFIG.maxOffsetYFactorAbove, CONFIG.maxOffsetYFactorBelow,
                         CONFIG.minRadiusVariation, CONFIG.maxRadiusVariation,
                         CONFIG.speedMinTenths, CONFIG.speedMaxTenths,
                         CONFIG.verticalOffset);
                         
    if (_context.serialForwarder) _context.serialForwarder->println("CloudyWeatherEffect init: Clouds initialized.");
}

void CloudyWeatherEffect::update(unsigned long currentTime) {
    if (!_context.renderer || !_cloudRenderer) return;
    
    int screenW = _context.renderer->getWidth();
    int screenH_half = _context.renderer->getHeight() / 2;
    int cloudMaxY = screenH_half - (int)(CONFIG.maxBaseRadius * 1.5f) - 10 + CONFIG.verticalOffset;
    
    _cloudRenderer->update(currentTime, _clouds, MAX_CLOUDS,
                           screenW, CONFIG.minY, cloudMaxY,
                           CONFIG.wrapBuffer, CONFIG.speedMinTenths, CONFIG.speedMaxTenths,
                           _currentWindFactor, CONFIG.windInfluenceMultiplier,
                           CONFIG.updateIntervalMs, _lastCloudUpdateTime);
}

void CloudyWeatherEffect::drawBackground() {
    if (!_context.renderer || !_context.display || !_cloudRenderer || !_context.gameStats) return;
    
    int screenTopOffset = _context.renderer->getYOffset();
    int screenHeight = _context.renderer->getHeight();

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
    
    _cloudRenderer->draw(_clouds, MAX_CLOUDS, screenTopOffset, screenHeight, CONFIG.verticalOffset, false, nullptr, darkness);
}

void CloudyWeatherEffect::drawForeground() {}

WeatherType CloudyWeatherEffect::getType() const {
    return WeatherType::CLOUDY;
}