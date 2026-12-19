#ifndef PROCEDURAL_BACKGROUND_H
#define PROCEDURAL_BACKGROUND_H

#include "../../System/GameContext.h"
#include "Renderer.h"
#include <array>
#include <cstdint>
#include "SceneObject.h"

// Simple Rect struct for bounding boxes
struct Rect {
    int x, y, w, h;
};

// Simple Point for constellation definitions
struct ConstellationPoint {
    int x;
    int y;
    float persistence;
};


class ProceduralBackground {
public:
    ProceduralBackground();
    ProceduralBackground(GameContext& context);
    ~ProceduralBackground() = default;

    void init(GameContext& context, const Rect& charHomeRect);
    void update(unsigned long currentTime, float windFactor); 
    
    void drawBackgroundLayers(Renderer& renderer);
    void drawSkyAndCelestialBodies(Renderer& renderer);


private:
    GameContext* _context;

    float _sunRayAnimationPhase = 0.0f;
    unsigned long _lastSunRayUpdateTime = 0;

    // --- Object Pooling ---
    static constexpr int MAX_TREES = 6;
    static constexpr int MAX_ROCKS = 4;
    static constexpr int MAX_FLOWERS = 4;
    static constexpr int MAX_HERBS = 8;
    static constexpr int MAX_LAKES = 2;

    static constexpr int MAX_SCENE_OBJECTS = MAX_TREES + MAX_ROCKS + MAX_FLOWERS + MAX_HERBS + MAX_LAKES;

    TreeObject _treePool[MAX_TREES];
    RockObject _rockPool[MAX_ROCKS];
    FlowerObject _flowerPool[MAX_FLOWERS];
    HerbObject _herbPool[MAX_HERBS];
    LakeObject _lakePool[MAX_LAKES];

    std::array<SceneObject*, MAX_SCENE_OBJECTS> _activeSceneObjects{};
    uint8_t _activeSceneObjectCount = 0;
    
    // Constellation data
    uint32_t _currentGeneratedDay = 0xFFFFFFFF;
    static constexpr size_t MAX_CONSTELLATIONS = 3;
    static constexpr size_t MAX_CONSTELLATION_POINTS = 5;
    std::array<int, MAX_CONSTELLATIONS> _chosenConstellationIndices;
    std::array<Rect, MAX_CONSTELLATIONS> _constellationPositions;
    std::array<std::array<float, MAX_CONSTELLATION_POINTS>, MAX_CONSTELLATIONS> _constellationNodePersistence{};
    uint8_t _chosenConstellationCount = 0;
    std::array<ConstellationPoint, 30> _stars; // Pre-calculated star positions
    uint8_t _starCount = 0;
    std::array<int8_t, SCREEN_WIDTH> _groundOffsets; // Pre-calculated ground line offsets

    // Cached celestial state (updated during update() to avoid per-frame math)
    int _cachedSunX = 0;
    int _cachedSunY = 0;
    int _cachedMoonX = 0;
    int _cachedMoonY = 0;
    float _cachedStarVisibility = 0.0f;
    float _cachedGlareIntensity = 0.0f;
    int _cachedGlareWidth = 0;
    float _cachedInvGlareWidth = 0.0f;
    float _cachedRayScale = 0.0f;
    float _cachedMoonAlpha = 0.0f;
    bool _cachedIsSunny = false;

    struct SunRaySegment {
        int16_t x1 = 0;
        int16_t y1 = 0;
        int16_t x2 = 0;
        int16_t y2 = 0;
        bool active = false;
    };
    static constexpr int SUN_RADIUS = 5;
    static constexpr uint8_t SUN_RAY_COUNT = 8;
    std::array<SunRaySegment, SUN_RAY_COUNT> _cachedSunRays{};
    bool _sunRaysCacheValid = false;
    bool _cachedRaysIsSunny = false;
    int _cachedRaysSunX = 0;
    int _cachedRaysSunY = 0;
    float _cachedRaysPhase = 0.0f;
    float _cachedRaysScale = 0.0f;
    int _cachedRaysWidth = 0;
    int _cachedRaysHeight = 0;

    void generateSceneObjects(const Rect& charHomeRect);
    void generateNightSky(uint32_t inGameDay);
    
    float getTimeOfDay();
    
    static float lerp(float a, float b, float t);
    static bool intersects(const Rect& r1, const Rect& r2);
};

#endif // PROCEDURAL_BACKGROUND_H
