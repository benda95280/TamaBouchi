#ifndef CLOUDY_WEATHER_EFFECT_H
#define CLOUDY_WEATHER_EFFECT_H

#include "Scenes/SceneMain/Weather/Effects/WeatherEffectBase.h"
#include "Scenes/SceneMain/Weather/Effects/CloudRenderer.h"
#include <memory>
// GameContext is included via WeatherEffectBase.h

class CloudyWeatherEffect : public WeatherEffectBase {
public:
    // Constructor now takes GameContext
    CloudyWeatherEffect(GameContext& context);
    ~CloudyWeatherEffect() override = default;

    void init(unsigned long currentTime) override;
    void update(unsigned long currentTime) override;
    void drawBackground() override;
    void drawForeground() override;
    WeatherType getType() const override;

private:
    static const int MAX_CLOUDS = 3;
    CloudRenderer::Cloud _clouds[MAX_CLOUDS];
    unsigned long _lastCloudUpdateTime = 0;
    
    std::unique_ptr<CloudRenderer> _cloudRenderer;
};

#endif // CLOUDY_WEATHER_EFFECT_H