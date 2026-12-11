#ifndef PROCEDURAL_BACKGROUND_H
#define PROCEDURAL_BACKGROUND_H

#include "FastNoiseLite.h"
#include "../../System/GameContext.h"
#include "Renderer.h"
#include <vector>
#include <memory>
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
    void drawForegroundLayers(Renderer& renderer); // Kept for consistency, remains empty
    void drawSkyAndCelestialBodies(Renderer& renderer);


private:
    GameContext* _context;
    FastNoiseLite _noise;
    FastNoiseLite _skyNoise;
    
    float _animationOffsetX = 0.0f; 
    float _sunRayAnimationPhase = 0.0f;
    unsigned long _lastSunRayUpdateTime = 0;

    // --- Object Pooling ---
    static constexpr int MAX_TREES = 6;
    static constexpr int MAX_ROCKS = 4;
    static constexpr int MAX_FLOWERS = 4;
    static constexpr int MAX_HERBS = 8;
    static constexpr int MAX_LAKES = 2;

    TreeObject _treePool[MAX_TREES];
    RockObject _rockPool[MAX_ROCKS];
    FlowerObject _flowerPool[MAX_FLOWERS];
    HerbObject _herbPool[MAX_HERBS];
    LakeObject _lakePool[MAX_LAKES];

    std::vector<SceneObject*> _activeSceneObjects;
    
    // Constellation data
    uint32_t _currentGeneratedDay = 0xFFFFFFFF;
    std::array<int, 3> _chosenConstellationIndices;
    std::array<Rect, 3> _constellationPositions;
    uint8_t _chosenConstellationCount = 0;
    std::array<ConstellationPoint, 30> _stars; // Pre-calculated star positions
    uint8_t _starCount = 0;
    std::array<int8_t, SCREEN_WIDTH> _groundOffsets; // Pre-calculated ground line offsets

    // Cached celestial state (updated during update() to avoid per-frame math)
    float _cachedTimeOfDay = 0.25f;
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

    void generateSceneObjects(const Rect& charHomeRect);
    void generateNightSky(uint32_t inGameDay);
    
    float getTimeOfDay();
    
    static float lerp(float a, float b, float t);
    static bool intersects(const Rect& r1, const Rect& r2);
};

#endif // PROCEDURAL_BACKGROUND_H
