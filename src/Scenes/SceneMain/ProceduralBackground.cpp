#include "ProceduralBackground.h"
#include "FastNoiseLite.h"
#include <U8g2lib.h>
#include <cmath>
#include "DebugUtils.h"
#include "../../GameStats.h"
#include "Renderer.h"
#include <algorithm> // For std::sort
#include "../../Helper/TrigUtils.h"
#include "../../Helper/FastDraw.h"
#include "../../Helper/CircleLUT.h"
#include "../../Helper/Geometry.h"
#include "../../GlobalMappings.h"

namespace { // Anonymous namespace for local helper constants

    // --- General ---
    // TWO_PI_F is now in GlobalMappings.h

    // --- AGE REQUIREMENTS (Set to 0 for dev/debug) ---
    constexpr int TREE_AGE_REQUIREMENT   = 0;
    constexpr int HERB_AGE_REQUIREMENT   = 0;
    constexpr int ROCK_AGE_REQUIREMENT   = 0;
    constexpr int FLOWER_AGE_REQUIREMENT = 0;
    constexpr int LAKE_AGE_REQUIREMENT   = 0;
    
    // --- Object Generation Parameters ---
    constexpr float OBJECT_PLACEMENT_THRESHOLD = 0.55f; // Density control
    constexpr int MAX_PLACEMENT_RETRIES = 5;
    
    constexpr float TREE_TYPE_THRESHOLD   = 0.35f;  // 35%
    constexpr float ROCK_TYPE_THRESHOLD   = 0.55f;  // 20%
    constexpr float FLOWER_TYPE_THRESHOLD = 0.75f;  // 20%
                                                  // Remaining 25% are herbs

    constexpr float MIN_DEPTH_FACTOR = 0.1f;
    constexpr float MIN_SCALE = 0.4f;
    constexpr float MAX_SCALE = 1.2f;

    // --- Constellation Definitions (6 hardcoded constellations) ---
    const ConstellationPoint CONSTELLATION_1[] = {{0,0,0.0f}, {3,4,0.0f}, {8,2,0.0f}, {12,5,0.0f}};
    const ConstellationPoint CONSTELLATION_2[] = {{0,5,0.0f}, {5,5,0.0f}, {2,2,0.0f}, {6,0,0.0f}};
    const ConstellationPoint CONSTELLATION_3[] = {{2,0,0.0f}, {0,6,0.0f}, {5,8,0.0f}, {8,4,0.0f}};
    const ConstellationPoint CONSTELLATION_4[] = {{0,0,0.0f}, {2,5,0.0f}, {7,7,0.0f}, {5,2,0.0f}, {10,3,0.0f}};
    const ConstellationPoint CONSTELLATION_5[] = {{10,0,0.0f}, {5,2,0.0f}, {0,0,0.0f}, {3,5,0.0f}};
    const ConstellationPoint CONSTELLATION_6[] = {{0,8,0.0f}, {3,4,0.0f}, {8,3,0.0f}, {11,0,0.0f}};
    constexpr std::array<const ConstellationPoint*, 6> ALL_CONSTELLATIONS = {
        CONSTELLATION_1, CONSTELLATION_2, CONSTELLATION_3, CONSTELLATION_4, CONSTELLATION_5, CONSTELLATION_6
    };
    const size_t CONSTELLATION_SIZES[] = {4, 4, 4, 5, 4, 4};

    // CircleLUT moved to Helper/CircleLUT.h

    static constexpr float computeStarPersistence(int x, int y) {
        return static_cast<float>((x * 37 + y * 17) % 100) / 100.0f;
    }

    // --- Drawing Helper Functions for Clipping ---
    
