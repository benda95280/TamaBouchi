//// --- START OF FILE: src/GameStats.cpp

#include "GameStats.h"
#include "GlobalMappings.h"
#include "SerialForwarder.h" 
#include <cmath>             
#include "character/CharacterManager.h" 
#include "DebugUtils.h"
#include "Helper/FastRNG.h"
#include <map>

extern SerialForwarder* forwardedSerial_ptr;

static inline CharacterManager* getCharacterManager() {
    return CharacterManager::getInstance();
}

const int MAX_EFFECTIVE_SLEEP_MINUTES = 8 * 60; // 8 hours in minutes

void GameStats::updateAgeBasedOnPoints() { 
    uint32_t calculatedAge = 0;
    for (int i = numAgeStages - 1; i >= 0; --i) { if (points >= ageStages[i].minPoints) { calculatedAge = ageStages[i].ageValue; break; } }
    if (age != calculatedAge) { age = calculatedAge; debugPrintf(DebugFeature::GAME_STATS, "Age updated to: %u based on points %u", age, points); }
}

void GameStats::updateGlobalLanguage() { 
    extern Language currentLanguage; currentLanguage = selectedLanguage;
}

void GameStats::checkAndApplyConsequences() {
    if (!isSleeping && fatigue >= STAT_MAX_GENERAL) {
        setIsSleeping(true);
        debugPrintf(DebugFeature::GAME_STATS, "Consequence: Fatigue reached %u, auto-sleeping character!", STAT_MAX_GENERAL);
    }
    
    if (isSleeping && fatigue == 0) {
        setIsSleeping(false); 
        debugPrint(DebugFeature::GAME_STATS, "Consequence: Fatigue reached 0, auto-waking character!");
    }
    // Future consequences can be added here, e.g.:
    // if (health == 0) { handleDeath(); }
}

void GameStats::load() { 
    Preferences prefs; 
    if (prefs.begin(PREF_STATS_NAMESPACE, true)) { 
        unsigned long now = millis();
        SaveBlob blob;
        memset(&blob, 0, sizeof(SaveBlob)); // Ensure missing fields default to 0
        size_t readLen = prefs.getBytes(PREF_KEY_SAVE_BLOB, &blob, sizeof(SaveBlob));

        if (readLen > 0 && blob.magic == 0x54414D41) {
            runningTime = (unsigned long)blob.accumulatedRunningTime;
            playingTimeMinutes = blob.playingTimeMinutes;
            weight = blob.weight;
            health = blob.health;
            happiness = blob.happiness;
            money = blob.money;
            points = blob.points;
            dirty = blob.dirty;
            fatigue = blob.fatigue;
            hunger = blob.hunger;
            poopCount = blob.poopCount;
            sickness = blob.sickness;
            sicknessEndTime = (blob.remainingSicknessMs > 0) ? (now + (unsigned long)blob.remainingSicknessMs) : 0;
            isSleeping = blob.isSleeping;
            sleepStartTime = (isSleeping && blob.elapsedSleepMs > 0) ? (now - (unsigned long)blob.elapsedSleepMs) : 0;
            selectedLanguage = blob.selectedLanguage;
            currentWeather = blob.currentWeather;
            nextWeatherChangeTime = (blob.remainingWeatherMs > 0) ? (now + blob.remainingWeatherMs) : 0;
            completedPrequelStage = blob.completedPrequelStage;
            backgroundSeed = blob.backgroundSeed;
            FlappyTuckCoins = blob.flappyCoins;
            FlappyTuckHighScore = blob.flappyHighScore;
            
            debugPrint(DebugFeature::GAME_STATS, "Stats loaded from SaveBlob.");
        } else {
            debugPrint(DebugFeature::GAME_STATS, "SaveBlob not found or invalid magic. Attempting legacy load or reset.");
            // Optional: If you had legacy keys, you would migrate them here.
            // For now, if magic fails, we assume first run or corrupted blob.
            reset();
        }
        
        prefs.end(); 
        updateAgeBasedOnPoints(); 
        if (selectedLanguage != LANGUAGE_UNINITIALIZED) { 
            updateGlobalLanguage(); 
        }
        (void)updateSickness(millis()); 
        if (isSleeping && sleepStartTime == 0) { isSleeping = false; debugPrint(DebugFeature::GAME_STATS, "Load Warning: Loaded sleeping state with invalid start time. Resetting."); } 
    } else { 
        debugPrintf(DebugFeature::GAME_STATS, "Load Error: opening Preferences '%s'. Resetting stats.", PREF_STATS_NAMESPACE); 
        reset(); 
    }
}

