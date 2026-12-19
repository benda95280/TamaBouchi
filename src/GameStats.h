//// --- START OF FILE: src/GameStats.h

#ifndef GAMESTATS_H
#define GAMESTATS_H

#include <Arduino.h>
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <type_traits>
#include "Localization.h"
#include "Scenes/SceneMain/Weather/WeatherTypes.h" // Include WeatherTypes enum

// Define keys for Preferences
#define PREF_STATS_NAMESPACE "TamaStats"
#define PREF_KEY_SAVE_BLOB "save_blob"


// --- Game Logic Constants ---
const uint8_t SLEEP_FATIGUE_THRESHOLD = 80; 
const uint8_t WAKE_FATIGUE_THRESHOLD = 50;  
const unsigned long GAME_DAY_DURATION_MS = 30 * 60 * 1000UL; // 30 minutes for a full day/night cycle

// --- Age Stages Definition ---
struct AgeStage { uint32_t minPoints; uint32_t ageValue; };
static const AgeStage ageStages[] = { 
    {.minPoints = 0, .ageValue = 0}, 
    {.minPoints = 1000, .ageValue = 1}, 
    {.minPoints = 5000, .ageValue = 2} 
};
static const size_t numAgeStages = sizeof(ageStages) / sizeof(ageStages[0]);

// --- Sickness Enum ---
enum class Sickness : uint8_t { NONE = 0, COLD, HOT, DIARRHEA, VOMIT, HEADACHE };

// --- Prequel Stage Enum ---
enum class PrequelStage : uint8_t {
    NONE = 0,                           
    LANGUAGE_SELECTED,                  
    STAGE_1_AWAKENING_COMPLETE,
    STAGE_2_CONGLOMERATE_COMPLETE,      
    STAGE_3_JOURNEY_COMPLETE,           
    STAGE_4_SHELLWEAVE_COMPLETE,
    PREQUEL_FINISHED                    
};
const Language LANGUAGE_UNINITIALIZED = static_cast<Language>(255); 

/**
 * @brief Packed structure for optimized single-call NVS storage.
 * All vital game state must be included here to minimize flash wear.
 */
struct __attribute__((packed)) SaveBlob {
    static constexpr uint32_t MAGIC = 0x54414D41; // "TAMA"
    static constexpr uint32_t CURRENT_VERSION = 2;

    uint32_t magic = MAGIC;
    uint32_t version = CURRENT_VERSION;
    uint64_t accumulatedRunningTime = 0;
    uint32_t playingTimeMinutes = 0;
    uint16_t weight = 1000;
    uint32_t money = 0;
    uint32_t points = 0;
    uint8_t health = 100;
    uint8_t happiness = 100;
    uint8_t dirty = 0;
    uint8_t fatigue = 0;
    uint8_t hunger = 0;
    uint8_t poopCount = 0;
    Sickness sickness = Sickness::NONE;
    uint64_t remainingSicknessMs = 0;
    bool isSleeping = false;
    uint64_t elapsedSleepMs = 0;
    Language selectedLanguage = LANGUAGE_UNINITIALIZED;
    WeatherType currentWeather = WeatherType::NONE;
    uint32_t remainingWeatherMs = 0;
    PrequelStage completedPrequelStage = PrequelStage::NONE;
    uint32_t backgroundSeed = 0;
    uint32_t flappyCoins = 0;
    uint32_t flappyHighScore = 0;

    static SaveBlob createClean() {
        SaveBlob blob;
        memset(&blob, 0, sizeof(SaveBlob)); // Deterministic NVS bytes
        blob.magic = MAGIC;
        blob.version = CURRENT_VERSION;
        return blob;
    }
};
static_assert(std::is_trivially_copyable_v<SaveBlob>, "SaveBlob must remain trivially copyable for NVS serialization");

class CharacterManager;
class FastRNG;

struct GameStats {
    // --- Global Maximum Constants (SSOT) ---
    static const uint8_t STAT_MAX_GENERAL = 100;
    static const uint8_t STAT_MAX_POOP = 3;

