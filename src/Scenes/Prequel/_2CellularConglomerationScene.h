/* =========================================================================
 * STAGE 2: CELLULAR CONGLOMERATION
 * Phase 1 Goal: Form a single cluster of 5 cells by bumping them together.
 * Phase 2 Goal: Assign specific DNA types to your 5-cell cluster (A:2, B:2, C:1).
 * 
 * Controls (Phase 1 - Bonding):
 * - LEFT / RIGHT: Nudge unbonded cells around the screen.
 * - OK (When touching): Starts the timing minigame to fuse cells.
 * - OK (Timing Game): Press when the slider is inside the hollow box.
 * 
 * Controls (Phase 2 - Specialization):
 * - LEFT: Cycle the selected DNA type (A: Circle, B: Filled Dot, C: Square).
 * - RIGHT: Move the cursor to the next cell in your cluster.
 * - OK: Confirm the DNA assignment for the selected cell.
 * ========================================================================= */

#ifndef CELLULAR_CONGLOMERATION_SCENE_H
#define CELLULAR_CONGLOMERATION_SCENE_H

#include "PrequelSceneBase.h"
#include "FastNoiseLite.h"
#include <memory>
#include <vector>
#include "../../ParticleSystem.h"
#include "../../Helper/EffectsManager.h"
#include "../../Helper/NoiseCache.h"

// Forward Declarations
class Renderer;

enum class CellSpecialization : uint8_t {
    NONE,
    TYPE_A,
    TYPE_B,
    TYPE_C
};

enum class Stage2Phase {
    BONDING_IDLE,
    BONDING_TIMING_ACTIVE,
    SPECIALIZATION
};

class _2CellularConglomerationScene : public PrequelSceneBase {
private:
    struct ProtoCell {
        float x, y; float vx, vy; bool active = false; int clusterId = -1;
        bool isClusterLead = false; CellSpecialization specialization = CellSpecialization::NONE;
        bool isSelectedForSpecialization = false; bool isInHazard = false;
        unsigned long hazardEnterTime = 0;
    };

    static const int MAX_PROTO_CELLS = 10;
    static constexpr size_t MAX_POTENTIAL_CLUSTERS = (MAX_PROTO_CELLS * (MAX_PROTO_CELLS - 1)) / 2;
    ProtoCell _cellPool[MAX_PROTO_CELLS];
    int _activeCellCount = 0; int _unbondedCellCount = 0; int _clusterLeadCount = 0;
    int _activeClusterId = -1; int _clusterSizeGoal = 5; int _bondedCellCountInLead = 0;

    unsigned long _lastBondAttemptTime = 0;
    static const unsigned long BOND_COOLDOWN_MS = 300;
    static constexpr float BOND_DISTANCE = 10.0f;
    static constexpr float NUDGE_STRENGTH = 2.5f;
    static constexpr float RECALL_PULSE_STRENGTH = 1.5f;

    float _timingIndicatorPos = 0.0f; float _timingIndicatorSpeed = TIMING_SPEED_MIN;
    static constexpr float TIMING_SPEED_MIN = 1.8f;
    bool _timingIndicatorDir = true; float _timingTargetZoneStart = 0.35f;
    float _timingTargetZoneEnd = 0.65f; int _timingBondCellIdx1 = -1; int _timingBondCellIdx2 = -1;
    static const int TIMING_BAR_WIDTH = 40; static const int TIMING_BAR_HEIGHT = 5;

    CellSpecialization _selectedSpecType = CellSpecialization::TYPE_A;
    int _selectedCellIndexInCluster = 0; std::vector<int> _activeClusterIndices;
    int _specTypeACount = 0; int _specTypeBCount = 0; int _specTypeCCount = 0;
    int _specGoalA = 2; int _specGoalB = 2; int _specGoalC = 1;

    Stage2Phase _currentPhase = Stage2Phase::BONDING_IDLE;
    FastNoiseLite _noise; FastNoiseLite _hazardNoise;
    
    // Optimization: Noise Caching
    #include "GlobalMappings.h"
    static constexpr int NOISE_MAP_W = SCREEN_WIDTH / 2;
    static constexpr int NOISE_MAP_H = SCREEN_HEIGHT / 2;
    NoiseCache<NOISE_MAP_W, NOISE_MAP_H> _noiseCache;
    NoiseCache<NOISE_MAP_W, NOISE_MAP_H> _hazardCache;
    void updateNoiseMaps();
    unsigned long _lastNoiseMapUpdateTime = 0;

    float _noiseOffsetX = 0.0f; float _noiseOffsetY = 0.0f;
    static constexpr float HAZARD_BASE_THRESHOLD = 0.65f;
    float _currentHazardThreshold = 1.1f;
    static constexpr float HAZARD_REPEL_STRENGTH = 0.15f;

    int _bondingDifficultyLevel = 0; bool _enableHazards = false;
    bool _enableCellDrift = false; float _currentMaxDriftSpeed = 0.0f;
    static constexpr float MAX_DRIFT_SPEED_AT_100_PERCENT = 0.10f;

    int _nextClusterId = 0; static const unsigned long CLUSTER_STICK_TIME_MS = 1000;
    struct PotentialCluster { int q1_idx; int q2_idx; unsigned long overlapStartTime; };
    std::vector<PotentialCluster> _potentialClusters;

    void onButton1Click(); void onButton2Click(); void onButton3Click();

    void setupBondingPhase(); void setupSpecializationPhase();
    void spawnProtoCell(); void updateProtoCells(unsigned long deltaTime);
    void updateBondingTimingGame(unsigned long deltaTime);
    void startBondingTimingGame(int idx1, int idx2);
    void attemptBond(bool success, int idx1, int idx2);
    void updateDifficultyAndCheckPhase(); float calculateOverallProgress();
    void drawBondingPhase(Renderer& renderer); void drawSpecializationPhase(Renderer& renderer);
    void drawHazards(Renderer& renderer); void drawBondingTimingGame(Renderer& renderer);
    void completeStage(); void triggerAbsorbEffect(float x, float y, int size);
    void updateCellCounts(); void recallUnbondedCells();

public:
    _2CellularConglomerationScene();
    ~_2CellularConglomerationScene() override;

    void onSceneInit() override;
    void onSceneEnter() override;
    void onSceneExit() override;
    void onSceneUpdate(unsigned long deltaTime) override;
    void onSceneDraw(Renderer& renderer) override;
    
    void registerSceneInputs() override;
    void onStageComplete() override;
};

#endif // CELLULAR_CONGLOMERATION_SCENE_H