void GameStats::save() {
    Preferences prefs;
    if (prefs.begin(PREF_STATS_NAMESPACE, false)) {
        unsigned long now = millis();
        SaveBlob blob;
        memset(&blob, 0, sizeof(SaveBlob)); // FIX: Zero-initialize struct to prevent garbage padding bytes hitting NVS
        blob.accumulatedRunningTime = getActiveRuntimeMs();
        blob.playingTimeMinutes = playingTimeMinutes;
        blob.weight = weight;
        blob.money = money;
        blob.points = points;
        blob.health = health;
        blob.happiness = happiness;
        blob.dirty = dirty;
        blob.fatigue = fatigue;
        blob.hunger = hunger;
        blob.poopCount = poopCount;
        blob.sickness = sickness;
        blob.remainingSicknessMs = (sicknessEndTime > now) ? (uint64_t)(sicknessEndTime - now) : 0;
        blob.isSleeping = isSleeping;
        blob.elapsedSleepMs = (isSleeping && sleepStartTime > 0 && now > sleepStartTime) ? (uint64_t)(now - sleepStartTime) : 0;
        blob.selectedLanguage = selectedLanguage;
        blob.currentWeather = currentWeather;
        blob.remainingWeatherMs = (nextWeatherChangeTime > now) ? (uint32_t)(nextWeatherChangeTime - now) : 0;
        blob.completedPrequelStage = completedPrequelStage;
        blob.backgroundSeed = backgroundSeed;
        blob.flappyCoins = FlappyTuckCoins;
        blob.flappyHighScore = FlappyTuckHighScore;

        prefs.putBytes(PREF_KEY_SAVE_BLOB, &blob, sizeof(SaveBlob));
        prefs.end(); 
        
        _isDirty = false;
        debugPrint(DebugFeature::GAME_STATS, "Stats saved via SaveBlob to Preferences.");
    } else { 
        debugPrintf(DebugFeature::GAME_STATS, "Save Error: opening Preferences '%s'.", PREF_STATS_NAMESPACE); 
    }
}

void GameStats::reset() { 
    runningTime = 0; playingTimeMinutes = 0; points = 0; 
    updateAgeBasedOnPoints(); 
    weight = 1000; health = 100; happiness = 100; money = 0; dirty = 0; 
    sickness = Sickness::NONE; sicknessEndTime = 0; 
    isSleeping = false; fatigue = 0; sleepStartTime = 0; 
    poopCount = 0; hunger = 0; 
    selectedLanguage = LANGUAGE_UNINITIALIZED; 
    currentWeather = WeatherType::NONE; nextWeatherChangeTime = 0; 
    completedPrequelStage = PrequelStage::NONE; 
    backgroundSeed = 0;
    FlappyTuckCoins = 0;
    FlappyTuckHighScore = 0;
    healthResidue = 0.0f;
    happinessResidue = 0.0f;
    fatigueResidue = 0.0f;
    hungerResidue = 0.0f;
    dirtyResidue = 0.0f;
    _isDirty = true;
}

void GameStats::clearPrefs() { 
     Preferences prefs; if (prefs.begin(PREF_STATS_NAMESPACE, false)) { prefs.clear(); prefs.end(); debugPrintf(DebugFeature::GAME_STATS, "Preferences cleared for namespace: %s", PREF_STATS_NAMESPACE); } else { debugPrintf(DebugFeature::GAME_STATS, "Error opening Preferences '%s' for clear.", PREF_STATS_NAMESPACE); } reset();
}

