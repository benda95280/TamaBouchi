#include "Scenes/SceneMain/Weather/WeatherManager.h"
#include "GlobalMappings.h"
#include "GameStats.h"
#include "DebugUtils.h"
#include "Scenes/SceneMain/Weather/WeatherTypes.h"
#include "SerialForwarder.h"
#include <algorithm>
#include <cmath>
#include <U8g2lib.h>
#include "Scenes/SceneMain/Weather/Effects/BirdManager.h"
#include "System/GameContext.h"


static bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (tolower(a[i]) != tolower(b[i])) return false;
    }
    return true;
}

static const WeatherInfo weatherDefinitions[] = {
    {WeatherType::NONE,        60, 5 * 60000, 15 * 60000},
    {WeatherType::SUNNY,       15, 3 * 60000, 10 * 60000},
    {WeatherType::CLOUDY,      15, 4 * 60000, 12 * 60000},
    {WeatherType::RAINY,       10, 2 * 60000, 6 * 60000},
    {WeatherType::HEAVY_RAIN,   5, 2 * 60000, 5 * 60000},
    {WeatherType::SNOWY,       10, 3 * 60000, 8 * 60000},
    {WeatherType::HEAVY_SNOW,   5, 2 * 60000, 6 * 60000},
    {WeatherType::STORM,        5, 2 * 60000, 5 * 60000},
    {WeatherType::RAINBOW,      5, 1 * 60000, 2 * 60000}
};
static const size_t weatherDefinitionCount = sizeof(weatherDefinitions) / sizeof(weatherDefinitions[0]);

WeatherManager::WeatherManager(GameContext& context) :
    _context(context),
    _noneEffect(context),
    _sunnyEffect(context),
    _cloudyEffect(context),
    _precipitationEffect(context, PrecipitationEffect::getConfigForType(WeatherType::RAINY)),
    _rainbowEffect(context),
    _stormEffect(context),
    _windyEffect(context),
    _fogEffect(context),
    _auroraEffect(context),
    _birdManager(),
    _rainIntensityState(RainIntensityState::NONE),
    _actualWindFactor(0.0f),
    _startWindFactor(0.0f),
    _targetWindFactor(0.0f),
    _windChangeStartTime(0),
    _nextWindTargetTime(0),
    _currentWeatherStartTime(0),
    _currentWeatherDuration(0),
    _defaultFont(FONT_MEDIUM)
{
    if (_context.renderer) {
        _birdManager.init(*_context.renderer, &_context.rng);
    }
}

void WeatherManager::clearEffects() {
    debugPrint(DebugFeature::WEATHER, "Clearing all weather effects for emergency cleanup");

    _birdManager.clearAllBirds();

    _activeEffectCount = 0;

    _actualWindFactor = 0.0f;
    _targetWindFactor = 0.0f;

    debugPrint(DebugFeature::WEATHER, "Weather effects cleared");
}

WeatherManager::~WeatherManager() {
    debugPrint(DebugFeature::WEATHER, "WeatherManager destructed.");
}

