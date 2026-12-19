/* =========================================================================
 * STAGE 1: AWAKENING SPARK
 * Goal: Collect enough Quanta (small dots) to fill the bottom energy bar.
 * Avoid the Bad Quanta (wavy circles) which drain your energy on contact.
 * 
 * Controls:
 * - Hold LEFT: Attract nearby Quanta towards the Spark.
 * - Click RIGHT: Absorb Quanta overlapping the Spark to gain energy.
 * - Click OK: Emit a Pulse (Costs Energy) to damage Bad Quanta and break clusters.
 * ========================================================================= */

#ifndef AWAKENING_SPARK_SCENE_H
#define AWAKENING_SPARK_SCENE_H

#include "PrequelSceneBase.h"
#include "FastNoiseLite.h"
#include <array>
#include <cstdint>
#include "../../Helper/NoiseCache.h"
#include "../../ParticleSystem.h"
#include "../../Helper/EffectsManager.h"
#include "GlobalMappings.h"
// Forward Declarations
class Renderer;

class _1AwakeningSparkScene : public PrequelSceneBase {
public:
    _1AwakeningSparkScene();
    ~_1AwakeningSparkScene() override;

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    void registerSceneInputs() override;


private:
    static constexpr int NOISE_MAP_W = SCREEN_WIDTH / 2;
    static constexpr int NOISE_MAP_H = SCREEN_HEIGHT / 2;
    NoiseCache<NOISE_MAP_W, NOISE_MAP_H> _noiseCache;

    FastNoiseLite _pulseNoise;
    float _noiseOffsetX = 0.0f;
    float _noiseOffsetY = 0.0f;
    float _baseBackgroundScrollSpeedX = 0.003f;
    float _baseBackgroundScrollSpeedY = 0.0015f;
    bool _sparkIsInNebula = false;
    int _currentDifficultyLevel = 0;

    float _sparkX, _sparkY;
    int _sparkSize = 2;
    float _sparkEnergy = 0.0f;
    static constexpr float ENERGY_TO_COLLECT = 400.0f; 
    bool _isPulsing = false;
    unsigned long _pulseAnimStartTime = 0;
    static const unsigned long PULSE_ANIM_DURATION_MS = 250;
    static const int PULSE_MAX_RADIUS = 20;
    static constexpr float PULSE_ENERGY_COST = 5.0f;
    int _sparkCoreAnimCounter = 0;
    bool _anyQuantaUnderSpark = false;

    struct Quanta {
        float x, y; float vx = 0.0f, vy = 0.0f; unsigned long nextMoveTime = 0;
        bool active = false; int size = 1; float actualRadius = 0.4f;
        unsigned long spawnTime; unsigned long lastPulseTime = 0;
        bool pulseIncreasing = true; float currentPulseSize = 0.0f;
        bool isInvertedDraw = false; int clusterId = -1; bool isClusterLead = false;
        float targetClusterOffsetX = 0; float targetClusterOffsetY = 0;
    };
    static const int MAX_QUANTA = 15;
    static constexpr size_t MAX_POTENTIAL_CLUSTERS = (MAX_QUANTA * (MAX_QUANTA - 1)) / 2;
    Quanta _quantaPool[MAX_QUANTA];
    unsigned long _lastQuantaSpawnTime = 0;
    static const unsigned long QUANTA_SPAWN_INTERVAL_MS = 700; 
    static const unsigned long QUANTA_LIFETIME_MS = 12000;
    static const unsigned long QUANTA_PULSE_INTERVAL_MS = 750;
    static constexpr float QUANTA_PULSE_MAX_ADDITIONAL_SIZE = 0.2f;
    static const unsigned long QUANTA_MIN_MOVE_INTERVAL_MS = 3000;
    static const unsigned long QUANTA_MAX_MOVE_INTERVAL_MS = 6000;
    static constexpr float QUANTA_MAX_SPEED = 0.8f;
    static constexpr float ENERGY_PER_QUANTA_SIZE_1 = 1.5f; 
    static constexpr float ENERGY_PER_QUANTA_SIZE_2 = 2.5f; 
    static constexpr float CLUSTER_BONUS_MULTIPLIER = 0.40f; 

    struct BadQuanta {
        float x, y; float vx = 0.0f, vy = 0.0f; unsigned long lastRandomMoveTime = 0;
        bool active = false; int health = 1; float radius = 2.0f;
        unsigned long spawnTime; unsigned long lifetimeMs = 45000;
        float waveAnimationTime = 0.0f;
    };
    static const int MAX_BAD_QUANTA = 3;
    BadQuanta _badQuantaPool[MAX_BAD_QUANTA];
    unsigned long _lastBadQuantaSpawnTime = 0;
    static const unsigned long BAD_QUANTA_BASE_MIN_SPAWN_INTERVAL_MS = 10000;
    static const unsigned long BAD_QUANTA_BASE_MAX_SPAWN_INTERVAL_MS = 18000;
    static constexpr float BAD_QUANTA_AUTO_ATTRACT_RADIUS = 35.0f;
    static constexpr float BAD_QUANTA_BASE_ATTRACT_STRENGTH = 0.25f;
    static constexpr float BAD_QUANTA_ENERGY_DRAIN = 15.0f; 
    static const unsigned long BAD_QUANTA_RANDOM_MOVE_INTERVAL_MS = 1500;
    static constexpr float BAD_QUANTA_BASE_WANDER_SPEED = 1.2f;

    int _nextClusterId = 0;
    static const unsigned long CLUSTER_STICK_TIME_MS = 1000;
    struct PotentialCluster { uint8_t q1_idx; uint8_t q2_idx; unsigned long overlapStartTime; };
    std::array<PotentialCluster, MAX_POTENTIAL_CLUSTERS> _potentialClusters{};
    std::array<uint16_t, MAX_QUANTA> _overlapMask{}; // Bit j set in [i] (i < j) when pair (i,j) is tracked
    uint8_t _potentialClusterCount = 0;

    bool _isAttracting = false;
    unsigned long _attractStartTime = 0;
    static const unsigned long ATTRACT_MAX_DURATION_MS = 1500;
    static constexpr float ATTRACT_RADIUS = 30.0f;
    static constexpr float ATTRACT_STRENGTH = 1.5f;

    void onButton1Press();
    void onButton1Release();
    void onButton2Click();
    void onButton3Click();

    void spawnQuanta();
    void updateQuanta(unsigned long currentTime, float dtFactor);
    void updateClustering(unsigned long currentTime);
    void checkQuantaCollection();
    void completeStage();
    void applyPulseToBackground();

    void spawnBadQuanta();
    void updateBadQuanta(unsigned long currentTime, float dtFactor);
    void drawBadQuanta(Renderer& renderer);
    void triggerScreenShake();
    void triggerAbsorbEffect(float x, float y, int size);
    int getCurrentSparkDisplaySize() const;
};

#endif // AWAKENING_SPARK_SCENE_H