void GameStats::deepSleepWakeUp(int minutesSleptOriginal) { 
    debugPrintf(DebugFeature::GAME_STATS, "deepSleepWakeUp - Received original minutesSlept: %d", minutesSleptOriginal);
    
    int minutesSlept = minutesSleptOriginal;
    if (minutesSlept > MAX_EFFECTIVE_SLEEP_MINUTES) {
        debugPrintf(DebugFeature::GAME_STATS, "  Sleep duration %d mins capped to MAX_EFFECTIVE_SLEEP_MINUTES: %d mins.", minutesSlept, MAX_EFFECTIVE_SLEEP_MINUTES);
        minutesSlept = MAX_EFFECTIVE_SLEEP_MINUTES;
    }
    
    if (minutesSlept > 0) {
         unsigned long currentTime = millis();
         unsigned long sleepMillis = (unsigned long)minutesSlept * 60000UL; 
         int effectiveMinutesForRegen = minutesSlept; 
         int effectiveMinutesForNeeds = std::max(1, minutesSlept / 4); // Protect against starvation exploit on short sleep
         uint8_t oldFatigue = fatigue;
         setFatigue(GameMath::applyStatDelta(fatigue, -(effectiveMinutesForRegen * GameRates::SLEEP_FATIGUE_RECOVERY_PER_MIN)));
         if (oldFatigue != fatigue) debugPrintf(DebugFeature::GAME_STATS, "  Fatigue: %u -> %u", oldFatigue, fatigue);

         uint8_t oldHealth = health;
         setHealth(GameMath::applyStatDelta(health, effectiveMinutesForRegen / GameRates::SLEEP_HEALTH_RECOVERY_INTERVAL_MIN, STAT_MAX_GENERAL));
         if (oldHealth != health) debugPrintf(DebugFeature::GAME_STATS, "  Health: %u -> %u", oldHealth, health);

         uint8_t oldHappiness = happiness;
         setHappiness(GameMath::applyStatDelta(happiness, effectiveMinutesForRegen / GameRates::SLEEP_HAPPY_RECOVERY_INTERVAL_MIN, STAT_MAX_GENERAL));
         debugPrintf(DebugFeature::GAME_STATS, "  Happiness: %u -> %u", oldHappiness, happiness);
         
         uint8_t oldDirty = dirty;
         setDirty(GameMath::applyStatDelta(dirty, effectiveMinutesForNeeds / GameRates::SLEEP_DIRTY_INCREASE_INTERVAL_MIN, STAT_MAX_GENERAL));
         if (oldDirty != dirty) debugPrintf(DebugFeature::GAME_STATS, "  Dirty: %u -> %u", oldDirty, dirty);
         
         CharacterManager* charMgr = getCharacterManager();
         if (charMgr && charMgr->currentLevelCanBeHungry()) {
            uint8_t oldHunger = hunger;
            // Use effectiveMinutesForNeeds to properly slow down stat decay during sleep
            setHunger(GameMath::applyStatDelta(hunger, effectiveMinutesForNeeds / GameRates::SLEEP_HUNGER_INCREASE_INTERVAL_MIN, STAT_MAX_GENERAL));
            debugPrintf(DebugFeature::GAME_STATS, "  Hunger: %u -> %u", oldHunger, hunger);
         } else {
            debugPrint(DebugFeature::GAME_STATS, "  Hunger not applicable for current level, no change.");
         }

         if (charMgr && charMgr->currentLevelCanPoop()) {
            uint8_t oldPoopCount = poopCount;
            // Use mathematical expected value approximation to avoid heavy random() loop
            int totalChance = effectiveMinutesForNeeds * GameRates::SLEEP_POOP_CHANCE_PER_MIN_OUT_OF_1000;
            int expectedPoops = totalChance / 1000;
            FastRNG localRNG(millis() ^ esp_random() ^ (uint32_t)minutesSleptOriginal); // Setup a localized determinism 
            if (localRNG.next(1000) < (uint32_t)(totalChance % 1000)) expectedPoops++;            
            for (int i = 0; i < expectedPoops && poopCount < STAT_MAX_POOP; ++i) {
                setPoopCount(poopCount + 1, false);
                setDirty(GameMath::applyStatDelta(dirty, 5, STAT_MAX_GENERAL));
            }
            debugPrintf(DebugFeature::GAME_STATS, "  PoopCount: %u -> %u", oldPoopCount, poopCount);
         } else {
            debugPrint(DebugFeature::GAME_STATS, "  Poop not applicable for current level, no change.");
         }

         unsigned long oldNextWeatherChangeTime = nextWeatherChangeTime;
         if (nextWeatherChangeTime > 0) { 
            long remainingWeatherTimeMillis = (long)nextWeatherChangeTime - (long)currentTime; 
            if (sleepMillis >= remainingWeatherTimeMillis && remainingWeatherTimeMillis > 0) { 
                nextWeatherChangeTime = currentTime; 
                debugPrint(DebugFeature::GAME_STATS, "  Weather timer expired during sleep, reset to change now."); 
            } else if (nextWeatherChangeTime > sleepMillis) { 
                nextWeatherChangeTime -= sleepMillis; 
            }
         }
         debugPrintf(DebugFeature::GAME_STATS, "  NextWeatherChangeTime: %lu -> %lu", oldNextWeatherChangeTime, nextWeatherChangeTime);


         unsigned long oldSicknessEndTime = sicknessEndTime;
         if (sicknessEndTime > 0) { 
            long remainingSicknessTimeMillis = (long)sicknessEndTime - (long)currentTime; 
            if (sleepMillis >= remainingSicknessTimeMillis && remainingSicknessTimeMillis > 0) { 
                sicknessEndTime = currentTime; 
                debugPrint(DebugFeature::GAME_STATS, "  Sickness timer likely expired during sleep, reset to check now."); 
            } else if (sicknessEndTime > sleepMillis) { 
                sicknessEndTime -= sleepMillis; 
            }
         }
         debugPrintf(DebugFeature::GAME_STATS, "  SicknessEndTime: %lu -> %lu", oldSicknessEndTime, sicknessEndTime);

         if (isSleeping) { 
            sleepStartTime = currentTime; 
         }
         debugPrint(DebugFeature::GAME_STATS, "GameStats::deepSleepWakeUp - Stat adjustments complete.");
    } else {
        debugPrint(DebugFeature::GAME_STATS, "GameStats::deepSleepWakeUp - minutesSlept was 0 or negative, no stat changes applied.");
    }
}

