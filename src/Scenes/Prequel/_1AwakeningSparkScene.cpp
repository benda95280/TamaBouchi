#include "_1AwakeningSparkScene.h"
#include "SceneManager.h"
#include "InputManager.h" // For registerInputCallback
#include "Renderer.h"
#include "GameStats.h"
#include "Localization.h"
#include <cmath>
#include "../../Helper/EffectsManager.h"
#include "../../DebugUtils.h"
#include "DialogKeys.h"
#include "../../Helper/Geometry.h"
#include "../../Helper/TrigUtils.h"
#include "../../Helper/PhysicsUtils.h"
#include "../../Helper/FastDraw.h"
#include "../../ParticleSystem.h"
#include "../../GlobalMappings.h"

_1AwakeningSparkScene::_1AwakeningSparkScene() {
    _pulseNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    _pulseNoise.SetFrequency(0.2f);
    _pulseNoise.SetSeed(FastRNG::fallback().next(10000u));
    debugPrint(DebugFeature::SCENES, "_1AwakeningSparkScene constructor");
}

_1AwakeningSparkScene::~_1AwakeningSparkScene() {
    debugPrint(DebugFeature::SCENES, "_1AwakeningSparkScene destroyed");
}

void _1AwakeningSparkScene::onSceneInit() {
    debugPrint(DebugFeature::SCENES, "_1AwakeningSparkScene::init");

    // Pre-compute noise map for performance
    {
        FastNoiseLite nebulaNoise;
        nebulaNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2S);
        nebulaNoise.SetFrequency(0.035f);
        nebulaNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        nebulaNoise.SetFractalOctaves(2);
        nebulaNoise.SetFractalLacunarity(2.0f);
        nebulaNoise.SetFractalGain(0.5f);
        _noiseCache.precompute(nebulaNoise);
    }
}

void _1AwakeningSparkScene::registerSceneInputs() {
    registerDualInput(EDGE_Button::LEFT, EDGE_Button::UP, EDGE_Event::PRESS, [this](){ this->onButton1Press(); }, DLG_KEY_UP);
    registerDualInput(EDGE_Button::LEFT, EDGE_Button::UP, EDGE_Event::RELEASE, [this](){ this->onButton1Release(); }, DLG_KEY_NONE);
    registerDualInput(EDGE_Button::RIGHT, EDGE_Button::DOWN, EDGE_Event::CLICK, [this](){ this->onButton2Click(); }, DLG_KEY_DOWN);
    registerInput(EDGE_Button::OK, EDGE_Event::CLICK, [this](){ this->onButton3Click(); });
    registerCancelLongPress();
}

void _1AwakeningSparkScene::onSceneEnter() {
    debugPrint(DebugFeature::SCENES, "_1AwakeningSparkScene::onEnter");
    _instructionsShown = false;
    _sparkIsInNebula = false;
    _currentDifficultyLevel = 0;

    Renderer& r = *_gameContext->renderer;
    _sparkX = r.getWidth() / 2.0f;
    _sparkY = r.getHeight() / 2.0f;
    _sparkEnergy = 0.0f; _isAttracting = false; _isPulsing = false;
    _sparkCoreAnimCounter = 0; _anyQuantaUnderSpark = false;
    _noiseOffsetX = _gameContext->rng.nextFloat(0.0f, 100.0f); _noiseOffsetY = _gameContext->rng.nextFloat(0.0f, 100.0f);

    for(int i=0; i < MAX_QUANTA; ++i) { _quantaPool[i].active = false; _quantaPool[i].clusterId = -1; _quantaPool[i].isClusterLead = false; }
    _potentialClusterCount = 0;
    _overlapMask.fill(0);
    _nextClusterId = 0;
    _lastQuantaSpawnTime = millis(); for(int i=0; i<5; ++i) spawnQuanta();
    for(int i=0; i < MAX_BAD_QUANTA; ++i) { _badQuantaPool[i].active = false; }
    _lastBadQuantaSpawnTime = millis() + BAD_QUANTA_BASE_MIN_SPAWN_INTERVAL_MS;
    if (getParticleSystem()) getParticleSystem()->reset();
    showInstructionLines({
        StringKey::PREQUEL_STAGE1_INST_LINE1,
        StringKey::PREQUEL_STAGE1_INST_LINE2,
        StringKey::PREQUEL_STAGE1_INST_LINE3,
        StringKey::PREQUEL_STAGE1_INST_LINE4
    });
}

void _1AwakeningSparkScene::onSceneExit() {
    debugPrint(DebugFeature::SCENES, "_1AwakeningSparkScene::onExit");
    if (getParticleSystem()) getParticleSystem()->reset();
}

void _1AwakeningSparkScene::spawnQuanta() {
    Renderer& r = *_gameContext->renderer;
    FastRNG& rng = _gameContext->rng;
    for (int i = 0; i < MAX_QUANTA; ++i) {
        if (!_quantaPool[i].active) {
            _quantaPool[i].active = true;
            _quantaPool[i].x = static_cast<float>(rng.next(0, r.getWidth()));
            int maxSpawnY = std::max(1, r.getHeight() - 8);
            _quantaPool[i].y = static_cast<float>(rng.next(0, maxSpawnY));
            _quantaPool[i].size = rng.next(1, 3);
            if (_quantaPool[i].size == 1) _quantaPool[i].actualRadius = 0.30f;
            else _quantaPool[i].actualRadius = 0.60f;
            float dx_check = _sparkX - _quantaPool[i].x;
            float dy_check = _sparkY - _quantaPool[i].y;
            float distSq_check = dx_check*dx_check + dy_check*dy_check;
            float threshold_check = _sparkSize + _quantaPool[i].actualRadius + 5.0f;
            if (distSq_check < threshold_check * threshold_check) {
                _quantaPool[i].active = false; continue;
            }
            _quantaPool[i].spawnTime = millis();
            _quantaPool[i].lastPulseTime = _quantaPool[i].spawnTime + rng.next(0, (int)(QUANTA_PULSE_INTERVAL_MS / 2.0f));
            _quantaPool[i].pulseIncreasing = true; _quantaPool[i].currentPulseSize = 0.0f;
            _quantaPool[i].isInvertedDraw = false; _quantaPool[i].clusterId = -1; _quantaPool[i].isClusterLead = false;
            _quantaPool[i].vx = 0; _quantaPool[i].vy = 0;
            _quantaPool[i].nextMoveTime = _quantaPool[i].spawnTime + rng.next(static_cast<int32_t>(QUANTA_MIN_MOVE_INTERVAL_MS), static_cast<int32_t>(QUANTA_MAX_MOVE_INTERVAL_MS) + 1);
            break;
        }
    }
}