    // Draws a filled circle, clipping any part that is below clipY
    static void drawClippedFilledCircle(Renderer& renderer, int x, int y, int r, int clipY, float alpha = 1.0f) {
        U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
        if (!u8g2 || alpha <= 0.0f) return;

        FastDraw::init(u8g2);
        const int fbW = FastDraw::getWidth();
        const int fbH = FastDraw::getHeight();
        if (!FastDraw::getBuffer()) return;

        const int offX = renderer.getXOffset();
        const int offY = renderer.getYOffset();
        const uint16_t thresh1024 = (alpha < 1.0f) ? FastDraw::densityToThreshold1024(alpha) : 1024u;

        bool useLUT = (r <= 16);
        for (int i = -r; i <= r; i++) {
            int currentY = y + i;
            // Prevent drawing below the ground line OR above the screen (fixing wrap-around)
            if (currentY >= clipY || currentY < 0) {
                continue;
            }

            int halfWidth = useLUT ? CIRCLE_WIDTHS.widths[r][i + r] : static_cast<int>(TrigUtils::fastSqrt((float)(r * r - i * i)));

            if (alpha >= 1.0f) {
                // FIX: Added +1 to span the full diameter correctly (left, center, right)
                FastDraw::drawHLine(offX + x - halfWidth, offY + currentY, halfWidth * 2 + 1, DrawMode::Solid);
            } else {
                const int drawY = offY + currentY;
                if (drawY < 0 || drawY >= fbH) continue;
                const int logStart = std::max(0, offX + x - halfWidth);
                const int logEnd = std::min(fbW - 1, offX + x + halfWidth);
                if (logStart <= logEnd) {
                    uint8_t mask = 0;
                    uint8_t* dp = FastDraw::getRowPtrAndMask(drawY, mask) + ((fbW - 1) - logStart);
                    int pixelX = logStart - offX;
                    for (int px = logStart; px <= logEnd; ++px) {
                        if (FastDraw::spatialDither1024(pixelX, currentY, thresh1024)) {
                            *dp |= mask;
                        }
                        ++pixelX;
                        --dp;
                    }
                }
            }
        }
    }

    // Draws a line, clipping any part that is below clipY or off-screen
    static void drawClippedLine(Renderer& renderer, int x1, int y1, int x2, int y2, int clipY) {
        // Use Cohen-Sutherland to properly clip the line to screen bounds AND the ground line
        if (Geometry::clipLine(x1, y1, x2, y2, 0, 0, renderer.getWidth() - 1, clipY - 1)) {
            U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
            if (u8g2) {
                u8g2->drawLine(renderer.getXOffset() + x1, renderer.getYOffset() + y1, 
                               renderer.getXOffset() + x2, renderer.getYOffset() + y2);
            }
        }
    }
}

// Definition for the static helper function
float ProceduralBackground::lerp(float a, float b, float t) {
    return a + t * (b - a);
}

bool ProceduralBackground::intersects(const Rect& r1, const Rect& r2) {
    return (r1.x < r2.x + r2.w &&
            r1.x + r1.w > r2.x &&
            r1.y < r2.y + r2.h &&
            r1.y + r1.h > r2.y);
}


ProceduralBackground::ProceduralBackground() : _context(nullptr) {
}

ProceduralBackground::ProceduralBackground(GameContext& context) : ProceduralBackground() {
    _context = &context;
}

void ProceduralBackground::init(GameContext& context, const Rect& charHomeRect) {
    _context = &context;
    if (!_context->gameStats || !_context->renderer) {
        debugPrint(DebugFeature::SCENES, "ProceduralBackground Error: GameStats or Renderer not available during init.");
        return;
    }
    
    uint32_t seed = _context->gameStats->backgroundSeed;
    _sunRaysCacheValid = false;
    debugPrintf(DebugFeature::SCENES, "ProceduralBackground initialized with seed: %u\r\n", seed);

    // --- Pre-calculate Ground Line ---
    {
        FastNoiseLite groundNoise;
        groundNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
        groundNoise.SetSeed(seed);
        int width = std::min((int)SCREEN_WIDTH, _context->renderer->getWidth());
        for (int x = 0; x < width; ++x) {
            float heightOffset = groundNoise.GetNoise(x * 0.1f, 0.0f) * 3.0f;
            _groundOffsets[x] = static_cast<int8_t>(heightOffset);
        }
    }
    
    // Generate the trees, rocks, flowers, and lakes for the background
    generateSceneObjects(charHomeRect);
}