void GameStats::addPoints(uint32_t amount) { if (amount == 0) return; points += amount; updateAgeBasedOnPoints(); _isDirty = true; }
void GameStats::setHealth(uint8_t value) { uint8_t newVal = std::min(STAT_MAX_GENERAL, std::max((uint8_t)0, value)); if (health == newVal) return; health = newVal; checkAndApplyConsequences(); _isDirty = true; }
void GameStats::setHappiness(uint8_t value) { uint8_t newVal = std::min(STAT_MAX_GENERAL, std::max((uint8_t)0, value)); if (happiness == newVal) return; happiness = newVal; checkAndApplyConsequences(); _isDirty = true; }
void GameStats::setDirty(uint8_t value) { uint8_t newVal = std::min(STAT_MAX_GENERAL, std::max((uint8_t)0, value)); if (dirty == newVal) return; dirty = newVal; checkAndApplyConsequences(); _isDirty = true; }
void GameStats::setFatigue(uint8_t value) { uint8_t newVal = std::min(STAT_MAX_GENERAL, std::max((uint8_t)0, value)); if (fatigue == newVal) return; fatigue = newVal; checkAndApplyConsequences(); _isDirty = true; }
void GameStats::setHunger(uint8_t value) { uint8_t newVal = std::min(STAT_MAX_GENERAL, std::max((uint8_t)0, value)); if (hunger == newVal) return; hunger = newVal; checkAndApplyConsequences(); _isDirty = true; }
void GameStats::setSickness(Sickness value, unsigned long durationMillis, bool autoSave) {
    if (sickness == value) return;
    sickness = value;
    if (value != Sickness::NONE && durationMillis > 0) {
        sicknessEndTime = millis() + durationMillis;
    } else {
        sicknessEndTime = 0;
    }
    checkAndApplyConsequences();
    _isDirty = true;
    if (autoSave) save();
}
void GameStats::setIsSleeping(bool value, bool autoSave) {
    if (isSleeping == value) return;
    isSleeping = value;
    if (isSleeping) {
        sleepStartTime = millis();
    } else {
        sleepStartTime = 0;
    }
    _isDirty = true;
    if (autoSave) save();
}
void GameStats::setPoopCount(uint8_t value, bool autoSave) {
    uint8_t newVal = std::min(STAT_MAX_POOP, std::max((uint8_t)0, value));
    if (poopCount == newVal) return;
    poopCount = newVal;
    checkAndApplyConsequences();
    _isDirty = true;
    // FIX: Removed synchronous save() to prevent NVS flash wear. Deferring to PeriodicTaskManager.
}
void GameStats::setLanguage(Language value) { 
    if (selectedLanguage == value) return;
    selectedLanguage = value; 
    updateGlobalLanguage(); 
    _isDirty = true;
    save(); // Language change is critical
}
void GameStats::setWeather(WeatherType type, unsigned long nextChange) { 
    if (currentWeather == type && nextWeatherChangeTime == nextChange) return;
    currentWeather = type; 
    nextWeatherChangeTime = nextChange; 
    _isDirty = true;
}
void GameStats::setCompletedPrequelStage(PrequelStage stage) { 
    if (completedPrequelStage == stage) return;
    completedPrequelStage = stage; 
    _isDirty = true;
    save(); // Prequel stage is critical
}