void _1AwakeningSparkScene::updateQuanta(unsigned long currentTime, float dtFactor) {
    _anyQuantaUnderSpark = false;
    float clusterFollowAlpha = std::min(0.1f * dtFactor, 1.0f);
    for (int i = 0; i < MAX_QUANTA; ++i) {
        if (_quantaPool[i].active) {
            if (currentTime - _quantaPool[i].spawnTime > QUANTA_LIFETIME_MS) { _quantaPool[i].active = false; continue; }
            if (currentTime >= _quantaPool[i].nextMoveTime) {
                FastRNG& rng = _gameContext->rng;
                float angle = static_cast<float>(rng.next(360u)) * DEG_TO_RAD_F;
                float speed = QUANTA_MAX_SPEED * rng.nextFloat(0.5f, 1.0f);
                _quantaPool[i].vx = TrigUtils::fastCos(angle) * speed; _quantaPool[i].vy = TrigUtils::fastSin(angle) * speed;
                _quantaPool[i].nextMoveTime = currentTime + rng.next(static_cast<int32_t>(QUANTA_MIN_MOVE_INTERVAL_MS), static_cast<int32_t>(QUANTA_MAX_MOVE_INTERVAL_MS) + 1);
            }
            Renderer& r = *_gameContext->renderer;
            PhysicsUtils::applyVelocityAndBounce(_quantaPool[i].x, _quantaPool[i].y, _quantaPool[i].vx, _quantaPool[i].vy, {0, 0, (float)r.getWidth(), (float)r.getHeight()}, 0.5f, dtFactor);
            if (currentTime - _quantaPool[i].lastPulseTime > QUANTA_PULSE_INTERVAL_MS / 2) {
                _quantaPool[i].lastPulseTime = currentTime; _quantaPool[i].pulseIncreasing = !_quantaPool[i].pulseIncreasing;
            }
            float pulseCycleProgress = (float)(currentTime - _quantaPool[i].lastPulseTime) / (QUANTA_PULSE_INTERVAL_MS/2.0f);
            pulseCycleProgress = std::max(0.0f, std::min(1.0f, pulseCycleProgress));
            if (_quantaPool[i].pulseIncreasing) { _quantaPool[i].currentPulseSize = QUANTA_PULSE_MAX_ADDITIONAL_SIZE * pulseCycleProgress; } 
            else { _quantaPool[i].currentPulseSize = QUANTA_PULSE_MAX_ADDITIONAL_SIZE * (1.0f - pulseCycleProgress); }
            float dx_to_spark = _sparkX - _quantaPool[i].x; float dy_to_spark = _sparkY - _quantaPool[i].y;
            float dist_to_spark_sq = dx_to_spark * dx_to_spark + dy_to_spark * dy_to_spark;
            float sparkRadius = static_cast<float>(getCurrentSparkDisplaySize());
            float overlap_radius_sq = (sparkRadius + _quantaPool[i].actualRadius + 0.5f) * (sparkRadius + _quantaPool[i].actualRadius + 0.5f);
            _quantaPool[i].isInvertedDraw = (dist_to_spark_sq < overlap_radius_sq);
            if(_quantaPool[i].isInvertedDraw) _anyQuantaUnderSpark = true;
            if (_isAttracting) {
                float dx_att = _sparkX - _quantaPool[i].x; float dy_att = _sparkY - _quantaPool[i].y;
                float distSq_att = dx_att * dx_att + dy_att * dy_att;
                if (distSq_att < ATTRACT_RADIUS * ATTRACT_RADIUS && distSq_att > 0.01f) {
                    float invDist = TrigUtils::fastInvSqrt(distSq_att);
                    if (_quantaPool[i].clusterId == -1 || _quantaPool[i].isClusterLead) {
                        float moveX = (dx_att * invDist) * ATTRACT_STRENGTH * dtFactor; float moveY = (dy_att * invDist) * ATTRACT_STRENGTH * dtFactor;
                        _quantaPool[i].x += moveX; _quantaPool[i].y += moveY;
                        if (_quantaPool[i].isClusterLead) {
                            for (int j = 0; j < MAX_QUANTA; ++j) {
                                if (i != j && _quantaPool[j].active && _quantaPool[j].clusterId == _quantaPool[i].clusterId) {
                                    _quantaPool[j].x += moveX; _quantaPool[j].y += moveY;
                                }
                            }
                        }
                    }
                }
            }
            else if (_quantaPool[i].clusterId != -1 && !_quantaPool[i].isClusterLead) {
                for (int j = 0; j < MAX_QUANTA; ++j) {
                    if (_quantaPool[j].active && _quantaPool[j].isClusterLead && _quantaPool[j].clusterId == _quantaPool[i].clusterId) {
                        float targetX = _quantaPool[j].x + _quantaPool[i].targetClusterOffsetX;
                        float targetY = _quantaPool[j].y + _quantaPool[i].targetClusterOffsetY;
                        _quantaPool[i].x += (targetX - _quantaPool[i].x) * clusterFollowAlpha;
                        _quantaPool[i].y += (targetY - _quantaPool[i].y) * clusterFollowAlpha;
                        break;
                    }
                }
            }
        }
    }
}