void WeatherManager::updateWeatherComposition(WeatherType primaryType) {
    _activeEffectCount = 0;
    debugPrintf(DebugFeature::WEATHER, "Updating weather composition. Primary: %s\r\n", weatherTypeToString(primaryType));

    auto addEffect = [&](WeatherEffectBase* effect) {
        if (_activeEffectCount < _activeEffectPtrs.size()) {
            effect->reset();
            _activeEffectPtrs[_activeEffectCount++] = effect;
        }
    };

    switch (primaryType) {
        case WeatherType::SUNNY:
            addEffect(&_sunnyEffect); break;
        case WeatherType::CLOUDY:
            addEffect(&_cloudyEffect); break;
        case WeatherType::RAINY:
        case WeatherType::HEAVY_RAIN:
        case WeatherType::SNOWY:
        case WeatherType::HEAVY_SNOW:
            _precipitationEffect.configure(primaryType);
            addEffect(&_precipitationEffect);
            break;
        case WeatherType::RAINBOW:
            addEffect(&_rainbowEffect); break;
        case WeatherType::NONE:
        default:
            addEffect(&_noneEffect); break;
    }

    if (primaryType == WeatherType::STORM) {
        debugPrint(DebugFeature::WEATHER, "  Storm detected: adding HeavyRain, Windy, and Storm(Lightning) effects.");
        _precipitationEffect.configure(WeatherType::HEAVY_RAIN);
        addEffect(&_precipitationEffect);
        addEffect(&_windyEffect);
        addEffect(&_stormEffect);
    }

    bool hasWind = false;
    if (primaryType != WeatherType::STORM) {
        if (primaryType != WeatherType::RAINBOW && primaryType != WeatherType::SUNNY && primaryType != WeatherType::AURORA) {
            if (_context.rng.next(100) < 35) {
                hasWind = true;
            }
        }
    }
    if (hasWind) {
        debugPrint(DebugFeature::WEATHER, "  Adding secondary WIND effect to composition.");
        addEffect(&_windyEffect);
    }

    if (primaryType == WeatherType::CLOUDY || primaryType == WeatherType::RAINY) {
        if (_context.rng.next(100) < 20) {
            debugPrint(DebugFeature::WEATHER, "  Adding secondary FOG effect to composition.");
            addEffect(&_fogEffect);
        }
    }

    if (primaryType == WeatherType::NONE && fabsf(_actualWindFactor) < 0.6f) {
        if (_context.rng.next(100) < 5) {
             debugPrint(DebugFeature::WEATHER, "  Adding secondary AURORA effect to composition.");
            addEffect(&_auroraEffect);
        }
    }

    unsigned long currentTime = millis();
    for(uint8_t i = 0; i < _activeEffectCount; ++i) {
        auto* effect = _activeEffectPtrs[i];
        effect->init(currentTime);
        effect->setWindFactor(_actualWindFactor);
        effect->setIntensityState(_rainIntensityState);
        effect->setParticleDensity(_currentParticleDensity);
    }

    bool birdsActive = (primaryType != WeatherType::STORM && primaryType != WeatherType::HEAVY_RAIN && primaryType != WeatherType::HEAVY_SNOW) && (fabsf(_actualWindFactor) <= 0.9f);
    if (!birdsActive) {
        char reason[64] = "";
        if (primaryType == WeatherType::STORM || primaryType == WeatherType::HEAVY_RAIN || primaryType == WeatherType::HEAVY_SNOW) {
                strcat(reason, "Harsh weather; ");
        }
        if (fabsf(_actualWindFactor) > 0.9f) {
                strcat(reason, "Strong wind; ");
        }
        _birdManager.setActive(birdsActive, reason);
    } else {
        _birdManager.setActive(birdsActive);
    }
}


