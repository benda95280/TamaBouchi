#include "StormWeatherEffect.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "GlobalMappings.h"
#include "Renderer.h"
#include "Helper/AssetDrawer.h"
#include "Helper/DrawColorGuard.h"
#include "Helper/GeneratedAssets.h"
#include "System/SystemCleanup.h" 


StormWeatherEffect::StormWeatherEffect(GameContext &context)
    : WeatherEffectBase(context)
{
    debugPrint(DebugFeature::WEATHER, "StormWeatherEffect created (Lightning-only)");
}

void StormWeatherEffect::init(unsigned long currentTime)
{
    for (int i = 0; i < MAX_SIMULTANEOUS_STRIKES; ++i) {
        _strikes[i].isActive = false;
    }
    _lastStrikeTriggerTime = currentTime;
    _strikeCountLast10s = 0;
    _strikeCountLastMinute = 0;
    _fullscreenStrikeCountLastMinute = 0;
    _last10sBoundary = currentTime;
    _lastMinuteBoundary = currentTime;
    _lastMinuteBoundaryFullscreen = currentTime;
    debugPrint(DebugFeature::WEATHER, "StormWeatherEffect (Lightning-only) init");
}

void StormWeatherEffect::update(unsigned long currentTime)
{
    updateLightningStrikes(currentTime);

    // Check rate limiting timers
    if (currentTime - _last10sBoundary >= 10000)
    {
        _strikeCountLast10s = 0;
        _last10sBoundary = currentTime;
    }
    if (currentTime - _lastMinuteBoundary >= ONE_MINUTE_MS)
    {
        _strikeCountLastMinute = 0;
        _lastMinuteBoundary = currentTime;
    }
    if (currentTime - _lastMinuteBoundaryFullscreen >= ONE_MINUTE_MS)
    {
        _fullscreenStrikeCountLastMinute = 0;
        _lastMinuteBoundaryFullscreen = currentTime;
    }

    // Check if we should trigger a new strike
    int activeCount = 0;
    for (int i = 0; i < MAX_SIMULTANEOUS_STRIKES; ++i) {
        if (_strikes[i].isActive) activeCount++;
    }

    if (activeCount < MAX_SIMULTANEOUS_STRIKES &&
        currentTime - _lastStrikeTriggerTime > MIN_TIME_BETWEEN_STRIKES_MS &&
        _strikeCountLast10s < MAX_STRIKES_PER_10S &&
        _strikeCountLastMinute < MAX_STRIKES_PER_MINUTE)
    {
        // NEW: Prevent lightning spawn if system memory is critically low
        static unsigned long lastHeapCheck = 0;
        static bool isHeapLow = false;
        
        if (currentTime - lastHeapCheck > ONE_SECOND_MS) { // Only query heap once per second
            isHeapLow = (ESP.getFreeHeap() < SystemCleanup::HEAP_WARNING_THRESHOLD);
            lastHeapCheck = currentTime;
        }
        
        if (isHeapLow) {
             static unsigned long lastLowMemPrint = 0;
             if (currentTime - lastLowMemPrint > 5000) {
                 debugPrint(DebugFeature::WEATHER, "Storm: Low heap, skipping lightning strike.");
                 lastLowMemPrint = currentTime;
             }
             return;
        }

        if (_context.rng.next(100) < 15) // Chance to trigger a strike burst
        {
            triggerLightning(currentTime);
        }
    }
}

