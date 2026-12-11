#ifndef STORM_WEATHER_EFFECT_H
#define STORM_WEATHER_EFFECT_H

#include "Scenes/SceneMain/Weather/Effects/WeatherEffectBase.h"
#include "Animator.h" 
#include <vector>
#include <memory>
#include "System/GameContext.h"
#include "Helper/GraphicAssetTypes.h"

// Forward declaration of the bitmap data to keep the header clean
extern const unsigned char epd_bitmap_strike1[] PROGMEM;
extern const unsigned char epd_bitmap_strike2[] PROGMEM;
extern const unsigned char epd_bitmap_strike3[] PROGMEM;


class StormWeatherEffect : public WeatherEffectBase {
public:
    StormWeatherEffect(GameContext& context); 
    ~StormWeatherEffect() override = default;

    void init(unsigned long currentTime) override;
    void update(unsigned long currentTime) override;
    void drawBackground() override; 
    void drawForeground() override;
    WeatherType getType() const override;

private:
    // --- All Rain and Wind members have been removed ---

    struct LightningStrike {
        Animator animator;
        int x = 0; 
        int y = 0; 
        StrikeType type; 
        bool screenFlash = false;
        bool isActive = false;

        LightningStrike(Renderer& renderer) : animator(renderer), type(StrikeType::SMALL_1) {}
    };
    static const int MAX_SIMULTANEOUS_STRIKES = 3;
    LightningStrike _strikes[MAX_SIMULTANEOUS_STRIKES];
    unsigned long _lastStrikeTriggerTime = 0;
    static const unsigned long MIN_TIME_BETWEEN_STRIKES_MS = 300;
    unsigned long _strikeCountLast10s = 0;
    unsigned long _strikeCountLastMinute = 0;
    unsigned long _last10sBoundary = 0;
    unsigned long _lastMinuteBoundary = 0;
    static const int MAX_STRIKES_PER_10S = 5;
    static const int MAX_STRIKES_PER_MINUTE = 8;
    unsigned long _fullscreenStrikeCountLastMinute = 0;
    unsigned long _lastMinuteBoundaryFullscreen = 0;
    static const int MAX_FULLSCREEN_STRIKES_PER_MINUTE = 2;
    static const unsigned long STRIKE_ANIM_FRAME_DURATION_MS = 80;

    void triggerLightning(unsigned long currentTime);
    void updateLightningStrikes();
    bool drawLightningStrikes(); 
    bool isFlashing() const; 

    // Asset helper methods
    const GraphicAssetData* getStrike1Asset() const;
    const GraphicAssetData* getStrike2Asset() const;
    const GraphicAssetData* getStrike3Asset() const;
};

#endif // STORM_WEATHER_EFFECT_H