void WeatherManager::init() {
    if (!_context.gameStats) {
        debugPrint(DebugFeature::WEATHER, "ERROR: WeatherManager init failed - GameStats (via context) is null.");
        return;
    }
    unsigned long currentTime = millis();
    _lastStatImpactTime = currentTime;
    _nextWindTargetTime = currentTime + _context.rng.next(WIND_TARGET_INTERVAL_MS/2, WIND_TARGET_INTERVAL_MS);

    _birdManager.init(currentTime);

    if ((uint8_t)_context.gameStats->currentWeather >= (uint8_t)WeatherType::UNKNOWN ) {
        _context.gameStats->currentWeather = WeatherType::NONE;
        _context.gameStats->nextWeatherChangeTime = 0;
    }

    if (_context.gameStats->nextWeatherChangeTime == 0 || _context.gameStats->nextWeatherChangeTime <= currentTime) {
        debugPrint(DebugFeature::WEATHER, "WeatherManager: Initializing first/next weather state.");
        selectNextWeather(currentTime);
    } else {
        unsigned long minDuration = 0, maxDuration = 0;
        for (size_t i = 0; i < weatherDefinitionCount; ++i) {
            if (weatherDefinitions[i].type == _context.gameStats->currentWeather) {
                minDuration = weatherDefinitions[i].minDurationMs;
                maxDuration = weatherDefinitions[i].maxDurationMs;
                break;
            }
        }
        unsigned long estimatedTotalDuration = (minDuration + maxDuration) / 2;
        if (estimatedTotalDuration == 0) estimatedTotalDuration = 5 * 60000;
        _currentWeatherDuration = estimatedTotalDuration;
        _currentWeatherStartTime = _context.gameStats->nextWeatherChangeTime - estimatedTotalDuration;
        if (_currentWeatherStartTime > currentTime) _currentWeatherStartTime = currentTime;

        updateParticleDensity(currentTime);
        updateWeatherState(currentTime);
        updateWeatherComposition(_context.gameStats->currentWeather);

        debugPrintf(DebugFeature::WEATHER, "WeatherManager: Loaded weather %d, Est Start: %lu, End: %lu, Est Dur: %lu\r\n", (int)_context.gameStats->currentWeather, _currentWeatherStartTime, _context.gameStats->nextWeatherChangeTime, _currentWeatherDuration);
    }

     if (_context.gameStats->currentWeather == WeatherType::STORM) {
         _actualWindFactor = (_context.rng.next(0,2) == 0 ? 1.0f : -1.0f) * ((float)_context.rng.next((int)(STORM_WIND_FACTOR_MIN * 10), 18) / 10.0f);
         _targetWindFactor = _actualWindFactor;
         _startWindFactor = _actualWindFactor;
         _windChangeStartTime = currentTime;
         for(uint8_t i = 0; i < _activeEffectCount; ++i) { _activeEffectPtrs[i]->setWindFactor(_actualWindFactor); }
         _birdManager.setWindFactor(_actualWindFactor);
         debugPrintf(DebugFeature::WEATHER, "WeatherManager: Initial storm wind factor: %.1f\r\n", _actualWindFactor);
     } else {
         _actualWindFactor = 0.0f;
         _targetWindFactor = 0.0f;
         _startWindFactor = 0.0f;
         for(uint8_t i = 0; i < _activeEffectCount; ++i) { _activeEffectPtrs[i]->setWindFactor(_actualWindFactor); }
         _birdManager.setWindFactor(_actualWindFactor);
     }
     debugPrintf(DebugFeature::WEATHER, "WeatherManager Initialized. Current weather: %d, Next change at: %lu\r\n", (int)_context.gameStats->currentWeather, _context.gameStats->nextWeatherChangeTime);
}

void WeatherManager::update(unsigned long currentTime) {
    if (!_context.gameStats) return;

    if (currentTime >= _context.gameStats->nextWeatherChangeTime) {
        selectNextWeather(currentTime);
    }

    updateWeatherState(currentTime);
    updateWind(currentTime);
    updateParticleDensity(currentTime);

    for(uint8_t i = 0; i < _activeEffectCount; ++i) {
        auto* effect = _activeEffectPtrs[i];
        effect->setWindFactor(_actualWindFactor);
        effect->setIntensityState(_rainIntensityState);
        effect->setParticleDensity(_currentParticleDensity);
        effect->update(currentTime);
    }
    
    _birdManager.setWindFactor(_actualWindFactor);
    if (fabsf(_actualWindFactor) > 0.9f) {
        _birdManager.setActive(false, "Strong wind in update");
    }
    _birdManager.update(currentTime);
}

void WeatherManager::drawBackground(bool allowDrawing) {
    if (!allowDrawing || !_context.gameStats) return;

    for(uint8_t i = 0; i < _activeEffectCount; ++i) {
        _activeEffectPtrs[i]->drawBackground();
    }
}

void WeatherManager::drawForeground(bool allowDrawing) {
    if (!allowDrawing || !_context.gameStats) return;

    for(uint8_t i = 0; i < _activeEffectCount; ++i) {
        _activeEffectPtrs[i]->drawForeground();
    }
    _birdManager.draw();
}

