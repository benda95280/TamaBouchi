#include "BirdManager.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include "Helper/AssetDrawer.h"
#include "Helper/GeneratedAssets.h"

// Define the update interval constant
static const unsigned long BIRD_UPDATE_INTERVAL_MS = 60;

BirdManager::BirdManager()
    : _renderer(nullptr), _rng(nullptr), _isActive(false), _currentWindFactor(0.0f)
{
}

BirdManager::BirdManager(Renderer &renderer)
    : BirdManager()
{
    _renderer = &renderer;
    debugPrint(DebugFeature::WEATHER, "BirdManager created.");
}

void BirdManager::init(Renderer &renderer, FastRNG* rng) {
    _renderer = &renderer;
    _rng = rng;
}

void BirdManager::init(unsigned long currentTime)
{
    std::for_each(std::begin(_birds), std::end(_birds), [](Bird &b)
                  { b.active = false; });
    _lastBirdSpawnCheckTime = currentTime;
    
    if (_rng) {
        _nextBirdSpawnInterval = _rng->next(MIN_BIRD_SPAWN_INTERVAL_MS, MAX_BIRD_SPAWN_INTERVAL_MS + 1);
    } else {
        _nextBirdSpawnInterval = random(MIN_BIRD_SPAWN_INTERVAL_MS, MAX_BIRD_SPAWN_INTERVAL_MS + 1);
    }

    _isActive = false; // Start inactive, WeatherManager will activate
    _lastUpdateTime = currentTime;
    debugPrint(DebugFeature::WEATHER, "BirdManager initialized.");
}

void BirdManager::setActive(bool active, const char* reason)
{
    if (_isActive == active)
        return;
    _isActive = active;
    
    if (reason && strlen(reason) > 0) {
        debugPrintf(DebugFeature::WEATHER, "BirdManager active state set to: %s. Reason: %s\r\n", _isActive ? "true" : "false", reason);
    } else {
        debugPrintf(DebugFeature::WEATHER, "BirdManager active state set to: %s\r\n", _isActive ? "true" : "false");
    }

    if (!_isActive)
    { // If becoming inactive, clear existing birds
        std::for_each(std::begin(_birds), std::end(_birds), [](Bird &b)
                      { b.active = false; });
    }
    else
    {
        // Reset spawn timer when activated to potentially spawn birds sooner
        _lastBirdSpawnCheckTime = millis();
        if (_rng) {
            _nextBirdSpawnInterval = _rng->next(MIN_BIRD_SPAWN_INTERVAL_MS, MAX_BIRD_SPAWN_INTERVAL_MS + 1) / 2;
        } else {
            _nextBirdSpawnInterval = random(MIN_BIRD_SPAWN_INTERVAL_MS, MAX_BIRD_SPAWN_INTERVAL_MS + 1) / 2; // Shorter initial interval
        }
    }
}

void BirdManager::setWindFactor(float windFactor)
{
    _currentWindFactor = windFactor;
}

void BirdManager::spawnInternal(int count, unsigned long currentTime) {
    int spawnedCount = 0;
    for (int i = 0; i < MAX_BIRDS && spawnedCount < count; ++i) {
        if (!_birds[i].active) {
            resetBird(_birds[i], true);
            _birds[i].lastFrameChangeTime = currentTime + (_rng ? _rng->next(0, (uint32_t)BIRD_FRAME_DURATION_MS) : random(0, BIRD_FRAME_DURATION_MS));
            spawnedCount++;
        }
    }
}

void BirdManager::spawnBirdsOnDemand(int count) {
    if (!_isActive) setActive(true, "On-demand spawn command");
    spawnInternal(count, millis());
}

void BirdManager::spawnBirds(unsigned long currentTime) {
    int birdsToSpawn = _rng ? _rng->next(MIN_BIRDS_TO_SPAWN, MAX_BIRDS_TO_SPAWN + 1) : random(MIN_BIRDS_TO_SPAWN, MAX_BIRDS_TO_SPAWN + 1);
    spawnInternal(birdsToSpawn, currentTime);
}

void BirdManager::clearAllBirds() {
    debugPrint(DebugFeature::WEATHER, "BirdManager: Clearing all birds for emergency cleanup");
    std::for_each(std::begin(_birds), std::end(_birds), [](Bird &b) {
        b.active = false;
    });
    debugPrint(DebugFeature::WEATHER, "BirdManager: All birds cleared");
}

