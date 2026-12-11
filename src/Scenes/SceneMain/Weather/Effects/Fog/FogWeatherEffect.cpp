#include "FogWeatherEffect.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "Renderer.h"
#include "Helper/FastDraw.h"

FogWeatherEffect::FogWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
    _fogNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    _fogNoise.SetFrequency(0.08f);
    _fogNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    _fogNoise.SetFractalOctaves(2);
    _fogNoise.SetFractalLacunarity(2.0f);
    _fogNoise.SetFractalGain(0.5f);

    _edgeNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    _edgeNoise.SetFrequency(0.04f); // Low frequency for smooth top edge
    _edgeNoise.SetFractalOctaves(1);
}

void FogWeatherEffect::init(unsigned long currentTime) {
    _fogNoise.SetSeed(_context.rng.next(0, 10000));
    _noiseOffsets[0] = (float)_context.rng.next(0, 500);
    _noiseOffsets[1] = (float)_context.rng.next(1000, 1500);
    _noiseOffsets[2] = (float)_context.rng.next(2000, 2500);

    // Pre-compute fog noise map
    _fogCache.precompute(_fogNoise);

    // Speeds for parallax effect - increased base speed
    _scrollSpeeds[0] = 0.02f; 
    _scrollSpeeds[1] = 0.032f;
    _scrollSpeeds[2] = 0.048f;

    _edgeNoise.SetSeed(_context.rng.next(10000, 20000));
    _edgeNoiseOffset = (float)_context.rng.next(0, 500);

    // Pre-compute edge noise map
    _edgeCache.precompute(_edgeNoise, 1.0f, 0.0f, 0.0f); // Sample along x at y=0

    _fadeController.startFadeIn(FADE_IN_DURATION_MS);
    _densityThreshold = FADE_IN_START_THRESHOLD;

    debugPrint(DebugFeature::WEATHER, "FogWeatherEffect initialized with pre-computed noise.");
}

void FogWeatherEffect::startFadeOut(unsigned long duration) {
    if (_fadeController.isFadingOut()) return;
    _fadeController.startFadeOut(duration);
    _fadeStartDensity = _densityThreshold;
    debugPrintf(DebugFeature::WEATHER, "Fog: Fade-out started. From density %.2f over %lu ms.\r\n", _fadeStartDensity, duration);
}

void FogWeatherEffect::update(unsigned long currentTime) {
    if (_fadeController.isFadingOut()) {
        _fadeController.update(currentTime);
        float progress = _fadeController.getProgress();
        _densityThreshold = _fadeStartDensity + (FADE_OUT_END_THRESHOLD - _fadeStartDensity) * progress;
    } else if (_fadeController.isFadingIn()) {
        _fadeController.update(currentTime);
        float progress = _fadeController.getProgress();
        _densityThreshold = FADE_IN_START_THRESHOLD + (BASE_DENSITY_THRESHOLD - FADE_IN_START_THRESHOLD) * progress;
    } else {
        _densityThreshold = BASE_DENSITY_THRESHOLD;
    }

    // Fog scrolls with wind and on its own, with parallax effect on wind
    for (int i = 0; i < 3; ++i) {
        // Closer layers (higher index) are affected more by wind
        float windInfluence = 0.025f * (float)(i + 1);
        // Wind direction corrected: subtract wind factor to move fog with the wind
        _noiseOffsets[i] += (_scrollSpeeds[i] - _currentWindFactor * windInfluence);
    }
    // Update edge noise offset as well, so the top of the fog drifts correctly
    _edgeNoiseOffset += (0.04f - _currentWindFactor * 0.03f);
}

void FogWeatherEffect::drawBackground() {
    // Fog is drawn in the foreground to obscure objects
}

void FogWeatherEffect::drawForeground() {
    if (!_context.renderer || !_context.display || _densityThreshold >= 1.0f) return;
    U8G2* u8g2 = _context.display;
    Renderer& renderer = *_context.renderer;

    uint8_t originalColor = u8g2->getDrawColor();
    u8g2->setDrawColor(static_cast<uint8_t>(DrawMode::XOR)); // Use XOR for transparency

    // Define the vertical zone where fog can appear and fade.
    const int baseFogY = renderer.getHeight() / 2 - 5;
    const int fogHeightVariation = 15;
    const int fogVerticalFadeHeight = 10;
    const int step = 4;

    float scales[] = {0.04f, 0.08f, 0.12f};
    
    // Iterate by columns (x) first to determine the start Y for each column
    for (int x = 0; x < renderer.getWidth(); x += step) {
        // Calculate the wavy top edge of the fog for this column 'x' - use cached map
        float edgeNoiseVal = _edgeCache.get((int)(x * 0.05f + _edgeNoiseOffset), 0) / 255.0f;
        
        int columnStartY = baseFogY + (int)(edgeNoiseVal * fogHeightVariation);
        
        // Now iterate downwards from that start Y for this column
        for (int y = columnStartY; y < renderer.getHeight(); y += step) {
            if (y < 0) continue; 

            // Calculate a vertical fade factor based on distance from the wavy top.
            float verticalFadeFactor = 1.0f;
            int distanceFromWavyTop = y - columnStartY;
            if (distanceFromWavyTop < fogVerticalFadeHeight && fogVerticalFadeHeight > 0) {
                verticalFadeFactor = (float)distanceFromWavyTop / (float)fogVerticalFadeHeight;
            }

            // Combine noise from multiple layers for a more volumetric feel - use cached map
            float n1 = _fogCache.get((int)(x * scales[0] + _noiseOffsets[0]), (int)(y * scales[0])) / 255.0f;
            float n2 = _fogCache.get((int)(x * scales[1] + _noiseOffsets[1]), (int)(y * scales[1])) / 255.0f;
            
            // Weighted average of noise values
            float combinedNoise = (n1 * 0.6f) + (n2 * 0.4f);
            
            if (combinedNoise > _densityThreshold) {
                // Calculate base intensity based on noise
                float baseIntensity = (combinedNoise - _densityThreshold) / (1.0f - _densityThreshold);
                
                // Modulate intensity with the vertical fade factor
                float finalIntensity = baseIntensity * verticalFadeFactor;
                finalIntensity = std::min(1.0f, finalIntensity);

                if (finalIntensity > 0.0f) {
                    // Determine number of random pixels to draw in this cell based on final intensity
                    int pixelsToDraw = static_cast<int>(roundf(finalIntensity * (step * step * 0.75f)));

                    // Draw the random pixels
                    FastDraw::init(u8g2); // Ensure buffer pointer is active
                    int offsetX = renderer.getXOffset();
                    int offsetY = renderer.getYOffset();
                    for (int p = 0; p < pixelsToDraw; ++p) {
                        int px = x + _context.rng.next(0, step); 
                        int py = y + _context.rng.next(0, step); 
                        if (px < renderer.getWidth() && py < renderer.getHeight()) {
                            FastDraw::drawPixel(offsetX + px, offsetY + py, DrawMode::XOR); // XOR mode in FastDraw logic
                        }
                    }
                }
            }
        }
    }
    
    u8g2->setDrawColor(originalColor);
}

WeatherType FogWeatherEffect::getType() const {
    return WeatherType::FOG;
}