RainIntensityState WeatherManager::getRainIntensityState() const { return _rainIntensityState; }
float WeatherManager::getActualWindFactor() const { return _actualWindFactor; }
uint8_t WeatherManager::getIntensityAdjustedDensity() const {
    uint8_t d = _currentParticleDensity;
    if (_rainIntensityState == RainIntensityState::STARTING || _rainIntensityState == RainIntensityState::ENDING) d /= 2;
    if (_currentParticleDensity > 0 && d == 0 && (_rainIntensityState == RainIntensityState::STARTING || _rainIntensityState == RainIntensityState::ENDING)) d = 1;
    return d;
}

void WeatherManager::updateWeatherState(unsigned long currentTime) {
    if (!_context.gameStats) return;
    WeatherType t = _context.gameStats->currentWeather;

    if(t != WeatherType::RAINY && t != WeatherType::HEAVY_RAIN && t != WeatherType::STORM && t != WeatherType::SNOWY && t != WeatherType::HEAVY_SNOW && t != WeatherType::SUNNY) {
        _rainIntensityState = RainIntensityState::NONE;
        _isFadingOut = false;
        return;
    }
    if (_currentWeatherDuration == 0) {
        _rainIntensityState = RainIntensityState::PEAK;
        _isFadingOut = false;
        return;
    }

    // FIX: Enforce signed arithmetic to prevent unsigned underflow from destroying fade-out states
    long timeUntilChange = (long)_context.gameStats->nextWeatherChangeTime - (long)currentTime;
    RainIntensityState previousState = _rainIntensityState;

    if (timeUntilChange <= (long)FADEOUT_DURATION_MS) {
        _rainIntensityState = RainIntensityState::ENDING;
    } else if (currentTime - _currentWeatherStartTime < (unsigned long)FADEOUT_DURATION_MS) {
        _rainIntensityState = RainIntensityState::STARTING;
    } else {
        _rainIntensityState = RainIntensityState::PEAK;
    }

    if (_rainIntensityState == RainIntensityState::ENDING && previousState != RainIntensityState::ENDING) {
        _pendingNextWeatherType = peekNextWeatherType();

        bool currentHasParticles = (t == WeatherType::RAINY || t == WeatherType::HEAVY_RAIN || t == WeatherType::STORM || t == WeatherType::SNOWY || t == WeatherType::HEAVY_SNOW);
        bool nextHasParticles = (_pendingNextWeatherType == WeatherType::RAINY || _pendingNextWeatherType == WeatherType::HEAVY_RAIN || _pendingNextWeatherType == WeatherType::STORM || _pendingNextWeatherType == WeatherType::SNOWY || _pendingNextWeatherType == WeatherType::HEAVY_SNOW);

        bool currentIsSunny = (t == WeatherType::SUNNY);
        bool nextIsSunny = (_pendingNextWeatherType == WeatherType::SUNNY);

        if ((currentHasParticles && !nextHasParticles) || (currentIsSunny && !nextIsSunny)) {
            _isFadingOut = true;
            for(uint8_t i = 0; i < _activeEffectCount; ++i) {
                _activeEffectPtrs[i]->startFadeOut(FADEOUT_DURATION_MS);
            }
            debugPrintf(DebugFeature::WEATHER, "Fade-out initiated for %s. Next weather: %s\r\n", weatherTypeToString(t), weatherTypeToString(_pendingNextWeatherType));
        } else {
            _isFadingOut = false;
        }
    } else if (_rainIntensityState != RainIntensityState::ENDING) {
        _isFadingOut = false;
    }
}