void StormWeatherEffect::triggerLightning(unsigned long currentTime)
{
    if (!_context.renderer)
        return;
    Renderer &renderer = *_context.renderer;

    int strikesToCreate = 1;
    if (_context.rng.next(100) < 20)
        strikesToCreate = _context.rng.next(2, 4);
    bool createdFullscreenThisBurst = false;

    for (int k = 0; k < strikesToCreate; ++k)
    {
        int slot = -1;
        for (int i = 0; i < MAX_SIMULTANEOUS_STRIKES; ++i) {
            if (!_strikes[i].isActive) {
                slot = i;
                break;
            }
        }

        if (slot == -1 ||
            _strikeCountLast10s >= MAX_STRIKES_PER_10S ||
            _strikeCountLastMinute >= MAX_STRIKES_PER_MINUTE)
            break;

        LightningStrike& newStrike = _strikes[slot];
        const GraphicAssetData* asset = nullptr;
        
        int choice = _context.rng.next(100);
        bool tryFullscreen = (choice < 10) && !createdFullscreenThisBurst && (_fullscreenStrikeCountLastMinute < MAX_FULLSCREEN_STRIKES_PER_MINUTE);

        if (tryFullscreen)
        {
            newStrike.type = StrikeType::FULLSCREEN;
            asset = getStrike3Asset();
            newStrike.x = 0;
            newStrike.y = 0;
            newStrike.screenFlash = true;
            _fullscreenStrikeCountLastMinute++;
            createdFullscreenThisBurst = true;
            debugPrint(DebugFeature::WEATHER, "Storm: Triggering Fullscreen Strike");
        }
        else
        {
            choice = _context.rng.next(2);
            if (choice == 0)
            {
                newStrike.type = StrikeType::SMALL_1;
                asset = getStrike1Asset();
            }
            else
            {
                newStrike.type = StrikeType::SMALL_2;
                asset = getStrike2Asset();
            }
            if (!asset || asset->frameCount <= 0 || asset->frameDurationMs == 0) {
                continue;
            }
            const int maxX = renderer.getWidth() - asset->width;
            newStrike.x = (maxX > 0) ? _context.rng.next(0, maxX) : 0;
            newStrike.y = 0;
            newStrike.screenFlash = (_context.rng.next(100) < 15);
        }
        
        newStrike.asset = asset;
        newStrike.currentFrame = 0;
        newStrike.lastFrameTime = currentTime;
        newStrike.isActive = (asset && asset->frameCount > 0 && asset->frameDurationMs > 0);

        _strikeCountLast10s++;
        _strikeCountLastMinute++;
        _lastStrikeTriggerTime = currentTime;
        debugPrintf(DebugFeature::WEATHER, "Storm: ⚡ Lightning Strike %d/%d! (Type %d, Flash: %s, Slot: %d)\r\n", k + 1, strikesToCreate, static_cast<int>(newStrike.type), newStrike.screenFlash ? "Yes" : "No", slot);
    }
}

void StormWeatherEffect::updateLightningStrikes(unsigned long currentTime)
{
    for (int i = 0; i < MAX_SIMULTANEOUS_STRIKES; ++i) {
        LightningStrike& strike = _strikes[i];
        if (!strike.isActive) continue;
        if (!strike.asset || strike.asset->frameDurationMs == 0 || strike.asset->frameCount <= 0) {
            strike.isActive = false;
            continue;
        }
        if (currentTime - strike.lastFrameTime >= strike.asset->frameDurationMs) {
            strike.lastFrameTime = currentTime;
            strike.currentFrame++;
            if (strike.currentFrame >= strike.asset->frameCount) {
                strike.isActive = false;
            }
        }
    }
}

bool StormWeatherEffect::drawLightningStrikes()
{
    if (!_context.renderer) return false;
    bool drawn = false;
    for (int i = 0; i < MAX_SIMULTANEOUS_STRIKES; ++i) {
        if (_strikes[i].isActive && _strikes[i].asset) {
            AssetDrawer::draw(*_context.renderer, _strikes[i].x, _strikes[i].y, *_strikes[i].asset, _strikes[i].currentFrame);
            drawn = true;
        }
    }
    return drawn;
}


bool StormWeatherEffect::isFlashing() const
{
    for (int i = 0; i < MAX_SIMULTANEOUS_STRIKES; ++i) {
        if (_strikes[i].isActive && _strikes[i].screenFlash) {
            return true;
        }
    }
    return false;
}

void StormWeatherEffect::drawBackground() {}

void StormWeatherEffect::drawForeground()
{
    if (!_context.renderer || !_context.display) return;
    U8G2* u8g2 = _context.display;
    DrawColorGuard colorGuard(u8g2);
    
    if (isFlashing())
    {
        // [OPTIMIZATION] Directly invert the buffer instead of using u8g2->drawBox(XOR)
        // Process 4x 32-bit words (16 bytes) per loop iteration for maximum throughput
        uint8_t* ptr = u8g2->getBufferPtr();
        size_t bufSize = (u8g2->getDisplayWidth() * u8g2->getDisplayHeight()) / 8;
        uint32_t* ptr32 = reinterpret_cast<uint32_t*>(ptr);
        size_t words = bufSize / 4;
        size_t i = 0;
        for (; i + 3 < words; i += 4) {
            ptr32[i]     = ~ptr32[i];
            ptr32[i + 1] = ~ptr32[i + 1];
            ptr32[i + 2] = ~ptr32[i + 2];
            ptr32[i + 3] = ~ptr32[i + 3];
        }
        for (; i < words; ++i) {
            ptr32[i] = ~ptr32[i];
        }
        // Handle remaining bytes if bufSize is not divisible by 4
        for (size_t b = words * 4; b < bufSize; ++b) {
            ptr[b] = ~ptr[b];
        }
    }

    drawLightningStrikes();
}


WeatherType StormWeatherEffect::getType() const
{
    return WeatherType::STORM;
}

const GraphicAssetData* StormWeatherEffect::getStrike1Asset() const {
    return &Asset_Storm_Strike1;
}
const GraphicAssetData* StormWeatherEffect::getStrike2Asset() const {
    return &Asset_Storm_Strike2;
}
const GraphicAssetData* StormWeatherEffect::getStrike3Asset() const {
    return &Asset_Storm_Strike3;
}