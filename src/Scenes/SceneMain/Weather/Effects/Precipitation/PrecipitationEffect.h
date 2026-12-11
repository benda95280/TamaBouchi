#ifndef PRECIPITATION_EFFECT_H
#define PRECIPITATION_EFFECT_H

#include "Scenes/SceneMain/Weather/Effects/WeatherEffectBase.h"
#include <array>

static constexpr size_t MAX_PRECIP_PARTICLES = 80;

struct PrecipitationConfig {
    int maxParticles;
    float speedMin;
    float speedMax;
    float windInfluence;
    bool isRain;
};

class PrecipitationEffect : public WeatherEffectBase {
public:
    PrecipitationEffect(GameContext& context, PrecipitationConfig config = getConfigForType(WeatherType::RAINY));
    ~PrecipitationEffect() override;

    void configure(WeatherType type);
    void setConfig(PrecipitationConfig config, WeatherType type);

    void init(unsigned long currentTime) override;
    void update(unsigned long currentTime) override;
    void drawBackground() override;
    void drawForeground() override;
    WeatherType getType() const override;
    void reset() override;

    static PrecipitationConfig getConfigForType(WeatherType type);

private:
    struct Particle {
        float x, y;
        float speed;
        bool active;
    };

    PrecipitationConfig _config;
    std::array<Particle, MAX_PRECIP_PARTICLES> _particles{};
    WeatherType _type;

    void resetParticle(int index, int screenW, int screenH);
};

#endif