void WeatherManager::updateWind(unsigned long currentTime) {
    if (currentTime >= _nextWindTargetTime) {
        float prevTarget = _targetWindFactor;
        _startWindFactor = _actualWindFactor;
        _targetWindFactor = (float)_context.rng.next(-20, 21) / 10.0f;
        _windChangeStartTime = currentTime;
        _nextWindTargetTime = currentTime + _context.rng.next(WIND_TARGET_INTERVAL_MS / 2, WIND_TARGET_INTERVAL_MS);
        if (fabsf(prevTarget - _targetWindFactor) > 0.05f) debugPrintf(DebugFeature::WEATHER, "Wind: New target %.1f\r\n", _targetWindFactor);
    }

    if (fabsf(_actualWindFactor - _targetWindFactor) > 0.01f) {
        unsigned long timeSinceTransitionStart = currentTime - _windChangeStartTime;
        float progress = (float)timeSinceTransitionStart / (float)WIND_TRANSITION_DURATION_MS;
        progress = std::min(1.0f, std::max(0.0f, progress));

        _actualWindFactor = _startWindFactor + (_targetWindFactor - _startWindFactor) * progress;

        if (progress >= 1.0f) {
            _actualWindFactor = _targetWindFactor;
            if (fabsf(_startWindFactor - _targetWindFactor) >= 0.05f) debugPrintf(DebugFeature::WEATHER, "Wind: Reached target %.1f\r\n", _targetWindFactor);
        }
    }
}

void WeatherManager::updateParticleDensity(unsigned long currentTime) {
    WeatherType t = _context.gameStats->currentWeather;

    uint8_t baseDensity = 0;
    if (t == WeatherType::RAINY || t == WeatherType::HEAVY_RAIN || t == WeatherType::STORM || t == WeatherType::SNOWY || t == WeatherType::HEAVY_SNOW) {
        baseDensity = PrecipitationEffect::getConfigForType(t).maxParticles;
    }

    if (_isFadingOut) {
        long timeUntilEnd = _context.gameStats->nextWeatherChangeTime - currentTime;
        timeUntilEnd = std::max(0L, timeUntilEnd);
        float fadeProgress = 1.0f - ((float)timeUntilEnd / (float)FADEOUT_DURATION_MS);
        fadeProgress = std::min(1.0f, std::max(0.0f, fadeProgress));

        _currentParticleDensity = static_cast<uint8_t>(roundf((float)baseDensity * (1.0f - fadeProgress)));
    } else {
        _currentParticleDensity = baseDensity;
    }
}

void WeatherManager::selectNextWeather(unsigned long currentTime) {
    if (!_context.gameStats) return;
    WeatherType previousWeather = _context.gameStats->currentWeather;

    _pendingNextWeatherType = peekNextWeatherType();

    if ((previousWeather == WeatherType::STORM && _pendingNextWeatherType == WeatherType::RAINBOW) ||
        (previousWeather == WeatherType::RAINBOW && _pendingNextWeatherType == WeatherType::STORM)) {
        _pendingNextWeatherType = WeatherType::RAINY;
        debugPrint(DebugFeature::WEATHER, "WeatherManager: Transition Storm/Rainbow -> RAINY");
    }
    
    if ((previousWeather == WeatherType::RAINY || previousWeather == WeatherType::HEAVY_RAIN) && _pendingNextWeatherType == WeatherType::SUNNY) {
        if (_context.rng.next(100) < 15) {
            _pendingNextWeatherType = WeatherType::RAINBOW;
            debugPrint(DebugFeature::WEATHER, "WeatherManager: Transition Rain -> RAINBOW (post-rain chance)");
        }
    }


    unsigned long minDur = 5 * 60000, maxDur = 15 * 60000;
    for (size_t i = 0; i < weatherDefinitionCount; ++i) {
        if (weatherDefinitions[i].type == _pendingNextWeatherType) {
            minDur = weatherDefinitions[i].minDurationMs; maxDur = weatherDefinitions[i].maxDurationMs; break;
        }
    }
    unsigned long duration = _context.rng.next(minDur, maxDur + 1);
    unsigned long nextChange = currentTime + duration;
    _context.gameStats->setWeather(_pendingNextWeatherType, nextChange);
    _currentWeatherStartTime = currentTime;
    _currentWeatherDuration = duration;

    _windChangeStartTime = currentTime;
    _startWindFactor = _actualWindFactor;
    if (_pendingNextWeatherType == WeatherType::STORM) {
        _targetWindFactor = (_context.rng.next(0,2) == 0 ? 1.0f : -1.0f) * ((float)_context.rng.next((int)(STORM_WIND_FACTOR_MIN * 10), 18) / 10.0f);
        if (fabsf(_targetWindFactor) < STORM_WIND_FACTOR_MIN) {
            _targetWindFactor = (_targetWindFactor > 0) ? STORM_WIND_FACTOR_MIN : -STORM_WIND_FACTOR_MIN;
        }
    } else if (previousWeather == WeatherType::STORM) {
        _targetWindFactor = 0.0f;
    } else {
        _targetWindFactor = (float)_context.rng.next(-8, 9) / 10.0f;
    }
    debugPrintf(DebugFeature::WEATHER, "Wind target set to %.2f on weather change.\r\n", _targetWindFactor);

    updateWeatherComposition(_pendingNextWeatherType);

    debugPrintf(DebugFeature::WEATHER, "WeatherManager: Weather changed to %s (%d). Duration: %lu ms. Next change at: %lu\r\n", weatherTypeToString(_pendingNextWeatherType), (int)_pendingNextWeatherType, duration, nextChange);
}

