#ifndef SUNNY_WEATHER_EFFECT_H
#define SUNNY_WEATHER_EFFECT_H

#include "Scenes/SceneMain/Weather/Effects/WeatherEffectBase.h"
// GameContext will be included via WeatherEffectBase.h

class SunnyWeatherEffect : public WeatherEffectBase {
public:
    SunnyWeatherEffect(GameContext& context);
    ~SunnyWeatherEffect() override = default;

    void init(unsigned long currentTime) override;
    void update(unsigned long currentTime) override;
    void drawBackground() override;
    void drawForeground() override;
    WeatherType getType() const override;

    void startFadeOut(unsigned long duration) override;
};

#endif // SUNNY_WEATHER_EFFECT_H