void _1AwakeningSparkScene::updateClustering(unsigned long currentTime) {
    for (int i = 0; i < MAX_QUANTA; ++i) {
        if (!_quantaPool[i].active || _quantaPool[i].clusterId != -1) continue;
        const uint16_t rowMask = _overlapMask[i];
        for (int j = i + 1; j < MAX_QUANTA; ++j) {
            if (!_quantaPool[j].active || _quantaPool[j].clusterId != -1) continue;
            const uint16_t bit = static_cast<uint16_t>(1u << j);
            if ((rowMask & bit) != 0) continue; // O(1) duplicate check via bitmask
            float dx = _quantaPool[i].x - _quantaPool[j].x; float dy = _quantaPool[i].y - _quantaPool[j].y;
            float distSq = dx * dx + dy * dy; float touchRadius = _quantaPool[i].actualRadius + _quantaPool[j].actualRadius + 1.0f;
            if (distSq < touchRadius * touchRadius && _potentialClusterCount < MAX_POTENTIAL_CLUSTERS) {
                _potentialClusters[_potentialClusterCount++] = {.q1_idx = static_cast<uint8_t>(i), .q2_idx = static_cast<uint8_t>(j), .overlapStartTime = currentTime};
                _overlapMask[i] |= bit;
            }
        }
    }
    auto removePair = [this](uint8_t idx) {
        const auto& pc = _potentialClusters[idx];
        _overlapMask[pc.q1_idx] &= static_cast<uint16_t>(~(1u << pc.q2_idx));
        _potentialClusters[idx] = _potentialClusters[--_potentialClusterCount];
    };
    for (uint8_t i = 0; i < _potentialClusterCount; ) {
        uint8_t q1_idx = _potentialClusters[i].q1_idx; 
        uint8_t q2_idx = _potentialClusters[i].q2_idx;

        if (!_quantaPool[q1_idx].active || !_quantaPool[q2_idx].active || 
            _quantaPool[q1_idx].clusterId != -1 || _quantaPool[q2_idx].clusterId != -1) {
            removePair(i);
            continue;
        }

        float dx = _quantaPool[q1_idx].x - _quantaPool[q2_idx].x; 
        float dy = _quantaPool[q1_idx].y - _quantaPool[q2_idx].y;
        float distSq = dx*dx + dy*dy; 
        float touchRadius = _quantaPool[q1_idx].actualRadius + _quantaPool[q2_idx].actualRadius + 1.0f;

        if (distSq >= touchRadius * touchRadius) { 
            removePair(i);
            continue; 
        }

        if (currentTime - _potentialClusters[i].overlapStartTime >= CLUSTER_STICK_TIME_MS) {
            _quantaPool[q1_idx].clusterId = _nextClusterId; _quantaPool[q1_idx].isClusterLead = true;
            _quantaPool[q2_idx].clusterId = _nextClusterId; _quantaPool[q2_idx].isClusterLead = false;
            _quantaPool[q2_idx].targetClusterOffsetX = _quantaPool[q2_idx].x - _quantaPool[q1_idx].x;
            _quantaPool[q2_idx].targetClusterOffsetY = _quantaPool[q2_idx].y - _quantaPool[q1_idx].y;
            debugPrintf(DebugFeature::SCENES, "Cluster formed (ID %d) between Quanta %u and %u\r\n", _nextClusterId, q1_idx, q2_idx);
            _nextClusterId++; 
            removePair(i);
        } else { 
            i++; 
        }
    }
}

void _1AwakeningSparkScene::checkQuantaCollection() {
    float sparkRadius = static_cast<float>(getCurrentSparkDisplaySize());
    for (int i = 0; i < MAX_QUANTA; ++i) {
        if (_quantaPool[i].active) {
            float dx = _sparkX - _quantaPool[i].x; float dy = _sparkY - _quantaPool[i].y;
            float distSq = dx * dx + dy * dy; float collectionRadius = sparkRadius + _quantaPool[i].actualRadius + 0.5f;
            if (distSq < (collectionRadius * collectionRadius)) {
                float energyGain = 0.0f;
                float absorbX = _quantaPool[i].x; float absorbY = _quantaPool[i].y; int absorbSize = _quantaPool[i].size;
                if (_quantaPool[i].clusterId != -1) {
                    int cid = _quantaPool[i].clusterId;
                    int clusterMembersAbsorbed = 0;
                    for (int j = 0; j < MAX_QUANTA; ++j) {
                        if (_quantaPool[j].active && _quantaPool[j].clusterId == cid) {
                            energyGain += (_quantaPool[j].size == 1) ? ENERGY_PER_QUANTA_SIZE_1 : ENERGY_PER_QUANTA_SIZE_2;
                            if (j != i) {
                                triggerAbsorbEffect(_quantaPool[j].x, _quantaPool[j].y, _quantaPool[j].size);
                            }
                            _quantaPool[j].active = false;
                            clusterMembersAbsorbed++;
                        }
                    }
                    energyGain *= (1.0f + (clusterMembersAbsorbed - 1) * CLUSTER_BONUS_MULTIPLIER);
                    debugPrintf(DebugFeature::SCENES, "Cluster (ID %d) absorbed, %d members, total energy gain: %.1f\r\n",
                                cid, clusterMembersAbsorbed, static_cast<double>(energyGain));
                } else {
                    energyGain = (_quantaPool[i].size == 1) ? ENERGY_PER_QUANTA_SIZE_1 : ENERGY_PER_QUANTA_SIZE_2;
                    _quantaPool[i].active = false;
                }
                _sparkEnergy += energyGain; triggerAbsorbEffect(absorbX, absorbY, absorbSize);
                int newDifficultyLevel = (int)(_sparkEnergy / (ENERGY_TO_COLLECT / 5.0f));
                newDifficultyLevel = std::min(4, newDifficultyLevel);
                if (newDifficultyLevel > _currentDifficultyLevel) {
                    _currentDifficultyLevel = newDifficultyLevel;
                    debugPrintf(DebugFeature::SCENES, "Difficulty Increased to Level %d (%.1f / %.1f)\r\n",
                                _currentDifficultyLevel, static_cast<double>(_sparkEnergy), static_cast<double>(ENERGY_TO_COLLECT));

                }
                debugPrintf(DebugFeature::SCENES, "Energy collected! Current: %.1f / %.1f\r\n",
                            static_cast<double>(_sparkEnergy), static_cast<double>(ENERGY_TO_COLLECT));

                if (_sparkEnergy >= ENERGY_TO_COLLECT) { completeStage(); return; }
            }
        }
    }
}

