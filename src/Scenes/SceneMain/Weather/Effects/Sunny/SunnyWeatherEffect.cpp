#include "SunnyWeatherEffect.h"
#include "SerialForwarder.h"
#include "System/GameContext.h"
#include "DebugUtils.h"

SunnyWeatherEffect::SunnyWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
    debugPrint(DebugFeature::WEATHER, "SunnyWeatherEffect created");
}

void SunnyWeatherEffect::init(unsigned long /*currentTime*/) {
    if (!_context.renderer) {
        debugPrint(DebugFeature::WEATHER, "SunnyWeatherEffect Error: Renderer from context is null in init.");
        return;
    }
    debugPrint(DebugFeature::WEATHER, "SunnyWeatherEffect init");
}

void SunnyWeatherEffect::startFadeOut(unsigned long duration) {
    debugPrintf(DebugFeature::WEATHER, "Sunny effect: Starting fade out over %lu ms\r\n", duration);
}

void SunnyWeatherEffect::update(unsigned long /*currentTime*/) {
}

void SunnyWeatherEffect::drawBackground() {
    // Empty: The sun and its animated rays are now handled globally by ProceduralBackground
}

void SunnyWeatherEffect::drawForeground() { }

WeatherType SunnyWeatherEffect::getType() const {
    return WeatherType::SUNNY;
}