void ProceduralBackground::generateSceneObjects(const Rect& charHomeRect) {
    _activeSceneObjectCount = 0;
    if (!_context || !_context->renderer || !_context->gameStats) return;

    int screenW = _context->renderer->getWidth();
    int screenH = _context->renderer->getHeight();
    const int groundBaseY = screenH / 3;
    int virtualWorldWidth = screenW;
    unsigned int currentAge = _context->gameStats->age;
    
    debugPrintf(DebugFeature::SCENES, "Generating procedural objects (pooled) for age %u...\r\n", currentAge);
    
    FastNoiseLite placementNoise;
    placementNoise.SetSeed(_context->gameStats->backgroundSeed + 2);
    placementNoise.SetNoiseType(FastNoiseLite::NoiseType_Value);
    
    // --- Generate Lakes ---
    int lakesPlaced = 0;
    if (currentAge >= LAKE_AGE_REQUIREMENT) {
        int numLakesTarget = static_cast<int>((placementNoise.GetNoise(1000.0f, 1000.0f) + 1.0f) * 1.5f);
        if (numLakesTarget > MAX_LAKES) numLakesTarget = MAX_LAKES;
        
        for (int i = 0; i < numLakesTarget && lakesPlaced < MAX_LAKES; ++i) {
            float x = (placementNoise.GetNoise((float)i * 50.f, 50.f) + 1.0f) * 0.5f * virtualWorldWidth;
            float scale = lerp(0.8f, 1.2f, (placementNoise.GetNoise(x, 55.f) + 1.0f) * 0.5f);
            float depth = lerp(0.0f, 0.2f, (placementNoise.GetNoise(x, 60.f) + 1.0f) * 0.5f);
            
            _lakePool[lakesPlaced].init(x, 0, depth, scale);
            if (_activeSceneObjectCount < MAX_SCENE_OBJECTS) {
                _activeSceneObjects[_activeSceneObjectCount++] = &_lakePool[lakesPlaced];
            }
            lakesPlaced++;
        }
    }

    // --- Generate Ground Objects ---
    placementNoise.SetFrequency(0.1f);
    int treesPlaced = 0;
    int rocksPlaced = 0;
    int flowersPlaced = 0;
    int herbsPlaced = 0;

    for (int x = 0; x < virtualWorldWidth; x += 8) {
        float placementValue = (placementNoise.GetNoise((float)x, 1.0f) + 1.0f) * 0.5f;

        if (placementValue > OBJECT_PLACEMENT_THRESHOLD) {
            float objectTypeNoise = (placementNoise.GetNoise((float)x, 20.0f) + 1.0f) * 0.5f;
            
            SceneObject* tempObject = nullptr;

            float initialX = x + (placementNoise.GetNoise((float)x, 80.0f) * 8.0f);
            float initialDepth = lerp(MIN_DEPTH_FACTOR, 1.0f, (placementNoise.GetNoise((float)x, 40.0f) + 1.0f) * 0.5f);
            float initialScale = lerp(MIN_SCALE, MAX_SCALE, (placementNoise.GetNoise((float)x, 60.0f) + 1.0f) * 0.5f);

            if (objectTypeNoise < TREE_TYPE_THRESHOLD && currentAge >= TREE_AGE_REQUIREMENT) {
                if (treesPlaced < MAX_TREES) {
                    _treePool[treesPlaced].init(initialX, 0, initialDepth, initialScale);
                    tempObject = &_treePool[treesPlaced];
                }
            } else if (objectTypeNoise < ROCK_TYPE_THRESHOLD && currentAge >= ROCK_AGE_REQUIREMENT) {
                if (rocksPlaced < MAX_ROCKS) {
                    _rockPool[rocksPlaced].init(initialX, 0, initialDepth, initialScale);
                    tempObject = &_rockPool[rocksPlaced];
                }
            } else if (objectTypeNoise < FLOWER_TYPE_THRESHOLD && currentAge >= FLOWER_AGE_REQUIREMENT) {
                if (flowersPlaced < MAX_FLOWERS) {
                    _flowerPool[flowersPlaced].init(initialX, 0, initialDepth, initialScale);
                    tempObject = &_flowerPool[flowersPlaced];
                }
            } else if (currentAge >= HERB_AGE_REQUIREMENT) {
                if (herbsPlaced < MAX_HERBS) {
                    _herbPool[herbsPlaced].init(initialX, 0, initialDepth, initialScale);
                    tempObject = &_herbPool[herbsPlaced];
                }
            }

            if (tempObject) {
                for (int retry = 0; retry < MAX_PLACEMENT_RETRIES; ++retry) {
                    int screenY = groundBaseY + (tempObject->depth * (screenH - groundBaseY));
                    int obj_x, obj_y, obj_w, obj_h;
                    tempObject->getBoundingBox(tempObject->x, screenY, obj_x, obj_y, obj_w, obj_h);
                    Rect objRect = {.x = obj_x, .y = obj_y, .w = obj_w, .h = obj_h};

                    if (!intersects(objRect, charHomeRect)) {
                        if (_activeSceneObjectCount < MAX_SCENE_OBJECTS) {
                            _activeSceneObjects[_activeSceneObjectCount++] = tempObject;
                            if (tempObject == &_treePool[treesPlaced]) treesPlaced++;
                            else if (tempObject == &_rockPool[rocksPlaced]) rocksPlaced++;
                            else if (tempObject == &_flowerPool[flowersPlaced]) flowersPlaced++;
                            else if (tempObject == &_herbPool[herbsPlaced]) herbsPlaced++;
                        }
                        
                        break;
                    } else {
                        tempObject->x = (placementNoise.GetNoise((float)x, (float)retry * 10.0f + 100.0f) + 1.0f) * 0.5f * screenW;
                        tempObject->depth = lerp(MIN_DEPTH_FACTOR, 1.0f, (placementNoise.GetNoise((float)x, (float)retry * 10.0f + 110.0f) + 1.0f) * 0.5f);
                    }
                }
            }
        }
    }

    std::sort(_activeSceneObjects.begin(), _activeSceneObjects.begin() + _activeSceneObjectCount, [](SceneObject* a, SceneObject* b) {
        return a->depth < b->depth;
    });

    debugPrintf(DebugFeature::SCENES, "Generated %u final procedural objects using pools.\r\n", static_cast<unsigned int>(_activeSceneObjectCount));
}