void _1AwakeningSparkScene::onSceneUpdate(unsigned long deltaTime) {
    unsigned long currentTime = millis();

    if (getDialogBox()) getDialogBox()->update(currentTime);

    // Check if instructions are dismissed before running the game
    if (!_instructionsShown) return;

    if (getEffectsManager()) getEffectsManager()->update(currentTime);
    float currentBgScrollX = _baseBackgroundScrollSpeedX; float currentBgScrollY = _baseBackgroundScrollSpeedY;
    
    int shiftX = (int)(_noiseOffsetX * 50.0f);
    int shiftY = (int)(_noiseOffsetY * 50.0f);
    _sparkIsInNebula = (_noiseCache.get((int)(_sparkX / 2.0f) + shiftX, (int)(_sparkY / 2.0f) + shiftY) > 184);
    
    float dtFactor = (deltaTime > 0) ? std::min(static_cast<float>(deltaTime) / 33.333332f, 3.0f) : 1.0f;
    if (_sparkIsInNebula) { currentBgScrollX *= 0.4f; currentBgScrollY *= 0.4f; }
    _noiseOffsetX += currentBgScrollX * dtFactor; _noiseOffsetY += currentBgScrollY * dtFactor;
    Renderer& r = *_gameContext->renderer;
    
    // INCREASED SPARK SPEED (was 0.05f)
    FastRNG& rng = _gameContext->rng;
    _sparkX += (rng.nextFloat() - 0.5f) * 1.5f * dtFactor;
    _sparkY += (rng.nextFloat() - 0.5f) * 1.5f * dtFactor;
    
    _sparkX = std::max((float)_sparkSize, std::min((float)r.getWidth() - _sparkSize -1, _sparkX));
    _sparkY = std::max((float)_sparkSize, std::min((float)r.getHeight() - _sparkSize -1 - 8, _sparkY));
    if (currentTime - _lastQuantaSpawnTime > QUANTA_SPAWN_INTERVAL_MS) { spawnQuanta(); _lastQuantaSpawnTime = currentTime; }
    updateQuanta(currentTime, dtFactor); updateClustering(currentTime); updateBadQuanta(currentTime, dtFactor);
    unsigned long current_min_bad_spawn = BAD_QUANTA_BASE_MIN_SPAWN_INTERVAL_MS - (_currentDifficultyLevel * 1100); 
    unsigned long current_max_bad_spawn = BAD_QUANTA_BASE_MAX_SPAWN_INTERVAL_MS - (_currentDifficultyLevel * 1800); 
    current_min_bad_spawn = std::max(2500UL, current_min_bad_spawn); 
    current_max_bad_spawn = std::max(current_min_bad_spawn + 1500UL, current_max_bad_spawn); 
    if (currentTime - _lastBadQuantaSpawnTime > static_cast<unsigned long>(rng.next(static_cast<int32_t>(current_min_bad_spawn), static_cast<int32_t>(current_max_bad_spawn) + 1))) {
        spawnBadQuanta(); _lastBadQuantaSpawnTime = currentTime;
    }
    if (_isAttracting && (currentTime - _attractStartTime > ATTRACT_MAX_DURATION_MS)) { _isAttracting = false; debugPrint(DebugFeature::SCENES, "Attract timed out (max hold duration)."); }
    if (_isPulsing && currentTime - _pulseAnimStartTime >= PULSE_ANIM_DURATION_MS) { _isPulsing = false; }
    if (_isAttracting || _anyQuantaUnderSpark) { _sparkCoreAnimCounter++; }
    if (getParticleSystem()) { getParticleSystem()->update(currentTime, deltaTime); }
}

