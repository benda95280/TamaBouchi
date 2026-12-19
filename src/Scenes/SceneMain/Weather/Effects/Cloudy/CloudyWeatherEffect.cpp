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
#include "GlobalMappings.h"

static const CloudConfig CONFIG = CloudConfig::cloudyDefaults();

CloudyWeatherEffect::CloudyWeatherEffect(GameContext& context, CloudRenderer& sharedCloudRenderer)
    : WeatherEffectBase(context), _cloudRenderer(sharedCloudRenderer) {
    debugPrint(DebugFeature::WEATHER, "CloudyWeatherEffect created");
}

void CloudyWeatherEffect::init(unsigned long currentTime) {
    if (!_context.renderer || !_context.display) return;
    
    _lastCloudUpdateTime = currentTime;
    int screenW = _context.renderer->getWidth();
    int screenH_half = _context.renderer->getHeight() / 2;
    int numActiveClouds = 2;
    
    _cloudRenderer.init(currentTime, _clouds, MAX_CLOUDS, numActiveClouds,
                        screenW, CONFIG.minY, screenH_half - (int)(CONFIG.maxBaseRadius * 1.5f) - 10 + CONFIG.verticalOffset,
                        CONFIG.minCirclesPerCloud, CONFIG.maxCirclesPerCloud,
                        CONFIG.minBaseRadius, CONFIG.maxBaseRadius,
                        CONFIG.maxOffsetXFactor, CONFIG.maxOffsetYFactorAbove, CONFIG.maxOffsetYFactorBelow,
                        CONFIG.minRadiusVariation, CONFIG.maxRadiusVariation,
                        CONFIG.speedMinTenths, CONFIG.speedMaxTenths,
                        CONFIG.verticalOffset);
                         
    debugPrint(DebugFeature::WEATHER, "CloudyWeatherEffect init: Clouds initialized.");
}

void CloudyWeatherEffect::update(unsigned long currentTime) {
    if (!_context.renderer) return;
    
    int screenW = _context.renderer->getWidth();
    int screenH_half = _context.renderer->getHeight() / 2;
    int cloudMaxY = screenH_half - (int)(CONFIG.maxBaseRadius * 1.5f) - 10 + CONFIG.verticalOffset;
    
    _cloudRenderer.update(currentTime, _clouds, MAX_CLOUDS,
                          screenW, CONFIG.minY, cloudMaxY,
                          CONFIG.wrapBuffer, CONFIG.speedMinTenths, CONFIG.speedMaxTenths,
                          _currentWindFactor, CONFIG.windInfluenceMultiplier,
                          CONFIG.updateIntervalMs, _lastCloudUpdateTime);
}

void CloudyWeatherEffect::drawBackground() {
    if (!_context.renderer || !_context.display || !_context.gameStats) return;
    
    int screenTopOffset = _context.renderer->getYOffset();
    int screenHeight = _context.renderer->getHeight();

    // Calculate darkness based on time of day (synchronized with stars)
    float timeOfDay = (float)(_context.gameStats->getActiveRuntimeMs() % GAME_DAY_DURATION_MS) / (float)GAME_DAY_DURATION_MS;
    float darkness = GameMath::getNightDarknessFactor(timeOfDay);
    
    _cloudRenderer.draw(_clouds, MAX_CLOUDS, screenTopOffset, screenHeight, darkness);
}

void CloudyWeatherEffect::drawForeground() {}

WeatherType CloudyWeatherEffect::getType() const {
    return WeatherType::CLOUDY;
}