void ProceduralBackground::generateNightSky(uint32_t inGameDay) {
    if (!_context || !_context->gameStats || !_context->renderer) return;

    uint32_t baseSeed = _context->gameStats->backgroundSeed;
    uint32_t dailySeed = baseSeed + (inGameDay * 1337);

    // Use FastRNG for deterministic but uniform distribution across the sky
    FastRNG skyRNG(dailySeed);

    int screenW = _context->renderer->getWidth();
    int screenH = _context->renderer->getHeight();
    const int groundBaseY = screenH / 3;

    // --- Generate Stars ---
    _starCount = 0;
    for (int i = 0; i < 30; ++i) {
        int x = skyRNG.next(0, screenW);
        int y = skyRNG.next(0, groundBaseY);
        float p = computeStarPersistence(x, y);
        if (_starCount < _stars.size()) {
            _stars[_starCount++] = {.x = x, .y = y, .persistence = p};
        }
    }

    // --- Generate Constellations ---
    _chosenConstellationCount = skyRNG.next(0, 3); // 0, 1 or 2
    int skyHeight = groundBaseY - 10;
    
    for (int i = 0; i < _chosenConstellationCount; ++i) {
        const int idx = skyRNG.next(0, 6);
        const Rect pos = {.x = static_cast<int>(skyRNG.next(0, screenW - 20)), .y = static_cast<int>(skyRNG.next(0, skyHeight)), .w = 20, .h = 15};
        _chosenConstellationIndices[i] = idx;
        _constellationPositions[i] = pos;
        const ConstellationPoint* pts = ALL_CONSTELLATIONS[idx];
        const size_t nPts = std::min(CONSTELLATION_SIZES[idx], MAX_CONSTELLATION_POINTS);
        for (size_t j = 0; j < nPts; ++j) {
            _constellationNodePersistence[i][j] = computeStarPersistence(pos.x + pts[j].x, pos.y + pts[j].y);
        }
    }

    debugPrintf(DebugFeature::SCENES, "Regenerated sky for in-game day %u (Seed: %u)\r\n", inGameDay, dailySeed);
}