void _1AwakeningSparkScene::onSceneDraw(Renderer& renderer) {
    U8G2* u8g2 = _gameContext->display; // Use context
    int renderOffsetX = renderer.getXOffset(); int renderOffsetY = renderer.getYOffset();
    if (getEffectsManager()) { getEffectsManager()->applyEffectOffset(renderOffsetX, renderOffsetY); }
    
    // Performance optimization: use pre-calculated noise map
    int shiftX = (int)(_noiseOffsetX * 50.0f);
    int shiftY = (int)(_noiseOffsetY * 50.0f);

    FastDraw::init(u8g2);
    const int fbW = FastDraw::getWidth();
    const int fbH = FastDraw::getHeight();
    if (FastDraw::getBuffer()) {
        const int rW = renderer.getWidth();
        const int rH = renderer.getHeight();
        for (int y = 0; y < rH; y += 2) {
            const int drawY = renderOffsetY + y;
            if (drawY < 0 || drawY >= fbH) continue;
            uint8_t mask = 0;
            uint8_t* rowBase = FastDraw::getRowPtrAndMask(drawY, mask) + (fbW - 1);
            const int noiseY = (y >> 1) + shiftY;
            for (int x = 0; x < rW; x += 2) {
                if (_noiseCache.get((x >> 1) + shiftX, noiseY) > 184) {
                    const int drawX = renderOffsetX + x;
                    if (drawX >= 0 && drawX < fbW) {
                        rowBase[-drawX] |= mask;
                    }
                }
            }
        }
    }
    for (int i = 0; i < MAX_QUANTA; ++i) {
        if (_quantaPool[i].active) {
            float displayRadius = _quantaPool[i].actualRadius + _quantaPool[i].currentPulseSize;
            displayRadius = std::max(0.3f, displayRadius);
            int qx = renderOffsetX + (int)_quantaPool[i].x; int qy = renderOffsetY + (int)_quantaPool[i].y;
            if (_quantaPool[i].isInvertedDraw) {
                u8g2->setDrawColor(0);
                if (displayRadius < 0.6f) u8g2->drawPixel(qx, qy); else u8g2->drawDisc(qx, qy, (int)roundf(displayRadius));
                u8g2->setDrawColor(1);
            } else {
                if (displayRadius < 0.6f) u8g2->drawPixel(qx, qy); else u8g2->drawDisc(qx, qy, (int)roundf(displayRadius));
            }
            if (_quantaPool[i].clusterId != -1 && _quantaPool[i].isClusterLead) {
                u8g2->drawCircle(qx, qy, 2);
                for (int j = 0; j < MAX_QUANTA; ++j) {
                    if (i != j && _quantaPool[j].active && _quantaPool[j].clusterId == _quantaPool[i].clusterId) {
                        u8g2->drawLine(qx, qy, renderOffsetX + (int)_quantaPool[j].x, renderOffsetY + (int)_quantaPool[j].y);
                    }
                }
            }
        }
    }
    drawBadQuanta(renderer);
    int finalSparkDrawRadius = getCurrentSparkDisplaySize();
    u8g2->drawDisc(renderOffsetX + (int)_sparkX, renderOffsetY + (int)_sparkY, finalSparkDrawRadius);
    if (_anyQuantaUnderSpark || _isAttracting) {
        u8g2->setDrawColor(0);
        for (int k = 0; k < 2 + (_isAttracting ? 1 : 0) ; ++k) {
            int randXOffset = _gameContext->rng.next(-finalSparkDrawRadius / 2, finalSparkDrawRadius / 2 + 1) + (_sparkCoreAnimCounter % 3 -1);
            int randYOffset = _gameContext->rng.next(-finalSparkDrawRadius / 2, finalSparkDrawRadius / 2 + 1) + ((_sparkCoreAnimCounter+1) % 3 -1);
            float distSq_spark_check = (float)randXOffset*randXOffset + (float)randYOffset*randYOffset;
            float threshold_spark_check = finalSparkDrawRadius * 0.65f;
            if (distSq_spark_check < threshold_spark_check * threshold_spark_check) {
                 u8g2->drawPixel(renderOffsetX + (int)_sparkX + randXOffset, renderOffsetY + (int)_sparkY + randYOffset);
            }
        }
        u8g2->setDrawColor(1);
        if (_isAttracting) {
            float pulseProgress = (float)(millis() % 400) / 400.0f;
            int pulseSize = (int)(TrigUtils::fastSin(pulseProgress * TWO_PI_F) * 1.0f);
            u8g2->drawCircle(renderOffsetX + (int)_sparkX, renderOffsetY + (int)_sparkY, finalSparkDrawRadius + pulseSize + 2);
        }
    }
    if (_isPulsing) {
        unsigned long pulseElapsedTime = millis() - _pulseAnimStartTime; float pulseProgress = (float)pulseElapsedTime / PULSE_ANIM_DURATION_MS;
        if (pulseProgress <= 1.0f) {
            int basePulseRadius = finalSparkDrawRadius + (int)(PULSE_MAX_RADIUS * pulseProgress); u8g2->setDrawColor(1);
            const int waveSegments = 16; float lastX = -999, lastY = -999;
            for (int k = 0; k <= waveSegments; ++k) {
                float angle = (TWO_PI_F / waveSegments) * k;
                float noiseInputX = TrigUtils::fastCos(angle) * 2.5f + (float)pulseElapsedTime * 0.025f;
                float noiseInputY = TrigUtils::fastSin(angle) * 2.5f + (float)pulseElapsedTime * 0.025f;
                float waveOffset = _pulseNoise.GetNoise(noiseInputX, noiseInputY) * 3.0f * (1.0f - pulseProgress);
                float currentPulseRadius = basePulseRadius + waveOffset;
                currentPulseRadius = std::max((float)finalSparkDrawRadius + 1.0f, currentPulseRadius);
                float x = renderOffsetX + _sparkX + TrigUtils::fastCos(angle) * currentPulseRadius;
                float y = renderOffsetY + _sparkY + TrigUtils::fastSin(angle) * currentPulseRadius;
                if (k > 0) { 
                    int cx1 = (int)roundf(lastX);
                    int cy1 = (int)roundf(lastY);
                    int cx2 = (int)roundf(x);
                    int cy2 = (int)roundf(y);
                    if (Geometry::clipLine(cx1, cy1, cx2, cy2, 0, 0, u8g2->getDisplayWidth() - 1, u8g2->getDisplayHeight() - 1)) {
                        u8g2->drawLine(cx1, cy1, cx2, cy2); 
                    }
                }
                lastX = x; lastY = y;
            }
        }
    }
    if (getParticleSystem()) { getParticleSystem()->draw(); }
    drawProgressBar(renderer, _sparkEnergy / ENERGY_TO_COLLECT);
    if (getDialogBox() && getDialogBox()->isActive()) { getDialogBox()->draw(); }
}