WeatherType WeatherManager::peekNextWeatherType() const {
    uint16_t totalChance = 0;
    for (size_t i = 0; i < weatherDefinitionCount; ++i) totalChance += weatherDefinitions[i].chance;
    if (totalChance == 0) return WeatherType::NONE;

    uint16_t randomPick = _context.rng.next(0, totalChance);
    for (size_t i = 0; i < weatherDefinitionCount; ++i) {
        if (randomPick < weatherDefinitions[i].chance) {
            return weatherDefinitions[i].type;
        }
        randomPick -= weatherDefinitions[i].chance;
    }
    return WeatherType::NONE;
}


void WeatherManager::forceWeather(WeatherType type, unsigned long durationMs) {
    if (!_context.gameStats) return;
    unsigned long currentTime = millis();
    unsigned long nextChange = currentTime + durationMs;
    _context.gameStats->setWeather(type, nextChange);
    _currentWeatherStartTime = currentTime;
    _currentWeatherDuration = durationMs;

    updateWeatherComposition(type);

    debugPrintf(DebugFeature::WEATHER, "WeatherManager: Weather FORCED to %s (%d). Duration: %lu ms. Next change at: %lu\r\n", weatherTypeToString(type), (int)type, durationMs, nextChange);
}

void WeatherManager::forceWind(float windFactor) {
    _startWindFactor = _actualWindFactor;
    _targetWindFactor = windFactor;
    _windChangeStartTime = millis();
    _nextWindTargetTime = _windChangeStartTime + WIND_TRANSITION_DURATION_MS;
    debugPrintf(DebugFeature::WEATHER, "Wind manually forced to %.2f", windFactor);
}

