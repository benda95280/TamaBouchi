#ifndef WEATHER_MANAGER_H
#define WEATHER_MANAGER_H

#include "Renderer.h"
#include "Scenes/SceneMain/Weather/WeatherTypes.h"
#include "GlobalMappings.h"
#include <Arduino.h>
#include <array>
#include <memory>
#include <variant>
#include "Scenes/SceneMain/Weather/Effects/BirdManager.h"
#include "Scenes/SceneMain/Weather/Effects/CloudRenderer.h"
#include "Effects/None/NoneWeatherEffect.h"
#include "Effects/Sunny/SunnyWeatherEffect.h"
#include "Effects/Cloudy/CloudyWeatherEffect.h"
#include "Effects/Precipitation/PrecipitationEffect.h"
#include "Effects/Storm/StormWeatherEffect.h"
#include "Effects/Rainbow/RainbowWeatherEffect.h"
#include "Effects/Windy/WindyWeatherEffect.h"
#include "Effects/Fog/FogWeatherEffect.h"
#include "Effects/Aurora/AuroraWeatherEffect.h"
#include "System/GameContext.h"

struct WeatherInfo {
    WeatherType type;
    uint8_t chance;
    unsigned long minDurationMs;
    unsigned long maxDurationMs;
};

class WeatherManager {
public:
    WeatherManager(GameContext& context);
    ~WeatherManager();

    void init();
    void update(unsigned long currentTime);
    void drawBackground(bool allowDrawing);
    void drawForeground(bool allowDrawing);
    void forceWeather(WeatherType type, unsigned long durationMs);
    void forceWind(float windFactor);
    void forceAddSecondaryEffect(std::string_view effectName);
    void forceSpawnBirds(int count);

    [[nodiscard]] RainIntensityState getRainIntensityState() const;
    [[nodiscard]] float getActualWindFactor() const;
    [[nodiscard]] uint8_t getIntensityAdjustedDensity() const;
    void getActiveEffectsString(char* buffer, size_t size) const;

    [[nodiscard]] static const char* weatherTypeToString(WeatherType type);
    [[nodiscard]] static const char* rainStateToString(RainIntensityState state);

    void clearEffects();

private:
    GameContext& _context;

    CloudRenderer _sharedCloudRenderer;
    NoneWeatherEffect _noneEffect;
    SunnyWeatherEffect _sunnyEffect;
    PrecipitationEffect _precipitationEffect;
    WindyWeatherEffect _windyEffect;
    AuroraWeatherEffect _auroraEffect;
    std::variant<std::monostate, CloudyWeatherEffect, RainbowWeatherEffect, StormWeatherEffect> _primaryComplexEffect;
    std::unique_ptr<FogWeatherEffect> _fogEffect;

    std::array<WeatherEffectBase*, 5> _activeEffectPtrs;
    uint8_t _activeEffectCount = 0;
    BirdManager _birdManager;

    unsigned long _currentWeatherStartTime = 0;
    unsigned long _currentWeatherDuration = 0;
    RainIntensityState _rainIntensityState = RainIntensityState::NONE;
    uint8_t _currentParticleDensity = 0;

    float _actualWindFactor = 0.0f;
    float _startWindFactor = 0.0f;
    float _targetWindFactor = 0.0f;
    unsigned long _windChangeStartTime = 0;
    unsigned long _nextWindTargetTime = 0;
    static constexpr unsigned long WIND_TARGET_INTERVAL_MS = ONE_MINUTE_MS;
    static const unsigned long WIND_TRANSITION_DURATION_MS = 15000;
    static constexpr float STORM_WIND_FACTOR_MIN = 1.0f;

    WeatherType _pendingNextWeatherType = WeatherType::NONE;
    bool _isFadingOut = false;
    static const unsigned long FADEOUT_DURATION_MS = 30000;

    void updateWeatherState(unsigned long currentTime);
    void updateWind(unsigned long currentTime);
    void selectNextWeather(unsigned long currentTime);
    void updateParticleDensity(unsigned long currentTime);
    void updateWeatherComposition(WeatherType type);
    [[nodiscard]] WeatherType peekNextWeatherType() const;
};

#endif