void _1AwakeningSparkScene::applyPulseToBackground() {
    FastRNG& rng = _gameContext->rng;
    float angle = static_cast<float>(rng.next(360u)) * DEG_TO_RAD_F;
    float currentSpeed = TrigUtils::fastSqrt(_baseBackgroundScrollSpeedX * _baseBackgroundScrollSpeedX + _baseBackgroundScrollSpeedY * _baseBackgroundScrollSpeedY);
    if (currentSpeed < 0.001f) currentSpeed = 0.0025f;
    float speedMultiplier = rng.nextFloat(0.7f, 1.3f);
    _baseBackgroundScrollSpeedX = TrigUtils::fastCos(angle) * currentSpeed * speedMultiplier;
    _baseBackgroundScrollSpeedY = TrigUtils::fastSin(angle) * currentSpeed * speedMultiplier;
    _baseBackgroundScrollSpeedX = std::max(-0.008f, std::min(0.008f, _baseBackgroundScrollSpeedX));
    _baseBackgroundScrollSpeedY = std::max(-0.008f, std::min(0.008f, _baseBackgroundScrollSpeedY));
    debugPrintf(DebugFeature::SCENES, "Pulse changed bg scroll vector: new base dx:%.4f, dy:%.4f\r\n",
                static_cast<double>(_baseBackgroundScrollSpeedX), static_cast<double>(_baseBackgroundScrollSpeedY));
}

void _1AwakeningSparkScene::onButton1Press() {
    if (!_instructionsShown) return;
    debugPrint(DebugFeature::SCENES, "PrequelS1: Button 1 (Attract) PRESSED.");
    _isAttracting = true; _attractStartTime = millis(); _sparkCoreAnimCounter = 0;
}
void _1AwakeningSparkScene::onButton1Release() {
    if (!_instructionsShown && !(getDialogBox() && getDialogBox()->isActive())) return;
    debugPrint(DebugFeature::SCENES, "PrequelS1: Button 1 (Attract) RELEASED.");
    _isAttracting = false;
}
void _1AwakeningSparkScene::onButton2Click() {
    if (!_instructionsShown) return;
    debugPrint(DebugFeature::SCENES, "PrequelS1: Button 2 (Absorb) CLICKED."); checkQuantaCollection();
}
void _1AwakeningSparkScene::onButton3Click() {
    if (!_instructionsShown) return;

    if (_sparkEnergy < PULSE_ENERGY_COST) { 
        debugPrint(DebugFeature::SCENES, "PrequelS1: Not enough energy to pulse!"); 
        triggerScreenShake(); 
        if (getDialogBox()) getDialogBox()->showTemporary(loc(StringKey::PREQUEL_STAGE1_LOW_ENERGY), 1500);
        return; 
    }
    
    _sparkEnergy -= PULSE_ENERGY_COST;
    debugPrintf(DebugFeature::SCENES, "PrequelS1: Button 3 (Pulse) CLICKED. Energy: %.1f (-%.1f)\r\n",
                static_cast<double>(_sparkEnergy), static_cast<double>(PULSE_ENERGY_COST));
    FastRNG& rng = _gameContext->rng;
    if (!_isPulsing) { _isPulsing = true; _pulseAnimStartTime = millis(); _pulseNoise.SetSeed(rng.next(10000u)); applyPulseToBackground(); }
    const float PULSE_PUSH_RADIUS = PULSE_MAX_RADIUS * 0.85f; const float PULSE_STRENGTH = 6.5f;
    
    int shiftX = (int)(_noiseOffsetX * 50.0f);
    int shiftY = (int)(_noiseOffsetY * 50.0f);
    uint8_t sparkNebulaVal = _noiseCache.get((int)(_sparkX / 2.0f) + shiftX, (int)(_sparkY / 2.0f) + shiftY);
    
    if (sparkNebulaVal > 197 && rng.next(100u) < 40u) {
        int numToSpawn = rng.next(1, 3); debugPrintf(DebugFeature::SCENES, "Pulse in nebula! Spawning %d quanta.\r\n", numToSpawn);
        for(int n=0; n<numToSpawn; ++n) spawnQuanta();
    }
    for (int k_loop = 0; k_loop < MAX_QUANTA; ++k_loop) {
        if (_quantaPool[k_loop].active) {
            float dx = _quantaPool[k_loop].x - _sparkX; float dy = _quantaPool[k_loop].y - _sparkY;
            float distSq = dx * dx + dy * dy;
            if (distSq < PULSE_PUSH_RADIUS * PULSE_PUSH_RADIUS && distSq > 0.01f) {
                float invDist = TrigUtils::fastInvSqrt(distSq);
                if (_quantaPool[k_loop].clusterId != -1) {
                    int CId = _quantaPool[k_loop].clusterId; debugPrintf(DebugFeature::SCENES, "Pulse broke cluster ID %d involving quanta %d\r\n", CId, k_loop);
                    for (int j = 0; j < MAX_QUANTA; ++j) {
                        if (_quantaPool[j].clusterId == CId) {
                            _quantaPool[j].clusterId = -1; _quantaPool[j].isClusterLead = false;
                             _quantaPool[j].x += (dx * invDist) * (PULSE_STRENGTH * 0.6f) + rng.nextFloat(-2.5f, 2.5f);
                             _quantaPool[j].y += (dy * invDist) * (PULSE_STRENGTH * 0.6f) + rng.nextFloat(-2.5f, 2.5f);
                        }
                    }
                } else { _quantaPool[k_loop].x += (dx * invDist) * PULSE_STRENGTH; _quantaPool[k_loop].y += (dy * invDist) * PULSE_STRENGTH; }
                _quantaPool[k_loop].x += rng.nextFloat(-1.5f, 1.5f); _quantaPool[k_loop].y += rng.nextFloat(-1.5f, 1.5f);
                if(_gameContext && _gameContext->renderer){ // Use context
                    Renderer& r = *_gameContext->renderer;
                    _quantaPool[k_loop].x = std::max(0.0f, std::min((float)r.getWidth() -1, _quantaPool[k_loop].x));
                    _quantaPool[k_loop].y = std::max(0.0f, std::min((float)r.getHeight()-1, _quantaPool[k_loop].y));
                }
            }
        }
    }
    for (int k_loop = 0; k_loop < MAX_BAD_QUANTA; ++k_loop) {
        if (_badQuantaPool[k_loop].active) {
            float dx = _badQuantaPool[k_loop].x - _sparkX; float dy = _badQuantaPool[k_loop].y - _sparkY;
            float distSq = dx * dx + dy * dy;
            if (distSq < PULSE_PUSH_RADIUS * PULSE_PUSH_RADIUS && distSq > 0.01f) {
                float dist = TrigUtils::fastSqrt(distSq);
                _badQuantaPool[k_loop].health--; _badQuantaPool[k_loop].radius = std::max(1.0f, _badQuantaPool[k_loop].radius - 0.5f);
                debugPrintf(DebugFeature::SCENES, "Pulse hit bad quanta %d, health now %d\r\n", k_loop, _badQuantaPool[k_loop].health);
                if (_badQuantaPool[k_loop].health <= 0) {
                    _badQuantaPool[k_loop].active = false; _sparkEnergy += 10.0f;
                    debugPrintf(DebugFeature::SCENES, "Bad quanta %d killed by pulse!\r\n", k_loop);
                } else {
                    _badQuantaPool[k_loop].x += (dx / dist) * (PULSE_STRENGTH * 1.3f); _badQuantaPool[k_loop].y += (dy / dist) * (PULSE_STRENGTH * 1.3f);
                     if(_gameContext && _gameContext->renderer){ // Use context
                        Renderer& r = *_gameContext->renderer;
                        _badQuantaPool[k_loop].x = std::max(0.0f - _badQuantaPool[k_loop].radius, std::min((float)r.getWidth() -1 + _badQuantaPool[k_loop].radius, _badQuantaPool[k_loop].x));
                        _badQuantaPool[k_loop].y = std::max(0.0f - _badQuantaPool[k_loop].radius, std::min((float)r.getHeight()-1 + _badQuantaPool[k_loop].radius, _badQuantaPool[k_loop].y));
                    }
                }
            }
        }
    }
}

