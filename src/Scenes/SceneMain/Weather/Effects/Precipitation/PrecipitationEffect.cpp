#include "PrecipitationEffect.h"
#include "Helper/FastDraw.h"
#include "Renderer.h"
#include <cmath>

PrecipitationEffect::PrecipitationEffect(GameContext& context, PrecipitationConfig config)
    : WeatherEffectBase(context), _config(config), _type(WeatherType::NONE) {
}

PrecipitationEffect::~PrecipitationEffect() {
}

void PrecipitationEffect::configure(WeatherType type) {
    _config = getConfigForType(type);
    _type = type;
    reset();
}

void PrecipitationEffect::setConfig(PrecipitationConfig config, WeatherType type) {
    _config = config;
    _type = type;
    reset();
}

void PrecipitationEffect::reset() {
    WeatherEffectBase::reset();
    for (size_t i = 0; i < MAX_PRECIP_PARTICLES; ++i) {
        _particles[i] = {};
    }
}

void PrecipitationEffect::init(unsigned long currentTime) {
    // Initialize FastDraw reference (lightweight)
    FastDraw::init(_context.display);
    
    int w = _context.renderer->getWidth();
    int h = _context.renderer->getHeight();
    for(int i=0; i<_config.maxParticles; ++i) {
        _particles[i].active = false;
        resetParticle(i, w, h);
        // Scramble initial Y to prevent "sheets" of rain spawning at once
        _particles[i].y = _context.rng.next(0, h);
    }
}

void PrecipitationEffect::update(unsigned long currentTime) {
    int w = _context.renderer->getWidth();
    int h = _context.renderer->getHeight();
    
    // Scale active particles based on density setting
    int activeCount = (_config.maxParticles * _particleDensity) / 100;

    for(int i=0; i<activeCount; ++i) {
        _particles[i].y += _particles[i].speed;
        _particles[i].x += (_currentWindFactor * _config.windInfluence);

        if (_particles[i].y > h || _particles[i].x < -5 || _particles[i].x > w + 5) {
            resetParticle(i, w, h);
        }
    }
}

void PrecipitationEffect::drawBackground() {
    // Typically empty for precipitation unless we want background haze
}

void PrecipitationEffect::drawForeground() {
    int activeCount = (_config.maxParticles * _particleDensity) / 100;
    
    // Batch update buffer pointer once per frame
    FastDraw::init(_context.display);

    int offsetX = _context.renderer->getXOffset();
    int offsetY = _context.renderer->getYOffset();

    for(int i=0; i<activeCount; ++i) {
        int px = offsetX + (int)_particles[i].x;
        int py = offsetY + (int)_particles[i].y;
        
        if (_config.isRain) {
            // Rain: Vertical Line (length based on speed/heaviness)
            int len = (_config.maxParticles > 50) ? 3 : 2; 
            FastDraw::drawVLine(px, py, len, DrawMode::XOR); 
        } else {
            // Snow: 2x2 pixel block
            FastDraw::drawBox2x2(px, py, DrawMode::Solid); 
        }
    }
}

void PrecipitationEffect::resetParticle(int index, int screenW, int screenH) {
    _particles[index].x = _context.rng.next(0, screenW);
    _particles[index].y = - (int32_t)_context.rng.next(0, 20); // Spawn above screen
    _particles[index].speed = _config.speedMin + _context.rng.nextFloat() * (_config.speedMax - _config.speedMin);
}

WeatherType PrecipitationEffect::getType() const {
    if (_type != WeatherType::NONE) return _type;
    return _config.isRain ? WeatherType::RAINY : WeatherType::SNOWY;
}

PrecipitationConfig PrecipitationEffect::getConfigForType(WeatherType type) {
    switch(type) {
        case WeatherType::HEAVY_RAIN: 
        case WeatherType::STORM:
            return {
                .maxParticles = 80,
                .speedMin = 4.0f,
                .speedMax = 6.0f,
                .windInfluence = 2.0f,
                .isRain = true
            };
        case WeatherType::RAINY: 
            return {
                .maxParticles = 40,
                .speedMin = 2.5f,
                .speedMax = 4.0f,
                .windInfluence = 1.0f,
                .isRain = true
            };
        case WeatherType::HEAVY_SNOW: 
            return {
                .maxParticles = 60,
                .speedMin = 1.5f,
                .speedMax = 3.0f,
                .windInfluence = 1.5f,
                .isRain = false
            };
        case WeatherType::SNOWY: 
        default:
            return {
                .maxParticles = 30,
                .speedMin = 0.5f,
                .speedMax = 1.5f,
                .windInfluence = 0.8f,
                .isRain = false
            };
    }
}