uint8_t GameStats::getModifiedHappiness() const { 
    int modifiedHappy = happiness; 
    switch (currentWeather) { 
        case WeatherType::RAINY: modifiedHappy -= 20; break; 
        case WeatherType::HEAVY_RAIN: modifiedHappy -= 30; break; 
        case WeatherType::STORM: modifiedHappy -= 40; break; 
        case WeatherType::RAINBOW: modifiedHappy += 30; break; 
        case WeatherType::SUNNY: modifiedHappy += 20; break; 
        default: break; 
    } 
    if (isSick()) { modifiedHappy -= 25; } // Generic happiness penalty for any sickness
    CharacterManager* charMgr = getCharacterManager();
    if (charMgr && charMgr->currentLevelCanPoop() && poopCount > 0) { 
        modifiedHappy -= (poopCount * 15); 
    } 
    return (uint8_t)std::max(0, std::min((int)STAT_MAX_GENERAL, modifiedHappy));
}
uint8_t GameStats::getModifiedFatigue() const { return fatigue; }
uint8_t GameStats::getModifiedDirty() const { return dirty; }
uint8_t GameStats::getModifiedHealth() const { return health; }

const char* GameStats::getSicknessString() const {
    switch (sickness) {
        case Sickness::NONE: return loc(StringKey::SICKNESS_NONE);
        case Sickness::COLD: return loc(StringKey::SICKNESS_COLD);
        case Sickness::HOT: return loc(StringKey::SICKNESS_HOT);
        case Sickness::DIARRHEA: return loc(StringKey::SICKNESS_DIARRHEA);
        case Sickness::VOMIT: return loc(StringKey::SICKNESS_VOMIT);
        case Sickness::HEADACHE: return loc(StringKey::SICKNESS_HEADACHE);
        default: return loc(StringKey::SICKNESS_UNKNOWN);
    }
}

bool GameStats::isSick() const { return sickness != Sickness::NONE; }
bool GameStats::updateSickness(unsigned long currentTime) { if (isSick() && sicknessEndTime > 0 && currentTime >= sicknessEndTime) { setSickness(Sickness::NONE); return true; } return false; }

uint32_t GameStats::getInGameDays() const {
    // Total elapsed time divided by the length of one game day
    return (uint32_t)(getActiveRuntimeMs() / GAME_DAY_DURATION_MS);
}

unsigned long GameStats::getActiveRuntimeMs() const {
    unsigned long currentRealTime = millis();
    unsigned long rawTime = isTimeFrozen ? (runningTime + timeFrozenAtMs) : (runningTime + currentRealTime);
    // FIX: Standard unsigned subtraction natively mitigates the 49-day Arduino millis() rollover
    return rawTime - totalFrozenTimeMs; 
}

void GameStats::toggleTimeFreeze() {
    unsigned long now = millis();
    if (isTimeFrozen) {
        totalFrozenTimeMs += (now - timeFrozenAtMs);
        isTimeFrozen = false;
        debugPrint(DebugFeature::GAME_STATS, "In-game time RESUMED.");
    } else {
        timeFrozenAtMs = now;
        isTimeFrozen = true;
        debugPrint(DebugFeature::GAME_STATS, "In-game time FROZEN.");
    }
}

void GameStats::setTimeOfDay(float fraction) {
    _pendingTimeFraction = std::clamp(fraction, 0.0f, 1.0f);
    _pendingTimeUpdate.store(true, std::memory_order_release);
    debugPrintf(DebugFeature::GAME_STATS, "Time of day change REQUESTED: %.2f fraction", _pendingTimeFraction);
}

