#include "PeriodicTaskManager.h"
#include "GameStats.h"
#include "character/CharacterManager.h"
#include "SerialForwarder.h"
#include "Helper/EffectsManager.h"
#include "Helper/FastRNG.h"
#include <algorithm> 
#include "../System/GameContext.h" // <<< NEW INCLUDE

PeriodicTaskManager::PeriodicTaskManager(GameContext& context) : // Takes GameContext
    _context(context) // Store context reference
{
    debugPrint(DebugFeature::TASK,"PeriodicTaskManager Initialized with GameContext.");
}

void PeriodicTaskManager::init() {
    unsigned long currentTime = millis();
    _lastMinuteCheckTime = currentTime;
    _lastSicknessCheckTime = currentTime;
    _lastStatAccumulationTime = currentTime;
    _lastAutoSaveTime = currentTime;
    debugPrint(DebugFeature::TASK,"PeriodicTaskManager: Timers initialized (reset to current millis).");
}

void PeriodicTaskManager::update(unsigned long currentTime, unsigned long lastActivityTime) {
    if (!_context.gameStats || !_context.characterManager) { // Access via context
        debugPrint(DebugFeature::TASK,"PeriodicTaskManager Error: GameStats or CharacterManager (via context) is null!");
        return;
    }
    GameStats* gameStats = _context.gameStats;
    CharacterManager* characterManager = _context.characterManager;


    unsigned long elapsedMin = currentTime - _lastMinuteCheckTime;
    if (elapsedMin >= ONE_MINUTE_MILLIS) {
        unsigned long minutesPassed = elapsedMin / ONE_MINUTE_MILLIS;
        _lastMinuteCheckTime += minutesPassed * ONE_MINUTE_MILLIS;

        // Cast to signed long to safely handle minor frame desync wrap-arounds
        if ((long)(currentTime - lastActivityTime) < (long)((minutesPassed + 1) * ONE_MINUTE_MILLIS)) { 
            gameStats->playingTimeMinutes += minutesPassed;
            debugPrintf(DebugFeature::TASK,"PeriodicTask: playingTimeMinutes updated by %lu to %u\r\n", minutesPassed, gameStats->playingTimeMinutes);
        }
    }

    unsigned long elapsedAccum = currentTime - _lastStatAccumulationTime;
    if (elapsedAccum >= STAT_ACCUMULATION_INTERVAL_MS) {
        unsigned long deltaMinutes = elapsedAccum / STAT_ACCUMULATION_INTERVAL_MS;
        _lastStatAccumulationTime += deltaMinutes * STAT_ACCUMULATION_INTERVAL_MS;

        if (deltaMinutes > 0) {
            bool statsUpdated = gameStats->updateAccumulatedStats(currentTime, deltaMinutes);
            if (statsUpdated) {
                gameStats->markDirty(); // markDirty instead of immediate save
                debugPrint(DebugFeature::TASK,"PeriodicTask: Stats updated and marked dirty.");
            }
        }
    }

    if (currentTime - _lastAutoSaveTime >= AUTO_SAVE_INTERVAL_MS) {
        _lastAutoSaveTime = currentTime;
        if (gameStats->isDirty()) {
            gameStats->save();
            debugPrint(DebugFeature::TASK,"PeriodicTask: Deferred auto-save performed.");
        }
    }

    if (currentTime - _lastSicknessCheckTime >= SICKNESS_CHECK_INTERVAL_MS) {
        _lastSicknessCheckTime = currentTime;
        
        bool sicknessCleared = gameStats->updateSickness(currentTime);
        if (sicknessCleared) {
            debugPrint(DebugFeature::TASK,"PeriodicTask: Sickness duration ended.");
            gameStats->save(); 
        }
        if (!gameStats->isSick()) {
            checkAndApplySickness(currentTime); 
        }
    }

    // --- Shooting Star Automation ---
    unsigned long activeRuntime = gameStats->getActiveRuntimeMs();
    float timeOfDay = (float)(activeRuntime % GAME_DAY_DURATION_MS) / (float)GAME_DAY_DURATION_MS;
    uint32_t currentDay = gameStats->getInGameDays();

    if (currentDay != _lastShootingStarDay) {
        _lastShootingStarDay = currentDay;
        _shootingStarFiredToday = false;
        
        // Determine the target day of the week for a shooting star once per day
        uint32_t weeklySeed = gameStats->backgroundSeed + ((currentDay / 7) * 777);
        FastRNG localRng(weeklySeed); 
        _targetDayOfWeek = localRng.next(0, 7);
    }

    // Check if it's night time (before dawn or after dusk)
    if (!_shootingStarFiredToday && (timeOfDay < 0.2f || timeOfDay > 0.8f)) {
        if (_context.rng.next(100) < 15) { // 15% daily probability
            if (_context.effectsManager && _context.effectsManager->triggerShootingStar()) {
                _shootingStarFiredToday = true;
                debugPrint(DebugFeature::TASK, "PeriodicTask: Shooting star triggered!");
            }
        } else {
            _shootingStarFiredToday = true; // Roll failed for today
        }
    }
}

void PeriodicTaskManager::checkAndApplySickness(unsigned long currentTime) {
    if (!_context.gameStats || !_context.characterManager || _context.gameStats->isSick()) { // Access via context
        return;
    }
    GameStats* gameStats = _context.gameStats;
    CharacterManager* characterManager = _context.characterManager;

    int baseChance = 2; 
    int probability = baseChance;

    if (gameStats->health < 50) probability += 10;
    if (gameStats->health < 20) probability += 15;
    if (gameStats->getModifiedDirty() > 70) probability += 15;
    if (gameStats->getModifiedHappiness() < 30) probability += 10;
    if (gameStats->getModifiedFatigue() > 80) probability += 10;

    switch (gameStats->currentWeather) {
        case WeatherType::RAINY:       probability += 3; break;
        case WeatherType::HEAVY_RAIN:  probability += 8; break;
        case WeatherType::STORM:       probability += 15; break;
        default: break;
    }
    probability = std::min(75, probability); 

    if (_context.rng.next(100) < (uint32_t)probability) {
        const auto& availableSicknesses = _context.characterManager->getAvailableSicknesses();
        if (availableSicknesses.empty()) {
            debugPrint(DebugFeature::TASK,"PeriodicTask Sickness Check: No sicknesses available for current level.");
            return;
        }
        Sickness newSickness = availableSicknesses[_context.rng.next(availableSicknesses.size())];
        unsigned long durationHours = _context.rng.next(1, 9); 
        unsigned long durationMillis = durationHours * 60 * 60 * 1000UL;

        gameStats->setSickness(newSickness, durationMillis);
        gameStats->save(); 
        debugPrintf(DebugFeature::TASK,"PeriodicTask: !!! Became Sick: %s (%d) for %lu hours !!!\r\n", gameStats->getSicknessString(), (int)newSickness, durationHours);
    }
}