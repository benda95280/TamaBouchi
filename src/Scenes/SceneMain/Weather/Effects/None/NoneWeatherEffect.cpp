#include "NoneWeatherEffect.h"
#include "System/GameContext.h" // Ensure GameContext is known
#include "DebugUtils.h"
#include "SerialForwarder.h"


NoneWeatherEffect::NoneWeatherEffect(GameContext& context) // Takes GameContext
    : WeatherEffectBase(context) { // Pass context to base
    debugPrint(DebugFeature::WEATHER, "NoneWeatherEffect created");
}

void NoneWeatherEffect::init(unsigned long currentTime) {
    debugPrint(DebugFeature::WEATHER, "NoneWeatherEffect init");
}

void NoneWeatherEffect::update(unsigned long currentTime) { }
void NoneWeatherEffect::drawBackground() { }
void NoneWeatherEffect::drawForeground() { }

WeatherType NoneWeatherEffect::getType() const {
    return WeatherType::NONE;
}