void GameStats::processPendingUpdates() {
    if (_pendingTimeUpdate.load(std::memory_order_acquire)) {
        float fraction = _pendingTimeFraction;
        _pendingTimeUpdate.store(false, std::memory_order_release);

        unsigned long currentTodMs = getActiveRuntimeMs() % GAME_DAY_DURATION_MS;
        unsigned long targetTodMs = (unsigned long)(fraction * GAME_DAY_DURATION_MS);
        
        long diff = (long)targetTodMs - (long)currentTodMs;
        if (diff < 0) {
            // Moving backward in the day: Advance forward into the next day cycle 
            // to prevent 'unsigned long' underflow and safely age the game forward.
            diff += GAME_DAY_DURATION_MS;
        }
        runningTime += diff;
        _isDirty = true;
        debugPrintf(DebugFeature::GAME_STATS, "Time of day set applied: %.2f fraction (diff: %ld ms)", fraction, diff);
    }
}

const char* GameStats::getMoonPhaseString() const {
    // 28 day lunar cycle (4 weeks)
    uint32_t days = getInGameDays();
    uint32_t phaseIndex = ((days % 28) * 2) / 7; // 28 / 8 phases = 3.5 days per phase. Equivalent to *2 / 7.
    if (phaseIndex > 7) phaseIndex = 7;

    switch (phaseIndex) {
        case 0: return loc(StringKey::MOON_NEW);
        case 1: return loc(StringKey::MOON_WAXING_CRESCENT);
        case 2: return loc(StringKey::MOON_FIRST_QUARTER);
        case 3: return loc(StringKey::MOON_WAXING_GIBBOUS);
        case 4: return loc(StringKey::MOON_FULL);
        case 5: return loc(StringKey::MOON_WANING_GIBBOUS);
        case 6: return loc(StringKey::MOON_LAST_QUARTER);
        case 7: return loc(StringKey::MOON_WANING_CRESCENT);
        default: return loc(StringKey::MOON_NEW);
    }
}

