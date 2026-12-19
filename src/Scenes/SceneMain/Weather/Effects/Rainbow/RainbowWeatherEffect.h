#ifndef RAINBOW_WEATHER_EFFECT_H
#define RAINBOW_WEATHER_EFFECT_H

#include "Scenes/SceneMain/Weather/Effects/WeatherEffectBase.h"
#include "Scenes/SceneMain/Weather/Effects/CloudRenderer.h"
#include "Scenes/SceneMain/Weather/Helpers/CloudConfig.h"
#include <array>
#include <cstdint>

class RainbowWeatherEffect : public WeatherEffectBase {
public:
    RainbowWeatherEffect(GameContext& context, CloudRenderer& sharedCloudRenderer);
    ~RainbowWeatherEffect() override = default;

    void init(unsigned long currentTime) override;
    void update(unsigned long currentTime) override;
    void drawBackground() override;
    void drawForeground() override;
    WeatherType getType() const override;

private:
    // Rainbow specific members
    int _rainbowCenterX;
    int _rainbowCenterY;
    int _rainbowStartRadius;
    int _rainbowBandThickness;
    int _numRainbowBands;
    int _rainbowBandSpacing;

    // Cloud specific members - now using CloudRenderer types
    static const int MAX_CLOUDS_RAINBOW = 8;
    static const int MIN_ACTIVE_CLOUDS_RAINBOW = 3;
    CloudRenderer::Cloud _clouds[MAX_CLOUDS_RAINBOW];
    unsigned long _lastCloudUpdateTimeRainbow = 0;

    static const CloudConfig CLOUD_CONFIG;

    // Sparkle Effect
    unsigned long _lastSparkleSpawnTime = 0;
    unsigned long _lastRainbowUpdate = 0;
    static const unsigned long SPARKLE_SPAWN_INTERVAL_MS = 600;
    static const int MAX_SPARKLES_PER_BURST = 2;

    struct RainbowSegment {
        int16_t x1, y1, x2, y2;
    };
    static constexpr int MAX_RAINBOW_SEGMENTS = 120; // 4 bands * 30 segments
    std::array<RainbowSegment, MAX_RAINBOW_SEGMENTS> _cachedSegments{};
    uint8_t _cachedSegCount = 0;

    CloudRenderer& _cloudRenderer;

    void rebuildRainbowCache();
    void drawProgrammaticRainbow();
    void updateSparkles(unsigned long currentTime);
};

#endif // RAINBOW_WEATHER_EFFECT_H