void _1AwakeningSparkScene::spawnBadQuanta() {
    Renderer& r = *_gameContext->renderer;
    FastRNG& rng = _gameContext->rng;
    for (int i = 0; i < MAX_BAD_QUANTA; ++i) {
        if (!_badQuantaPool[i].active) {
            _badQuantaPool[i].active = true; int edge = rng.next(4);
            if (edge == 0) { _badQuantaPool[i].x = -5; _badQuantaPool[i].y = static_cast<float>(rng.next(0, r.getHeight())); }
            else if (edge == 1) { _badQuantaPool[i].x = r.getWidth() + 5; _badQuantaPool[i].y = static_cast<float>(rng.next(0, r.getHeight())); }
            else if (edge == 2) { _badQuantaPool[i].x = static_cast<float>(rng.next(0, r.getWidth())); _badQuantaPool[i].y = -5; }
            else { _badQuantaPool[i].x = static_cast<float>(rng.next(0, r.getWidth())); _badQuantaPool[i].y = r.getHeight() + 5; }
            _badQuantaPool[i].vx = (rng.nextFloat() - 0.5f) * BAD_QUANTA_BASE_WANDER_SPEED * 2.0f;
            _badQuantaPool[i].vy = (rng.nextFloat() - 0.5f) * BAD_QUANTA_BASE_WANDER_SPEED * 2.0f;
            _badQuantaPool[i].lastRandomMoveTime = millis(); uint32_t sizeRoll = rng.next(100u);
            if (sizeRoll < 55u) { _badQuantaPool[i].health = 1; _badQuantaPool[i].radius = 1.5f; }
            else if (sizeRoll < 85u) { _badQuantaPool[i].health = 2; _badQuantaPool[i].radius = 2.0f; }
            else { _badQuantaPool[i].health = 3; _badQuantaPool[i].radius = 2.5f; }
            _badQuantaPool[i].spawnTime = millis(); _badQuantaPool[i].waveAnimationTime = static_cast<float>(rng.next(1000u));
            debugPrintf(DebugFeature::SCENES, "Spawned Bad Quanta %d (Health: %d, Radius: %.1f) at %.1f, %.1f\r\n",
                        i, _badQuantaPool[i].health, static_cast<double>(_badQuantaPool[i].radius),
                        static_cast<double>(_badQuantaPool[i].x), static_cast<double>(_badQuantaPool[i].y));
            break;
        }
    }
}