bool GameStats::updateAccumulatedStats(unsigned long currentTime, unsigned long timeDeltaMinutes) {
    CharacterManager* charMgr = getCharacterManager();
    if (timeDeltaMinutes == 0 || !charMgr) return false;

    FastRNG localRng(currentTime);
    bool statsActuallyChanged = false;

    uint8_t initialHealth = health;
    uint8_t initialHappiness = happiness;
    uint8_t initialFatigue = fatigue;
    uint8_t initialHunger = hunger;
    uint8_t initialDirty = dirty;
    uint8_t initialPoopCount = poopCount;

    // --- Sleeping State Logic ---
    if (isSleeping) {
        setFatigue(GameMath::applyStatDelta(fatigue, -(timeDeltaMinutes * GameRates::SLEEP_FATIGUE_RECOVERY_PER_MIN)));

        if (charMgr->currentLevelCanBeHungry()) {
            hungerResidue += (float)timeDeltaMinutes / (float)GameRates::SLEEP_HUNGER_INCREASE_INTERVAL_MIN;
            if (hungerResidue >= 1.0f) {
                int delta = (int)hungerResidue;
                setHunger(GameMath::applyStatDelta(hunger, delta, STAT_MAX_GENERAL));
                hungerResidue -= delta;
            }
        }
        
        setDirty(GameMath::applyStatDelta(dirty, timeDeltaMinutes / GameRates::SLEEP_DIRTY_INCREASE_INTERVAL_MIN, STAT_MAX_GENERAL));
        
        if (charMgr->currentLevelCanPoop() && poopCount < STAT_MAX_POOP) {
            int poopChanceSleeping = timeDeltaMinutes * GameRates::SLEEP_POOP_CHANCE_PER_MIN_OUT_OF_1000;
            if (localRng.next(1000) < (uint32_t)poopChanceSleeping) {
                setPoopCount(poopCount + 1, false);
                setDirty(GameMath::applyStatDelta(dirty, 5, STAT_MAX_GENERAL));
            }
        }
        
        setHealth(GameMath::applyStatDelta(health, timeDeltaMinutes / GameRates::SLEEP_HEALTH_RECOVERY_INTERVAL_MIN, STAT_MAX_GENERAL));
        setHappiness(GameMath::applyStatDelta(happiness, timeDeltaMinutes / GameRates::SLEEP_HAPPY_RECOVERY_INTERVAL_MIN, STAT_MAX_GENERAL));
        
    } else { // --- Awake State Logic ---
        // Base fatigue increase
        int fatigueIncrease = timeDeltaMinutes * GameRates::AWAKE_FATIGUE_INCREASE_PER_MIN; 
        if (currentWeather == WeatherType::SUNNY || currentWeather == WeatherType::STORM) { fatigueIncrease += timeDeltaMinutes * 1; }
        setFatigue(std::min(STAT_MAX_GENERAL, (uint8_t)(fatigue + fatigueIncrease)));
        
        // Base dirty increase
        int dirtyIncrease = 0;
        if (currentWeather == WeatherType::RAINY) dirtyIncrease += timeDeltaMinutes * 1;
        else if (currentWeather == WeatherType::HEAVY_RAIN) dirtyIncrease += timeDeltaMinutes * 2;
        else if (currentWeather == WeatherType::STORM) dirtyIncrease += timeDeltaMinutes * 3;
        
        if (charMgr && charMgr->currentLevelCanPoop() && poopCount > 0) {
            dirtyIncrease += timeDeltaMinutes * (5 * poopCount); // Poop makes it dirtier faster
        }
        setDirty(std::min(STAT_MAX_GENERAL, (uint8_t)(dirty + dirtyIncrease)));

        // Base hunger increase (if applicable)
        if (charMgr->currentLevelCanBeHungry()) {
            int hungerIncrease = timeDeltaMinutes * 1; // 1 hunger per minute
            setHunger(std::min(STAT_MAX_GENERAL, (uint8_t)(hunger + hungerIncrease)));
        }

        // Poop chance (if applicable)
        if (charMgr->currentLevelCanPoop() && poopCount < STAT_MAX_POOP) {
            int poopChance = timeDeltaMinutes * (hunger / 15); // Higher hunger = higher chance
            if (!charMgr->currentLevelCanBeHungry()) { // If can't be hungry, use a base chance
                poopChance = timeDeltaMinutes * 2; // e.g. 2/1000 per minute of being awake
            }
            if (localRng.next(1000) < (uint32_t)poopChance) {
                setPoopCount(poopCount + 1, false);
                setDirty(GameMath::applyStatDelta(dirty, 15, STAT_MAX_GENERAL)); // Pooping makes it dirtier
                debugPrintf(DebugFeature::GAME_STATS, "GameStats AccumStats: Character pooped! Count: %d", poopCount);
            }
        }
    }

    // --- Health penalties from severe needs (applied whether sleeping or awake) ---
    float healthDeltaFromNeeds = 0.0f;
    if (charMgr->currentLevelCanBeHungry()) {
        if (hunger > 90) healthDeltaFromNeeds -= (float)timeDeltaMinutes * 2.0f; // Severe hunger
        else if (hunger > 75) healthDeltaFromNeeds -= (float)timeDeltaMinutes * 1.0f; // Moderate hunger
    }
    if (dirty > 95) healthDeltaFromNeeds -= (float)timeDeltaMinutes * 2.0f; // Very dirty
    else if (dirty > 80) healthDeltaFromNeeds -= (float)timeDeltaMinutes * 1.0f; // Dirty
    if (fatigue > 95 && !isSleeping) healthDeltaFromNeeds -= (float)timeDeltaMinutes * 1.0f; // Very tired and not sleeping
    
    healthResidue += healthDeltaFromNeeds;

    // --- Sickness Effects (applied whether sleeping or awake) ---
    if (isSick()) {
        debugPrintf(DebugFeature::GAME_STATS, "AccumStats: Applying sickness effects for: %s over %lu minutes", getSicknessString(), timeDeltaMinutes);

        float hMod = 0.0f;
        float hapMod = 0.0f;
        float fatMod = 0.0f;
        float hunMod = 0.0f;    // Negative means less appetite (hunger stat decreases, or increases slower)
        float dMod = 0.0f;

        switch (sickness) {
            case Sickness::COLD:
                hMod   -= 0.2f * timeDeltaMinutes;
                hapMod -= 0.3f * timeDeltaMinutes;
                fatMod += 0.4f * timeDeltaMinutes;
                break;
            case Sickness::HOT: // Fever
                hMod   -= 0.5f * timeDeltaMinutes;
                hapMod -= 0.6f * timeDeltaMinutes;
                fatMod += 0.8f * timeDeltaMinutes;
                if (charMgr->currentLevelCanBeHungry()) hunMod -= 0.1f * timeDeltaMinutes; // Reduced appetite
                dMod   += 0.2f * timeDeltaMinutes;  // Sweating
                break;
            case Sickness::DIARRHEA:
                hMod   -= 0.7f * timeDeltaMinutes;
                hapMod -= 1.0f * timeDeltaMinutes;
                fatMod += 0.5f * timeDeltaMinutes;
                if (charMgr->currentLevelCanBeHungry()) hunMod -= 0.3f * timeDeltaMinutes; // Nausea
                if (charMgr->currentLevelCanPoop()) dMod += 1.0f * timeDeltaMinutes;   // Accidents
                break;
            case Sickness::VOMIT:
                hMod   -= 0.8f * timeDeltaMinutes;
                hapMod -= 1.2f * timeDeltaMinutes;
                fatMod += 0.6f * timeDeltaMinutes;
                if (charMgr->currentLevelCanBeHungry()) hunMod -= 0.5f * timeDeltaMinutes; // Severe Nausea
                if (charMgr->currentLevelCanPoop()) dMod += 1.2f * timeDeltaMinutes;   // Mess
                break;
            case Sickness::HEADACHE:
                hMod   -= 0.1f * timeDeltaMinutes;
                hapMod -= 0.5f * timeDeltaMinutes;
                fatMod += 0.2f * timeDeltaMinutes;
                break;
            case Sickness::NONE:
            default:
                break;
        }

        healthResidue += hMod;
        happinessResidue += hapMod;
        fatigueResidue += fatMod;
        if (charMgr && charMgr->currentLevelCanBeHungry()) hungerResidue += hunMod;
        dirtyResidue += dMod;
    }

    // --- Apply accumulated residues ---
    if (std::fabs(healthResidue) >= 1.0f) { // Enforce float evaluation
        int delta = (int)healthResidue;
        setHealth(std::max(0, std::min((int)STAT_MAX_GENERAL, (int)health + delta)));
        healthResidue -= (float)delta;
    }
    if (std::fabs(happinessResidue) >= 1.0f) {
        int delta = (int)happinessResidue;
        setHappiness(std::max(0, std::min((int)STAT_MAX_GENERAL, (int)happiness + delta)));
        happinessResidue -= (float)delta;
    }
    if (std::fabs(fatigueResidue) >= 1.0f) {
        int delta = (int)fatigueResidue;
        setFatigue(std::max(0, std::min((int)STAT_MAX_GENERAL, (int)fatigue + delta)));
        fatigueResidue -= (float)delta;
    }
    if (std::fabs(hungerResidue) >= 1.0f) {
        int delta = (int)hungerResidue;
        setHunger(std::max(0, std::min((int)STAT_MAX_GENERAL, (int)hunger + delta)));
        hungerResidue -= (float)delta;
    }
    if (std::fabs(dirtyResidue) >= 1.0f) {
        int delta = (int)dirtyResidue;
        setDirty(std::max(0, std::min((int)STAT_MAX_GENERAL, (int)dirty + delta)));
        dirtyResidue -= (float)delta;
    }
    
    // Determine if any stat actually changed
    statsActuallyChanged = (health != initialHealth || happiness != initialHappiness || fatigue != initialFatigue ||
                           hunger != initialHunger || dirty != initialDirty || poopCount != initialPoopCount);

    if (statsActuallyChanged) {
        debugPrint(DebugFeature::GAME_STATS, "AccumStats: One or more stats changed.");
        debugPrintf(DebugFeature::GAME_STATS, "  H:%u(%+d) Hap:%u(%+d) F:%u(%+d) Hun:%u(%+d) D:%u(%+d) P:%u(%+d)\r\n",
                                 health, (int)health - initialHealth,
                                 happiness, (int)happiness - initialHappiness,
                                 fatigue, (int)fatigue - initialFatigue,
                                 hunger, (int)hunger - initialHunger,
                                 dirty, (int)dirty - initialDirty,
                                 poopCount, (int)poopCount - initialPoopCount);
    }
    
    return statsActuallyChanged;
}

//// --- END OF FILE: src/GameStats.cpp
