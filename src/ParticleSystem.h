#ifndef PARTICLE_SYSTEM_H
#define PARTICLE_SYSTEM_H

#include <Arduino.h>
#include "Renderer.h"
#include <U8g2lib.h>
#include "Helper/FastDraw.h"
#include "Helper/GraphicAssetTypes.h"
#include "Helper/FastRNG.h"

#define MAX_PARTICLES 30

enum class ParticleVisualType {
    CHARACTER,
    STATIC_BITMAP,
    ANIMATED_SPRITESHEET
};

struct Particle {
    bool active = false;

    // Direct hardware float physics
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;

    unsigned long spawnTime = 0;
    unsigned long lifetimeMs = 0;

    ParticleVisualType visualType = ParticleVisualType::CHARACTER;
    DrawMode drawColor = DrawMode::Solid;

    char character = ' ';
    const uint8_t* font = nullptr;

    const GraphicAssetData* assetData = nullptr;

    int currentFrame = 0;
    unsigned long lastFrameUpdateTime = 0;
};

class ParticleSystem {
public:
    ParticleSystem(Renderer& renderer, const uint8_t* defaultFont, FastRNG* rng = nullptr);
    ~ParticleSystem() = default;

    void update(unsigned long currentTime, float deltaTime);
    void draw();
    void reset();

    bool spawnParticle(float x, float y, float vx, float vy, unsigned long lifetimeMs,
                       char character, const uint8_t* font, DrawMode drawColor = DrawMode::Solid);
    bool spawnParticle(float x, float y, float vx, float vy, unsigned long lifetimeMs,
                       const GraphicAssetData* asset, DrawMode drawColor = DrawMode::Solid);

    void spawnAbsorbEffect(float targetX, float targetY, float sourceX, float sourceY, int count, int size);

private:
    Renderer& _renderer;
    Particle _particlePool[MAX_PARTICLES];
    uint32_t _activeMask = 0; // Bitmask for O(1) allocation
    const uint8_t* _defaultFont;
    FastRNG* _rng;

    int findInactiveParticle();
    Particle* initParticleBase(float x, float y, float vx, float vy, unsigned long lifetimeMs, DrawMode drawColor);
};

#endif // PARTICLE_SYSTEM_H