void _1AwakeningSparkScene::updateBadQuanta(unsigned long currentTime, float dtFactor) {
    Renderer& r = *_gameContext->renderer;
    float currentAttractStrength = BAD_QUANTA_BASE_ATTRACT_STRENGTH + (_currentDifficultyLevel * 0.05f);
    float currentWanderSpeed = BAD_QUANTA_BASE_WANDER_SPEED + (_currentDifficultyLevel * 0.03f);
    for (int i = 0; i < MAX_BAD_QUANTA; ++i) {
        if (_badQuantaPool[i].active) {
            if (currentTime - _badQuantaPool[i].spawnTime > _badQuantaPool[i].lifetimeMs) {
                _badQuantaPool[i].active = false; debugPrintf(DebugFeature::SCENES, "Bad Quanta %d timed out and disappeared.\r\n", i); continue;
            }
            _badQuantaPool[i].waveAnimationTime += 0.05f * dtFactor;
            if (currentTime - _badQuantaPool[i].lastRandomMoveTime > BAD_QUANTA_RANDOM_MOVE_INTERVAL_MS) {
                _badQuantaPool[i].vx = (_gameContext->rng.nextFloat() - 0.5f) * currentWanderSpeed * 2.0f;
                _badQuantaPool[i].vy = (_gameContext->rng.nextFloat() - 0.5f) * currentWanderSpeed * 2.0f;
                _badQuantaPool[i].lastRandomMoveTime = currentTime;
            }
            _badQuantaPool[i].x += _badQuantaPool[i].vx * dtFactor; _badQuantaPool[i].y += _badQuantaPool[i].vy * dtFactor;
            float dx_to_spark = _sparkX - _badQuantaPool[i].x; float dy_to_spark = _sparkY - _badQuantaPool[i].y;
            float distSq_to_spark = dx_to_spark * dx_to_spark + dy_to_spark * dy_to_spark;
            if (distSq_to_spark < BAD_QUANTA_AUTO_ATTRACT_RADIUS * BAD_QUANTA_AUTO_ATTRACT_RADIUS && distSq_to_spark > 0.01f) {
                float invDist = TrigUtils::fastInvSqrt(distSq_to_spark);
                _badQuantaPool[i].x += (dx_to_spark * invDist) * currentAttractStrength * dtFactor;
                _badQuantaPool[i].y += (dy_to_spark * invDist) * currentAttractStrength * dtFactor;
            }
            if (_badQuantaPool[i].x - _badQuantaPool[i].radius < 0) { _badQuantaPool[i].x = _badQuantaPool[i].radius; _badQuantaPool[i].vx *= -1;}
            if (_badQuantaPool[i].x + _badQuantaPool[i].radius > r.getWidth()) { _badQuantaPool[i].x = r.getWidth() - _badQuantaPool[i].radius; _badQuantaPool[i].vx *= -1;}
            if (_badQuantaPool[i].y - _badQuantaPool[i].radius < 0) { _badQuantaPool[i].y = _badQuantaPool[i].radius; _badQuantaPool[i].vy *= -1;}
            if (_badQuantaPool[i].y + _badQuantaPool[i].radius > r.getHeight()) { _badQuantaPool[i].y = r.getHeight() - _badQuantaPool[i].radius; _badQuantaPool[i].vy *= -1;}
            float collision_dist_sq = (_sparkSize + _badQuantaPool[i].radius - 0.5f) * (_sparkSize + _badQuantaPool[i].radius - 0.5f);
            if (distSq_to_spark < collision_dist_sq) {
                _sparkEnergy -= BAD_QUANTA_ENERGY_DRAIN; _sparkEnergy = std::max(0.0f, _sparkEnergy);
                _badQuantaPool[i].health--; _badQuantaPool[i].radius = std::max(1.0f, _badQuantaPool[i].radius - 0.5f);
                triggerScreenShake(); 
                debugPrintf(DebugFeature::SCENES, "Spark hit by Bad Quanta %d! Energy: %.1f. Bad Quanta Health: %d\r\n",
                            i, static_cast<double>(_sparkEnergy), _badQuantaPool[i].health);
                if (_badQuantaPool[i].health <= 0) {
                    _badQuantaPool[i].active = false; debugPrintf(DebugFeature::SCENES, "Bad quanta %d destroyed by collision!\r\n", i);
                } else if (distSq_to_spark > 0.01f) {
                    float invDist = TrigUtils::fastInvSqrt(distSq_to_spark);
                    _badQuantaPool[i].x -= (dx_to_spark * invDist) * 7.0f; _badQuantaPool[i].y -= (dy_to_spark * invDist) * 7.0f;
                } else {
                    _badQuantaPool[i].x += 7.0f;
                }
            }
        }
    }
}

void _1AwakeningSparkScene::drawBadQuanta(Renderer& renderer) {
    if (!_gameContext->display) return; // Use context
    U8G2* u8g2 = _gameContext->display;
    int rOffsetX = renderer.getXOffset(); int rOffsetY = renderer.getYOffset();
    if (getEffectsManager()) { getEffectsManager()->applyEffectOffset(rOffsetX, rOffsetY); }
    for (int i = 0; i < MAX_BAD_QUANTA; ++i) {
        if (_badQuantaPool[i].active) {
            int bqx = rOffsetX + (int)_badQuantaPool[i].x; int bqy = rOffsetY + (int)_badQuantaPool[i].y;
            int radius = (int)roundf(_badQuantaPool[i].radius); if (radius < 1) radius = 1;
            u8g2->setDrawColor(1); u8g2->drawDisc(bqx, bqy, radius);
            if (radius > 1) { u8g2->setDrawColor(0); u8g2->drawDisc(bqx, bqy, radius -1 ); u8g2->setDrawColor(1); }
            for (int w = 0; w < 1; ++w) {
                float waveRadiusProg = fmodf(_badQuantaPool[i].waveAnimationTime + w * 0.7f, 1.0f);
                int waveRadius = radius + 2 + (int)(waveRadiusProg * 4.0f);
                if (waveRadiusProg > 0.2f && waveRadiusProg < 0.8f) { u8g2->drawCircle(bqx, bqy, waveRadius); }
            }
        }
    }
}

void _1AwakeningSparkScene::triggerScreenShake() { if (getEffectsManager()) { getEffectsManager()->triggerScreenShake(); } }

void _1AwakeningSparkScene::triggerAbsorbEffect(float x, float y, int size) {
    if (getParticleSystem()) { getParticleSystem()->spawnAbsorbEffect(_sparkX, _sparkY, x, y, 4, size); }
}

int _1AwakeningSparkScene::getCurrentSparkDisplaySize() const {
    return std::min(_sparkSize + static_cast<int>(_sparkEnergy / (ENERGY_TO_COLLECT / 2.0f)), 6);
}

void _1AwakeningSparkScene::completeStage() {
    debugPrint(DebugFeature::SCENES, "_1AwakeningSparkScene: Stage 1 Complete!");
    PrequelSceneBase::completeStage(PrequelStage::STAGE_1_AWAKENING_COMPLETE, 50, "PREQUEL_STAGE_2");
}