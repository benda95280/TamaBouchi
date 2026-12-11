#ifndef AURORA_WEATHER_EFFECT_H
#define AURORA_WEATHER_EFFECT_H

#include "Scenes/SceneMain/Weather/Effects/WeatherEffectBase.h"
#include "Scenes/SceneMain/Weather/Helpers/FadeController.h"

class AuroraWeatherEffect : public WeatherEffectBase {
public:
    AuroraWeatherEffect(GameContext& context);
    ~AuroraWeatherEffect() override = default;

    void init(unsigned long currentTime) override;
    void update(unsigned long currentTime) override;
    void drawBackground() override;
    void drawForeground() override;
    WeatherType getType() const override;

    void startFadeOut(unsigned long duration) override;

private:
    struct Curtain {
        float baseY; // Changed from baseX
        float amplitude;
        float frequency;
        float speed;
        float timeOffset;
        float thickness;
    };

    static const int MAX_CURTAINS = 3;
    Curtain _curtains[MAX_CURTAINS];
    
    float _globalAlpha; // 0.0 (transparent) to 1.0 (opaque)
    FadeController _fadeController;
};

#endif // AURORA_WEATHER_EFFECT_H