void ProceduralBackground::update(unsigned long currentTime, float windFactor) {
    // --- Day Change Logic ---
    if (_context && _context->gameStats) {
        unsigned long totalRuntimeMs = _context->gameStats->getActiveRuntimeMs();
        
        // Shift the calculation by half a day so the "sky day index" changes at noon (0.5) 
        // rather than midnight (0.0). This ensures the night sky (dusk to dawn) 
        // remains exactly the same and fully supports immediate slider updates backwards/forwards.
        uint32_t skyDay = (uint32_t)((totalRuntimeMs + (GAME_DAY_DURATION_MS / 2)) / GAME_DAY_DURATION_MS);
        
        if (skyDay != _currentGeneratedDay) {
            generateNightSky(skyDay);
            _currentGeneratedDay = skyDay;
        }
    }

    // --- Ray Animation ---
    if(currentTime - _lastSunRayUpdateTime > 50) {
        _sunRayAnimationPhase += 0.025f; // Animation speed
        if (_sunRayAnimationPhase > TWO_PI_F) _sunRayAnimationPhase -= TWO_PI_F;
        _lastSunRayUpdateTime = currentTime;
    }

    // --- Celestial Cache (compute expensive trig and state once per update frame) ---
    float timeOfDay = getTimeOfDay();

    const int screenW_val = (_context && _context->renderer) ? _context->renderer->getWidth() : SCREEN_WIDTH;
    const int screenH_val = (_context && _context->renderer) ? _context->renderer->getHeight() : SCREEN_HEIGHT;
    const int groundBaseY = screenH_val / 3;
    const int centerX = screenW_val / 2;
    const int centerY = groundBaseY;
    const float radiusX = static_cast<float>(screenW_val) / 2.0f;
    const float radiusY = static_cast<float>(groundBaseY);

    // Sun trajectory
    float cycleAngle = timeOfDay * TWO_PI_F;
    float sunAngle = cycleAngle - (PI_F / 2.0f);
    _cachedSunX = centerX - (int)roundf(TrigUtils::fastCos(sunAngle) * radiusX);
    _cachedSunY = centerY - (int)roundf(TrigUtils::fastSin(sunAngle) * radiusY);

    // Moon trajectory
    uint32_t currentSkyDay = (_currentGeneratedDay != 0xFFFFFFFF) ? _currentGeneratedDay : 0;
    float lunarPhaseFraction = (float)(currentSkyDay % 28) / 28.0f;
    float nightProgress = 0.0f;
    if (timeOfDay >= 0.75f) {
        nightProgress = (timeOfDay - 0.75f) * 2.5f;
    } else if (timeOfDay <= 0.15f) {
        nightProgress = (timeOfDay + 0.25f) * 2.5f;
    } else {
        nightProgress = (timeOfDay > 0.5f) ? 0.0f : 1.0f; 
    }
    float startAngle = 40.0f * (PI_F / 180.0f);
    float endAngle   = 160.0f * (PI_F / 180.0f);
    float moonOffset = (lunarPhaseFraction * (PI_F / 6.0f)) - (PI_F / 12.0f);
    float moonAngle = startAngle + (nightProgress * (endAngle - startAngle)) + moonOffset;
    _cachedMoonX = centerX - (int)roundf(TrigUtils::fastCos(moonAngle) * radiusX);
    _cachedMoonY = centerY - (int)roundf(TrigUtils::fastSin(moonAngle) * radiusY);

    // Moon alpha
    if (timeOfDay > 0.79f || timeOfDay < 0.15f) {
        _cachedMoonAlpha = 1.0f;
    } else if (timeOfDay >= 0.75f && timeOfDay <= 0.79f) {
        _cachedMoonAlpha = (timeOfDay - 0.75f) * 25.0f;
    } else if (timeOfDay >= 0.15f && timeOfDay <= 0.19f) {
        _cachedMoonAlpha = 1.0f - ((timeOfDay - 0.15f) * 25.0f);
    } else {
        _cachedMoonAlpha = 0.0f;
    }

    // Stars & constellations visibility
    _cachedStarVisibility = GameMath::getNightDarknessFactor(timeOfDay);

    // Glare calculations
    float distToHorizon = fabsf((float)_cachedSunY - (float)groundBaseY);
    if (distToHorizon < 12.0f && timeOfDay > 0.2f && timeOfDay < 0.8f) {
        _cachedGlareIntensity = 1.0f - (distToHorizon * (1.0f / 12.0f));
        _cachedGlareWidth = (int)(25.0f * _cachedGlareIntensity);
        _cachedInvGlareWidth = (_cachedGlareWidth > 0) ? (1.0f / (float)_cachedGlareWidth) : 0.0f;
    } else {
        _cachedGlareIntensity = 0.0f;
        _cachedGlareWidth = 0;
        _cachedInvGlareWidth = 0.0f;
    }

    _cachedIsSunny = (_context && _context->gameStats && _context->gameStats->currentWeather == WeatherType::SUNNY);
    if (_cachedIsSunny) {
        float sunProgress = (timeOfDay - 0.25f) * 2.0f;
        sunProgress = std::max(0.0f, std::min(1.0f, sunProgress));
        if (sunProgress <= 0.5f) {
            _cachedRayScale = 0.1f + (sunProgress * 2.0f) * 0.9f; 
        } else {
            _cachedRayScale = 1.0f - ((sunProgress - 0.5f) * 2.0f);
        }
        if (_cachedRayScale < 0.0f) _cachedRayScale = 0.0f;
    } else {
        _cachedRayScale = 0.0f;
    }

    if (!_context || !_context->renderer) return;
    int screenW = _context->renderer->getWidth();
    const int sunScreenH = _context->renderer->getHeight();
    const int sunGroundBaseY = sunScreenH / 3;
    const bool sunVisible = (_cachedSunY - SUN_RADIUS < sunGroundBaseY) &&
                            (_cachedSunX > -20 - SUN_RADIUS) &&
                            (_cachedSunX < screenW + 20 + SUN_RADIUS);
    if (sunVisible) {
        const bool needsRebuild = !_sunRaysCacheValid ||
                                  _cachedRaysIsSunny != _cachedIsSunny ||
                                  _cachedSunX != _cachedRaysSunX ||
                                  _cachedSunY != _cachedRaysSunY ||
                                  screenW != _cachedRaysWidth ||
                                  sunScreenH != _cachedRaysHeight ||
                                  (_cachedIsSunny && (_sunRayAnimationPhase != _cachedRaysPhase ||
                                                      _cachedRayScale != _cachedRaysScale));
        if (needsRebuild) {
            if (_cachedIsSunny) {
                const int sunInnerRadius = SUN_RADIUS + 2;
                const int sunOuterRadius = SUN_RADIUS + static_cast<int>(10.0f * _cachedRayScale);
                for (uint8_t i = 0; i < SUN_RAY_COUNT; ++i) {
                    const float angle = (TWO_PI_F / static_cast<float>(SUN_RAY_COUNT)) * i + _sunRayAnimationPhase;
                    const float rayLengthVariation = (2.0f * TrigUtils::fastSin(_sunRayAnimationPhase * 2.5f + i * 0.7f)) * _cachedRayScale;
                    const float outerLen = static_cast<float>(sunOuterRadius) + rayLengthVariation;
                    const float cosA = TrigUtils::fastCos(angle);
                    const float sinA = TrigUtils::fastSin(angle);

                    int x1 = _cachedSunX + static_cast<int>(roundf(cosA * sunInnerRadius));
                    int y1 = _cachedSunY + static_cast<int>(roundf(sinA * sunInnerRadius));
                    int x2 = _cachedSunX + static_cast<int>(roundf(cosA * outerLen));
                    int y2 = _cachedSunY + static_cast<int>(roundf(sinA * outerLen));

                    bool clippedIn = Geometry::clipLine(x1, y1, x2, y2, 0, 0, screenW - 1, sunGroundBaseY - 1);
                    _cachedSunRays[i] = {
                        static_cast<int16_t>(x1),
                        static_cast<int16_t>(y1),
                        static_cast<int16_t>(x2),
                        static_cast<int16_t>(y2),
                        clippedIn
                    };
                }
            } else {
                // Validated 8.1x faster on ESP32 (BenchPage32): cache non-SUNNY clipped rays
                static constexpr float rayCos[8] = {1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f, 0.0f, 0.7071f};
                static constexpr float raySin[8] = {0.0f, 0.7071f, 1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f};
                for (uint8_t i = 0; i < SUN_RAY_COUNT; ++i) {
                    int x1 = _cachedSunX + static_cast<int>(rayCos[i] * 7.0f);
                    int y1 = _cachedSunY + static_cast<int>(raySin[i] * 7.0f);
                    int x2 = _cachedSunX + static_cast<int>(rayCos[i] * 10.0f);
                    int y2 = _cachedSunY + static_cast<int>(raySin[i] * 10.0f);
                    bool clippedIn = Geometry::clipLine(x1, y1, x2, y2, 0, 0, screenW - 1, sunGroundBaseY - 1);
                    _cachedSunRays[i] = {
                        static_cast<int16_t>(x1),
                        static_cast<int16_t>(y1),
                        static_cast<int16_t>(x2),
                        static_cast<int16_t>(y2),
                        clippedIn
                    };
                }
            }
            _cachedRaysIsSunny = _cachedIsSunny;
            _cachedRaysSunX = _cachedSunX;
            _cachedRaysSunY = _cachedSunY;
            _cachedRaysPhase = _sunRayAnimationPhase;
            _cachedRaysScale = _cachedRayScale;
            _cachedRaysWidth = screenW;
            _cachedRaysHeight = sunScreenH;
            _sunRaysCacheValid = true;
        }
    } else {
        _sunRaysCacheValid = false;
    }

    for (uint8_t i = 0; i < _activeSceneObjectCount; ++i) {
        SceneObject* obj = _activeSceneObjects[i];
        float scrolledX = obj->x;
        if (scrolledX > -40 && scrolledX < screenW + 40) {
            obj->update(currentTime, windFactor); 
        }
    }
}