void BirdManager::resetBird(Bird &bird, bool initialSpawn)
{
    if (!_renderer) return;
    bird.active = true;
    if (_rng) {
        bird.baseY = (float)_rng->next(0, BIRD_SPAWN_Y_MAX + 1);
        bird.x = (float)(_renderer->getWidth() + _rng->next(5, BIRD_SPRITE_WIDTH * 2));
        float speedMultiplier = _rng->nextFloat(MIN_BIRD_SPEED_X_FACTOR, MAX_BIRD_SPEED_X_FACTOR);
        bird.speedX = BASE_BIRD_SPEED_X * speedMultiplier;
        bird.currentFrame = _rng->next(0, BIRD_FRAME_COUNT);
        bird.isBig = (_rng->next(100) < 30);
        bird.nextWaveChangeTime = millis() + _rng->next(MIN_WAVE_INTERVAL_MS, MAX_WAVE_INTERVAL_MS + 1);
    } else {
        bird.baseY = (float)random(0, BIRD_SPAWN_Y_MAX + 1);
        bird.x = (float)(_renderer->getWidth() + random(5, BIRD_SPRITE_WIDTH * 2));
        float speedMultiplier = (float)random((int)(MIN_BIRD_SPEED_X_FACTOR * 100), (int)(MAX_BIRD_SPEED_X_FACTOR * 100) + 1) / 100.0f;
        bird.speedX = BASE_BIRD_SPEED_X * speedMultiplier;
        bird.currentFrame = random(0, BIRD_FRAME_COUNT);
        bird.isBig = (random(100) < 30);
        bird.nextWaveChangeTime = millis() + random(MIN_WAVE_INTERVAL_MS, MAX_WAVE_INTERVAL_MS + 1);
    }
    bird.currentY = bird.baseY;
    bird.lastFrameChangeTime = millis();
    bird.targetYOffset = 0.0f;
    bird.waveTransitionStartTime = millis();
}

void BirdManager::update(unsigned long currentTime)
{
    if (!_isActive)
    {
        return;
    }
    
    if (currentTime - _lastUpdateTime < BIRD_UPDATE_INTERVAL_MS) {
        return;
    }
    _lastUpdateTime = currentTime;

    if (currentTime - _lastBirdSpawnCheckTime >= _nextBirdSpawnInterval)
    {
        spawnBirds(currentTime);
        _lastBirdSpawnCheckTime = currentTime;
        if (_rng) {
            _nextBirdSpawnInterval = _rng->next(MIN_BIRD_SPAWN_INTERVAL_MS, MAX_BIRD_SPAWN_INTERVAL_MS + 1);
        } else {
            _nextBirdSpawnInterval = random(MIN_BIRD_SPAWN_INTERVAL_MS, MAX_BIRD_SPAWN_INTERVAL_MS + 1);
        }
    }

    std::for_each(std::begin(_birds), std::end(_birds), [&](Bird &bird)
                  {
        if (bird.active) {
            bird.x += bird.speedX;

            // Wavy movement logic
            if (currentTime >= bird.nextWaveChangeTime) {
                // Toggle target offset between +amplitude and -amplitude
                if (bird.targetYOffset == 0.0f) {
                    if (_rng) {
                        bird.targetYOffset = (_rng->next(0, 2) == 0) ? (float)BIRD_WAVE_AMPLITUDE : (float)-BIRD_WAVE_AMPLITUDE;
                    } else {
                        bird.targetYOffset = (random(0, 2) == 0) ? (float)BIRD_WAVE_AMPLITUDE : (float)-BIRD_WAVE_AMPLITUDE;
                    }
                } else {
                    bird.targetYOffset *= -1; // Reverse direction
                }
                bird.waveTransitionStartTime = currentTime;
                if (_rng) {
                    bird.nextWaveChangeTime = currentTime + _rng->next(MIN_WAVE_INTERVAL_MS, MAX_WAVE_INTERVAL_MS + 1);
                } else {
                    bird.nextWaveChangeTime = currentTime + random(MIN_WAVE_INTERVAL_MS, MAX_WAVE_INTERVAL_MS + 1);
                }
            }

            // Smooth transition to targetY using easing
            float targetY = bird.baseY + bird.targetYOffset;
            bird.currentY += (targetY - bird.currentY) * 0.05f;

            // Wind affect on current Y position
            bird.currentY += _currentWindFactor * 0.05f;
            if (bird.currentY < 0) bird.currentY = 0;
            if (bird.currentY > BIRD_SPAWN_Y_MAX + 2) bird.currentY = BIRD_SPAWN_Y_MAX + 2;

            if (currentTime - bird.lastFrameChangeTime >= BIRD_FRAME_DURATION_MS) {
                bird.currentFrame = (bird.currentFrame + 1) % BIRD_FRAME_COUNT;
                bird.lastFrameChangeTime = currentTime;
            }

            if (bird.x < -BIRD_SPRITE_WIDTH - 5) {
                bird.active = false;
            }
        } });
}

