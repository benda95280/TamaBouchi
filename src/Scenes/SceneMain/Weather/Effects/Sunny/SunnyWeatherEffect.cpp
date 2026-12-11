#include "SunnyWeatherEffect.h"
#include "SerialForwarder.h" 
#include "Renderer.h" 
#include <U8g2lib.h>
#include <cmath>     
#include <algorithm> 
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "Helper/Geometry.h"
#include "Helper/TrigUtils.h"

#include "GlobalMappings.h"

// Constructor now takes GameContext
SunnyWeatherEffect::SunnyWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
    if (_context.serialForwarder) _context.serialForwarder->println("SunnyWeatherEffect created");
}

void SunnyWeatherEffect::init(unsigned long currentTime) {
    if (!_context.renderer) {
        if (_context.serialForwarder) _context.serialForwarder->println("SunnyWeatherEffect Error: Renderer from context is null in init.");
        return;
    }
    if (_context.serialForwarder) _context.serialForwarder->println("SunnyWeatherEffect init");
    
    _sunIsLeft = (_context.rng.next(0, 2) == 0);
    _sunRayAnimationPhase = 0.0f;
    _lastSunRayUpdateTime = currentTime;
    _sunCenterY = SUN_Y_OFFSET_FROM_TOP;

    if (_sunIsLeft) {
        _sunCenterX = SUN_X_OFFSET_FROM_EDGE;
    } else {
        _sunCenterX = _context.renderer->getWidth() - SUN_X_OFFSET_FROM_EDGE;
    }
    
    _fadeController = FadeController();
}

void SunnyWeatherEffect::startFadeOut(unsigned long duration) {
    if (_fadeController.isFadingOut()) return;
    _fadeController.startFadeOut(duration);
    _initialFadeX = _sunCenterX;
    _targetFadeX = _sunIsLeft ? - (float)SUN_OUTER_RADIUS : (float)_context.renderer->getWidth() + (float)SUN_OUTER_RADIUS;
    debugPrintf(DebugFeature::WEATHER, "Sunny effect: Starting fade out. From %.1f to %.1f over %lu ms\r\n", _initialFadeX, _targetFadeX, duration);
}


void SunnyWeatherEffect::update(unsigned long currentTime) {
    if (_fadeController.isFadingOut()) {
        _fadeController.update(currentTime);
        float progress = _fadeController.getProgress();
        _sunCenterX = _initialFadeX + (_targetFadeX - _initialFadeX) * progress;
    }
    
    if(currentTime - _lastSunRayUpdateTime > 50) {
        _sunRayAnimationPhase += SUN_RAY_PULSATION_SPEED;
        if (_sunRayAnimationPhase > TWO_PI_F) _sunRayAnimationPhase -= TWO_PI_F;
        _lastSunRayUpdateTime = currentTime;
    }
}

void SunnyWeatherEffect::drawBackground() {
    // Empty: The sun and its animated rays are now handled globally by ProceduralBackground
}

void SunnyWeatherEffect::drawForeground() { }

WeatherType SunnyWeatherEffect::getType() const {
    return WeatherType::SUNNY;
}