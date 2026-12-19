#include "ParticleSystem.h"
#include <U8g2lib.h>
#include "GlobalMappings.h"
#include <cmath>
#include "DebugUtils.h"
#include "Helper/FastDraw.h"
#include "Helper/AssetDrawer.h"
#include "Helper/DrawColorGuard.h"
#include "Helper/TrigUtils.h"

ParticleSystem::ParticleSystem(Renderer& renderer, const uint8_t* defaultFont, FastRNG* rng)
    : _renderer(renderer), _activeMask(0), _defaultFont(defaultFont), _rng(rng)
{
}

int ParticleSystem::findInactiveParticle() {
    uint32_t freeMask = ~_activeMask & ((1UL << MAX_PARTICLES) - 1);
    if (freeMask == 0) return -1;
    return __builtin_ctz(freeMask);
}

void ParticleSystem::reset() {
    _activeMask = 0;
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        _particlePool[i].active = false;
    }
}

Particle* ParticleSystem::initParticleBase(float x, float y, float vx, float vy, unsigned long lifetimeMs, DrawMode drawColor) {
    int index = findInactiveParticle();
    if (index == -1) return nullptr;

    Particle& p = _particlePool[index];
    p.active = true;
    _activeMask |= (1UL << index);

    p.x = x;
    p.y = y;
    p.vx = vx;
    p.vy = vy;
    p.spawnTime = millis();
    p.lifetimeMs = lifetimeMs;
    p.drawColor = drawColor;
    p.currentFrame = 0;
    return &p;
}

bool ParticleSystem::spawnParticle(float x, float y, float vx, float vy, unsigned long lifetimeMs,
                                   char character, const uint8_t* font, DrawMode drawColor) {
    Particle* p = initParticleBase(x, y, vx, vy, lifetimeMs, drawColor);
    if (!p) return false;

    p->visualType = ParticleVisualType::CHARACTER;
    p->character = character;
    p->font = font;
    p->assetData = nullptr;
    p->lastFrameUpdateTime = 0;
    return true;
}

bool ParticleSystem::spawnParticle(float x, float y, float vx, float vy, unsigned long lifetimeMs,
                                   const GraphicAssetData* asset, DrawMode drawColor) {
    if (!asset || !asset->isValid()) return false;
    Particle* p = initParticleBase(x, y, vx, vy, lifetimeMs, drawColor);
    if (!p) return false;

    p->assetData = asset;
    p->character = ' ';
    p->font = nullptr;
    if (asset->isSpritesheet()) {
        p->visualType = ParticleVisualType::ANIMATED_SPRITESHEET;
        p->lastFrameUpdateTime = p->spawnTime;
    } else {
        p->visualType = ParticleVisualType::STATIC_BITMAP;
        p->lastFrameUpdateTime = 0;
    }
    return true;
}

void ParticleSystem::spawnAbsorbEffect(float targetX, float targetY, float sourceX, float sourceY, int count, int size) {
    int numParticles = count + size * 2;
    float angleToTarget = TrigUtils::fastAtan2(targetY - sourceY, targetX - sourceX);

    for (int i = 0; i < numParticles; ++i) {
        float angle, speed;
        unsigned long lifetime;

        if (_rng) {
            angle = angleToTarget + _rng->next(-45, 46) * DEG_TO_RAD_F;
            speed = 0.7f + _rng->nextFloat(0.0f, 0.51f);
            lifetime = 180 + _rng->next(0, 121);
        } else {
            angle = angleToTarget + random(-45, 46) * DEG_TO_RAD_F;
            speed = 0.7f + (random(0, 51) / 100.0f);
            lifetime = 180 + random(0, 121);
        }

        float vx = TrigUtils::fastCos(angle) * speed;
        float vy = TrigUtils::fastSin(angle) * speed;

        spawnParticle(sourceX, sourceY, vx, vy, lifetime, '.', FONT_SMALL, DrawMode::Solid);
    }
}