void WeatherManager::forceAddSecondaryEffect(std::string_view effectName) {
    WeatherType effectTypeToAdd;
    if (iequals(effectName, "fog")) effectTypeToAdd = WeatherType::FOG;
    else if (iequals(effectName, "aurora")) effectTypeToAdd = WeatherType::AURORA;
    else if (iequals(effectName, "windy")) effectTypeToAdd = WeatherType::WINDY;
    else {
        char effectBuf[32];
        size_t copyLen = std::min(effectName.size(), sizeof(effectBuf) - 1);
        memcpy(effectBuf, effectName.data(), copyLen);
        effectBuf[copyLen] = '\0';
        debugPrintf(DebugFeature::WEATHER, "Unknown effect to add: %s\r\n", effectBuf);
        return;
    }

    bool alreadyExists = false;
    for (uint8_t i = 0; i < _activeEffectCount; ++i) {
        if (_activeEffectPtrs[i]->getType() == effectTypeToAdd) {
            alreadyExists = true;
            break;
        }
    }

    if (alreadyExists) {
        char effectBuf[32];
        size_t copyLen = std::min(effectName.size(), sizeof(effectBuf) - 1);
        memcpy(effectBuf, effectName.data(), copyLen);
        effectBuf[copyLen] = '\0';
        debugPrintf(DebugFeature::WEATHER, "Effect %s already active.\r\n", effectBuf);
        return;
    }

    WeatherEffectBase* newEffect = nullptr;
    switch (effectTypeToAdd) {
        case WeatherType::FOG:    _fogEffect.reset(); newEffect = &_fogEffect; break;
        case WeatherType::AURORA: _auroraEffect.reset(); newEffect = &_auroraEffect; break;
        case WeatherType::WINDY:  _windyEffect.reset(); newEffect = &_windyEffect; break;
        default: break;
    }

    if (newEffect) {
        char effectBuf[32];
        size_t copyLen = std::min(effectName.size(), sizeof(effectBuf) - 1);
        memcpy(effectBuf, effectName.data(), copyLen);
        effectBuf[copyLen] = '\0';
        debugPrintf(DebugFeature::WEATHER, "Forcing add of secondary effect: %s\r\n", effectBuf);
        newEffect->init(millis());
        newEffect->setWindFactor(_actualWindFactor);
        newEffect->setIntensityState(_rainIntensityState);
        newEffect->setParticleDensity(_currentParticleDensity);
        if (_activeEffectCount < _activeEffectPtrs.size()) {
            _activeEffectPtrs[_activeEffectCount++] = newEffect;
        }
    }
}

void WeatherManager::forceSpawnBirds(int count) {
    _birdManager.spawnBirdsOnDemand(count);
}


void WeatherManager::getActiveEffectsString(char* buffer, size_t size) const {
    if (!buffer || size == 0) return;
    buffer[0] = '\0';

    if (_activeEffectCount == 0) {
        strncpy(buffer, "None", size - 1);
        buffer[size - 1] = '\0';
        return;
    }

    size_t currentPos = 0;
    for (uint8_t i = 0; i < _activeEffectCount; ++i) {
        if (i > 0) {
            const char* separator = ", ";
            size_t sepLen = strlen(separator);
            if (currentPos + sepLen < size) {
                strcat(buffer + currentPos, separator);
                currentPos += sepLen;
            } else break;
        }
        
        const char* name = weatherTypeToString(_activeEffectPtrs[i]->getType());
        size_t nameLen = strlen(name);
        if (currentPos + nameLen < size) {
            strcat(buffer + currentPos, name);
            currentPos += nameLen;
        } else break;
    }
}

const char* WeatherManager::weatherTypeToString(WeatherType type) {
    switch (type) {
        case WeatherType::NONE: return loc(StringKey::WEATHER_NONE);
        case WeatherType::SUNNY: return loc(StringKey::WEATHER_SUNNY);
        case WeatherType::CLOUDY: return loc(StringKey::WEATHER_CLOUDY);
        case WeatherType::RAINY: return loc(StringKey::WEATHER_RAINY);
        case WeatherType::HEAVY_RAIN: return loc(StringKey::WEATHER_HEAVY_RAIN);
        case WeatherType::SNOWY: return loc(StringKey::WEATHER_SNOWY);
        case WeatherType::HEAVY_SNOW: return loc(StringKey::WEATHER_HEAVY_SNOW);
        case WeatherType::STORM: return loc(StringKey::WEATHER_STORM);
        case WeatherType::RAINBOW: return loc(StringKey::WEATHER_RAINBOW);
        case WeatherType::WINDY: return loc(StringKey::WEATHER_WINDY);
        case WeatherType::FOG: return loc(StringKey::WEATHER_FOG);
        case WeatherType::AURORA: return loc(StringKey::WEATHER_AURORA);
        default: return loc(StringKey::WEATHER_UNKNOWN);
    }
}

const char* WeatherManager::rainStateToString(RainIntensityState state) {
     switch (state) {
        case RainIntensityState::NONE: return "None";
        case RainIntensityState::STARTING: return "Starting";
        case RainIntensityState::PEAK: return "Peak";
        case RainIntensityState::ENDING: return "Ending";
        default: return "Unknown";
     }
}