#include "PeriodicTaskManager.h"
#include "GameStats.h"
#include "Character/CharacterManager.h"
#include "Helper/EffectsManager.h"
#include "GlobalMappings.h"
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


    unsigned long elapsedMin = currentTime - _lastMinuteCheckTime;
    if (elapsedMin >= ONE_MINUTE_MS) {
        unsigned long minutesPassed = elapsedMin / ONE_MINUTE_MS;
        _lastMinuteCheckTime += minutesPassed * ONE_MINUTE_MS;

        // Cast to signed long to safely handle minor frame desync wrap-arounds
        if ((long)(currentTime - lastActivityTime) < (long)((minutesPassed + 1) * ONE_MINUTE_MS)) { 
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
        }
        if (!gameStats->isSick()) {
            checkAndApplySickness();
        }
    }

    // --- Shooting Star Automation ---
    float timeOfDay = gameStats->getTimeOfDayFraction();
    uint32_t currentDay = gameStats->getInGameDays();

    if (currentDay != _lastShootingStarDay) {
        _lastShootingStarDay = currentDay;
        _shootingStarFiredToday = false;
    }

    // Check if it's night time using shared curve (consistent with sky star visibility)
    if (!_shootingStarFiredToday && GameMath::getNightDarknessFactor(timeOfDay) >= 0.5f) {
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

void PeriodicTaskManager::checkAndApplySickness() {
    if (!_context.gameStats || !_context.characterManager || _context.gameStats->isSick()) { // Access via context
        return;
    }
    GameStats* gameStats = _context.gameStats;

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
        debugPrintf(DebugFeature::TASK,"PeriodicTask: !!! Became Sick: %s (%d) for %lu hours !!!\r\n", gameStats->getSicknessString(), (int)newSickness, durationHours);
    }
}