void BirdManager::draw()
{
    if (!_isActive || !_renderer)
    {
        return;
    }

    U8G2 *u8g2 = static_cast<U8G2*>(_renderer->getNativeDisplay());
    if (!u8g2)
        return;

    uint8_t originalDrawColor = u8g2->getDrawColor();

    u8g2->setDrawColor(0); // Birds should be black silhouettes

    // Use the generated asset directly

    std::for_each(std::begin(_birds), std::end(_birds), [&](const Bird &bird)
    {
        if (bird.active) {
            if (bird.isBig) {
                drawScaledBird(bird, 1.5f);
            } else {
                int drawX_actual = static_cast<int>(roundf(bird.x));
                int drawY_actual = static_cast<int>(roundf(bird.currentY));

                AssetDrawer::draw(*_renderer, drawX_actual, drawY_actual, Asset_Weather_Birds, bird.currentFrame);
            }
        }
    });

    u8g2->setDrawColor(originalDrawColor);
}

void BirdManager::drawScaledBird(const Bird& bird, float scale) {
    if (!_renderer) return;
    U8G2* u8g2 = static_cast<U8G2*>(_renderer->getNativeDisplay());
    if (!u8g2 || !_isActive) return;

    int scaledW = static_cast<int>(roundf(Asset_Weather_Birds.width * scale));
    int scaledH = static_cast<int>(roundf(Asset_Weather_Birds.height * scale));
    if (scaledW <= 0 || scaledH <= 0) return;

    int drawX = _renderer->getXOffset() + static_cast<int>(roundf(bird.x)) - (scaledW - Asset_Weather_Birds.width) / 2;
    int drawY = _renderer->getYOffset() + static_cast<int>(roundf(bird.currentY)) - (scaledH - Asset_Weather_Birds.height) / 2;

    uint8_t* rleDecodeBuf = nullptr;
    if (Asset_Weather_Birds.bpp == RLE_2BPP) {
        int totalPixels = Asset_Weather_Birds.width * Asset_Weather_Birds.height;
        if (totalPixels <= (int)sizeof(AssetDrawer::sharedDecodeBuf)) {
            rleDecodeBuf = AssetDrawer::sharedDecodeBuf;
            AssetDrawer::decodeRleFrame(Asset_Weather_Birds, std::span<uint8_t>(rleDecodeBuf, totalPixels), bird.currentFrame);
        }
    }

    float invScale = 1.0f / scale;

    for (int destY = 0; destY < scaledH; ++destY) {
        int srcY = static_cast<int>(destY * invScale);
        if (srcY >= Asset_Weather_Birds.height) continue;

        for (int destX = 0; destX < scaledW; ++destX) {
            int srcX = static_cast<int>(destX * invScale);
            if (srcX >= Asset_Weather_Birds.width) continue;

            int pixelState;
            if (rleDecodeBuf) {
                uint8_t val = rleDecodeBuf[srcY * Asset_Weather_Birds.width + srcX];
                pixelState = (val == 0xFF) ? -1 : val;
            } else {
                pixelState = AssetDrawer::getPixelState(Asset_Weather_Birds, srcX, srcY);
            }

            if (pixelState != -1) {
                u8g2->setDrawColor(pixelState);
                u8g2->drawPixel(drawX + destX, drawY + destY);
            }
        }
    }
}