float ProceduralBackground::getTimeOfDay() {
    if (!_context || !_context->gameStats) return 0.25f;
    return _context->gameStats->getTimeOfDayFraction();
}

void ProceduralBackground::drawBackgroundLayers(Renderer& renderer) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2) return;
    
    int screenH = renderer.getHeight();
    const int groundBaseY = screenH / 3;

    FastDraw::init(u8g2);
    for (int x = 0; x < renderer.getWidth(); ++x) {
        int8_t heightOffset = 0;
        if (x < (int)_groundOffsets.size()) {
            heightOffset = _groundOffsets[x];
        }
        FastDraw::drawPixel(renderer.getXOffset() + x, renderer.getYOffset() + groundBaseY + heightOffset, DrawMode::Solid);
    }
    
    for (uint8_t i = 0; i < _activeSceneObjectCount; ++i) {
        SceneObject* obj = _activeSceneObjects[i];
        int screenX = static_cast<int>(roundf(obj->x));
        
        if (screenX > -40 && screenX < renderer.getWidth() + 40) {
            int viewportHeight = screenH - groundBaseY;
            int screenY = groundBaseY + (obj->depth * viewportHeight);
            obj->draw(renderer, screenX, screenY);
        }
    }
}

void ProceduralBackground::drawSkyAndCelestialBodies(Renderer& renderer) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2) return;
    int screenW = renderer.getWidth();
    int screenH = renderer.getHeight();
    const int groundBaseY = screenH / 3;
    
    int sunX = _cachedSunX;
    int sunY = _cachedSunY;
    const int sunRadius = SUN_RADIUS;

    int moonX = _cachedMoonX;
    int moonY = _cachedMoonY;
    const int moonRadius = 4;
    float moonAlpha = _cachedMoonAlpha;

    float starVisibility = _cachedStarVisibility;

    if (starVisibility > 0.0f) {
        FastDraw::init(u8g2);
        // Draw Stars with stable pseudo-random thresholding
        for (uint8_t i = 0; i < _starCount; ++i) {
            const auto& star = _stars[i];
            if (starVisibility > star.persistence) {
                FastDraw::drawPixel(renderer.getXOffset() + star.x, renderer.getYOffset() + star.y, DrawMode::Solid);
            }
        }

        // Draw Constellations with stable pseudo-random thresholding
        for (size_t i = 0; i < _chosenConstellationCount; ++i) {
            int idx = _chosenConstellationIndices[i];
            const auto& pos = _constellationPositions[i];
            const ConstellationPoint* points = ALL_CONSTELLATIONS[idx];
            size_t numPoints = CONSTELLATION_SIZES[idx];

            for (size_t j = 0; j < numPoints; ++j) {
                int px = pos.x + points[j].x;
                int py = pos.y + points[j].y;
                // Validated 4.0x faster on ESP32 (BenchPage32): precomputed persistence
                float nodePersistence = (j < MAX_CONSTELLATION_POINTS) ? _constellationNodePersistence[i][j] : computeStarPersistence(px, py);
                
                if (starVisibility > nodePersistence) {
                    FastDraw::drawPixel(renderer.getXOffset() + px, renderer.getYOffset() + py, DrawMode::Solid);
                }
                
                if (j > 0 && starVisibility > 0.5f) {
                    drawClippedLine(renderer, pos.x + points[j - 1].x, pos.y + points[j - 1].y,
                                    px, py, groundBaseY);
                }
            }
        }
    }
    
    // Draw Sun only if its top is above the ground, then clip
    if (sunY - sunRadius < groundBaseY && sunX > -20 - sunRadius && sunX < screenW + 20 + sunRadius) {
        drawClippedFilledCircle(renderer, sunX, sunY, sunRadius, groundBaseY);
        
        // Horizon Sun Glare Effect
        if (_cachedGlareIntensity > 0.0f) {
            FastDraw::init(u8g2);
            const int offX = renderer.getXOffset();
            const int offY = renderer.getYOffset();
            float glareIntensity = _cachedGlareIntensity;
            int glareWidth = _cachedGlareWidth;
            float invGlareWidth = _cachedInvGlareWidth;
            
            for (int x = sunX - glareWidth; x <= sunX + glareWidth; ++x) {
                if (x >= 0 && x < (int)_groundOffsets.size()) {
                    int groundY = groundBaseY + _groundOffsets[x];
                    float xDistRatio = fabsf(x - sunX) * invGlareWidth;
                    float drawProb = glareIntensity * (1.0f - xDistRatio);
                    
                    float hash = FastDraw::spatialDither01(x, groundY);
                    if (hash < drawProb) {
                        FastDraw::drawPixel(offX + x, offY + groundY, DrawMode::Solid);
                        // Subtle spill-over light
                        if (hash < drawProb * 0.3f) {
                            FastDraw::drawPixel(offX + x, offY + groundY + 1, DrawMode::Solid);
                        }
                    }
                }
            }
        }

        if (_sunRaysCacheValid) {
            const int offX = renderer.getXOffset();
            const int offY = renderer.getYOffset();
            for (uint8_t i = 0; i < SUN_RAY_COUNT; ++i) {
                const SunRaySegment& seg = _cachedSunRays[i];
                if (seg.active) {
                    u8g2->drawLine(offX + seg.x1, offY + seg.y1, offX + seg.x2, offY + seg.y2);
                }
            }
        }
    }

    // Draw Moon using spatial dithering for the fade effect.
    if (moonAlpha > 0.0f && moonY - moonRadius < groundBaseY && moonX > -20 - moonRadius && moonX < screenW + 20 + moonRadius) {
        drawClippedFilledCircle(renderer, moonX, moonY, moonRadius, groundBaseY, moonAlpha);
    }
}