void ParticleSystem::update(unsigned long currentTime, float deltaTime) {
    if (_activeMask == 0) return;

    static constexpr float MAX_DELTA_TIME_MS = 100.0f;
    static constexpr float BASELINE_FRAME_MS = 33.0f;
    static constexpr float OFFSCREEN_MARGIN_PX = 10.0f;

    float clampedDelta = std::min(deltaTime, MAX_DELTA_TIME_MS);
    float dtFactor = clampedDelta / BASELINE_FRAME_MS; 

    int w = _renderer.getWidth();
    int h = _renderer.getHeight();

    uint32_t m = _activeMask;
    while (m) {
        int i = __builtin_ctz(m);
        m &= (m - 1u);

        Particle& p = _particlePool[i];

        if (currentTime - p.spawnTime >= p.lifetimeMs) {
            p.active = false;
            _activeMask &= ~(1UL << i);
            continue;
        }

        // Hardware float FPU step
        p.x += p.vx * dtFactor;
        p.y += p.vy * dtFactor;
        
        if (p.x < -OFFSCREEN_MARGIN_PX || p.x > (float)w + OFFSCREEN_MARGIN_PX ||
            p.y < -OFFSCREEN_MARGIN_PX || p.y > (float)h + OFFSCREEN_MARGIN_PX) {
            p.active = false;
            _activeMask &= ~(1UL << i);
            continue;
        }

        if (p.visualType == ParticleVisualType::ANIMATED_SPRITESHEET && p.assetData && p.assetData->isSpritesheet()) {
            if (currentTime - p.lastFrameUpdateTime >= p.assetData->frameDurationMs) {
                p.lastFrameUpdateTime += p.assetData->frameDurationMs;
                p.currentFrame++;
                if (p.currentFrame >= p.assetData->frameCount) {
                    p.currentFrame = 0;
                }
            }
        }
    }
}

void ParticleSystem::draw() {
    if (_activeMask == 0) return;

    U8G2* u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2) return;

    FastDraw::init(u8g2);

    DrawColorGuard colorGuard(u8g2);
    const uint8_t* currentFont = nullptr;
    uint8_t lastDrawColor = 0xFF;

    uint32_t m = _activeMask;
    while (m) {
        int i = __builtin_ctz(m);
        m &= (m - 1u);

        const Particle& p = _particlePool[i];

        int drawX = _renderer.getXOffset() + static_cast<int>(p.x);
        int drawY = _renderer.getYOffset() + static_cast<int>(p.y);

        if (p.visualType == ParticleVisualType::CHARACTER && (p.character == '.' || p.character == '\'' || p.character == '`')) {
            FastDraw::drawPixel(drawX, drawY, p.drawColor);
            continue;
        }

        uint8_t drawColor = static_cast<uint8_t>(p.drawColor);
        if (drawColor != lastDrawColor) {
            u8g2->setDrawColor(drawColor);
            lastDrawColor = drawColor;
        }

        switch(p.visualType) {
            case ParticleVisualType::CHARACTER:
                {
                    const uint8_t* targetFont = (p.font != nullptr) ? p.font : _defaultFont;
                    if (targetFont && targetFont != currentFont) {
                        u8g2->setFont(targetFont);
                        currentFont = targetFont;
                    }
                    u8g2->drawGlyph(drawX, drawY, p.character);
                }
                break;

            case ParticleVisualType::STATIC_BITMAP:
                if (p.assetData && p.assetData->isValid() && p.assetData->bitmap) {
                    AssetDrawer::draw(_renderer, static_cast<int>(p.x), static_cast<int>(p.y), *p.assetData, 0);
                }
                break;

            case ParticleVisualType::ANIMATED_SPRITESHEET:
                if (p.assetData && p.assetData->isValid() && p.assetData->bitmap && p.currentFrame < p.assetData->frameCount) {
                    AssetDrawer::draw(_renderer, static_cast<int>(p.x), static_cast<int>(p.y), *p.assetData, p.currentFrame);
                }
                break;
        }
    }

    if (_defaultFont) {
         u8g2->setFont(_defaultFont);
    }
}