    // --- Member Variables ---
    unsigned long runningTime = 0;
    uint32_t playingTimeMinutes = 0;
    uint32_t age = 0;
    uint16_t weight = 1000;
    uint8_t health = 100;
    uint8_t happiness = 100;
    uint32_t money = 0;
    uint32_t points = 0;
    uint8_t dirty = 0;
    Sickness sickness = Sickness::NONE;
    unsigned long sicknessEndTime = 0;
    bool isSleeping = false;
    uint8_t fatigue = 0;
    unsigned long sleepStartTime = 0;
    uint8_t poopCount = 0;
    uint8_t hunger = 0;
    Language selectedLanguage = LANGUAGE_UNINITIALIZED; 
    WeatherType currentWeather = WeatherType::NONE;
    unsigned long nextWeatherChangeTime = 0;
    PrequelStage completedPrequelStage = PrequelStage::NONE; 
    uint32_t backgroundSeed = 0;
    uint32_t FlappyTuckCoins = 0;
    uint32_t FlappyTuckHighScore = 0;
    // --- End Member Variables ---

    // Fractional residue for stat accumulation to prevent rounding loss
    float healthResidue = 0.0f;
    float happinessResidue = 0.0f;
    float fatigueResidue = 0.0f;
    float hungerResidue = 0.0f;
    float dirtyResidue = 0.0f;

    // Atomic flags for thread-safe updates from async tasks (e.g. WebServer)
    std::atomic<bool> _pendingTimeUpdate{false};
    float _pendingTimeFraction = 0.0f;

    // Volatile Time Freeze State
    bool isTimeFrozen = false;
    unsigned long timeFrozenAtMs = 0;
    unsigned long totalFrozenTimeMs = 0;

    [[nodiscard]] bool isDirty() const { return _isDirty; }
    void markDirty() { _isDirty = true; }

private:
    bool _isDirty = false;
    // --- Private Helpers ---
    void updateAgeBasedOnPoints();
    void updateGlobalLanguage();
    void checkAndApplyConsequences();
    void setClampedStat(uint8_t& field, uint8_t value);
    void applyStatResidue(uint8_t& field, float& residue);
    void applySleepProgression(int minutesForRegen, int minutesForNeeds, bool useResidues, FastRNG& rng, CharacterManager* charMgr);
    // --- End Private Helpers ---

public:
    // --- Lifecycle & Persistence ---
    void load();
    void save();
    void reset();
    void clearPrefs();
    void deepSleepWakeUp(int minutesSlept);
    // --- End Lifecycle & Persistence ---

    // --- Stat Modifiers ---
    void addPoints(uint32_t amount);
    void setHealth(uint8_t value);
    void setHappiness(uint8_t value);
    void setDirty(uint8_t value);
    void setFatigue(uint8_t value);
    void setHunger(uint8_t value);
    void setSickness(Sickness value, unsigned long durationMillis = 0, bool autoSave = true);
    void setIsSleeping(bool value, bool autoSave = true);
    void setPoopCount(uint8_t value);
    void setLanguage(Language value);
    void setWeather(WeatherType type, unsigned long nextChange);
    void setCompletedPrequelStage(PrequelStage stage);
    void toggleTimeFreeze();
    void setTimeOfDay(float fraction);
    // --- End Stat Modifiers ---

    // --- Getters with Instantaneous Modifiers ---
    [[nodiscard]] uint8_t getModifiedHappiness() const;
    [[nodiscard]] uint8_t getModifiedFatigue() const;
    [[nodiscard]] uint8_t getModifiedDirty() const;
    [[nodiscard]] uint32_t getInGameDays() const;
    [[nodiscard]] const char* getMoonPhaseString() const;
    [[nodiscard]] unsigned long getActiveRuntimeMs() const;
    [[nodiscard]] inline float getTimeOfDayFraction() const {
        return static_cast<float>(getActiveRuntimeMs() % GAME_DAY_DURATION_MS) / static_cast<float>(GAME_DAY_DURATION_MS);
    }
    // --- End Getters ---

    // --- Status Checks & Info ---
    [[nodiscard]] const char* getSicknessString() const;
    [[nodiscard]] bool isSick() const;
    [[nodiscard]] bool updateSickness(unsigned long currentTime);
    // --- End Status Checks & Info ---

    void processPendingUpdates();

    // --- Accumulated Stat Update Function ---
    [[nodiscard]] bool updateAccumulatedStats(unsigned long currentTime, unsigned long timeDeltaMinutes);

};

#endif // GAMESTATS_H
