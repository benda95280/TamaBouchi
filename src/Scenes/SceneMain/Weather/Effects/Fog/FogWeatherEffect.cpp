#include "FogWeatherEffect.h"
#include "FastNoiseLite.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include "System/GameContext.h"
#include "DebugUtils.h"
#include "Renderer.h"
#include "Helper/FastDraw.h"

FogWeatherEffect::FogWeatherEffect(GameContext& context)
    : WeatherEffectBase(context) {
}

void FogWeatherEffect::init(unsigned long currentTime) {
    {
        FastNoiseLite fogNoise;
        fogNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
        fogNoise.SetFrequency(0.08f);
        fogNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        fogNoise.SetFractalOctaves(2);
        fogNoise.SetFractalLacunarity(2.0f);
        fogNoise.SetFractalGain(0.5f);
        fogNoise.SetSeed(_context.rng.next(0, 10000));
        _fogCache.precompute(fogNoise);
    }

    _noiseOffsets[0] = (float)_context.rng.next(0, 500);
    _noiseOffsets[1] = (float)_context.rng.next(1000, 1500);

    // Speeds for parallax effect - increased base speed
    _scrollSpeeds[0] = 0.02f;
    _scrollSpeeds[1] = 0.032f;

    {
        FastNoiseLite edgeNoise; // For creating a soft top edge
        edgeNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
        edgeNoise.SetFrequency(0.04f); // Low frequency for smooth top edge
        edgeNoise.SetFractalOctaves(1);
        edgeNoise.SetSeed(_context.rng.next(10000, 20000));
        _edgeCache.precompute(edgeNoise, 1.0f, 0.0f, 0.0f); // Sample along x at y=0
    }
    _edgeNoiseOffset = (float)_context.rng.next(0, 500);

    _fadeController.startFadeIn(FADE_IN_DURATION_MS);
    _densityThreshold = FADE_IN_START_THRESHOLD;

    debugPrint(DebugFeature::WEATHER, "FogWeatherEffect initialized with pre-computed noise.");
}

void FogWeatherEffect::startFadeOut(unsigned long duration) {
    if (_fadeController.isFadingOut()) return;
    _fadeController.startFadeOut(duration);
    _fadeStartDensity = _densityThreshold;
    debugPrintf(DebugFeature::WEATHER, "Fog: Fade-out started. From density %.2f over %lu ms.\r\n",
                static_cast<double>(_fadeStartDensity), duration);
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
    for (int i = 0; i < 2; ++i) {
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

    // Define the vertical zone where fog can appear and fade.
    const int baseFogY = renderer.getHeight() / 2 - 5;
    const int fogHeightVariation = 15;
    const int fogVerticalFadeHeight = 10;
    constexpr int step = 4;
    constexpr float scale0 = 0.04f;
    constexpr float scale1 = 0.08f;

    FastDraw::init(u8g2); // Hoist once outside loops
    const int screenW = renderer.getWidth();
    const int screenH = renderer.getHeight();
    const int offsetX = renderer.getXOffset();
    const int offsetY = renderer.getYOffset();

    const int thresholdInt = std::max(0, std::min(255, static_cast<int>(_densityThreshold * 255.0f)));
    const uint32_t denom = static_cast<uint32_t>(std::max(1, 255 - thresholdInt));
    const uint32_t invRangeQ16 = 65536u / denom;

    for (int x = 0; x < screenW; x += step) {
        uint8_t edgeByte = _edgeCache.get(static_cast<int>(x * 0.05f + _edgeNoiseOffset), 0);
        int columnStartY = baseFogY + ((static_cast<int>(edgeByte) * fogHeightVariation) >> 8);
        int nx0 = static_cast<int>(x * scale0 + _noiseOffsets[0]);
        int nx1 = static_cast<int>(x * scale1 + _noiseOffsets[1]);

        for (int y = columnStartY; y < screenH; y += step) {
            if (y < 0) continue;

            uint32_t n1 = _fogCache.get(nx0, static_cast<int>(y * scale0));
            uint32_t n2 = _fogCache.get(nx1, static_cast<int>(y * scale1));
            uint32_t combined = (n1 * 154u + n2 * 102u) >> 8; // 0.6*n1 + 0.4*n2

            if (static_cast<int>(combined) <= thresholdInt) continue;

            uint32_t baseI_q8 = std::min<uint32_t>(255u, ((combined - static_cast<uint32_t>(thresholdInt)) * invRangeQ16) >> 8);
            int distanceFromWavyTop = y - columnStartY;
            if (distanceFromWavyTop < fogVerticalFadeHeight && fogVerticalFadeHeight > 0) {
                baseI_q8 = (baseI_q8 * static_cast<uint32_t>(distanceFromWavyTop)) / static_cast<uint32_t>(fogVerticalFadeHeight);
            }

            // step * step * 0.75 = 12 max pixels per 4x4 cell
            int pixelsToDraw = static_cast<int>((baseI_q8 * 12u + 128u) >> 8);
            if (pixelsToDraw <= 0) continue;

            uint32_t r = _context.rng.next();
            int bitsLeft = 32;
            for (int p = 0; p < pixelsToDraw; ++p) {
                if (bitsLeft < 4) {
                    r = _context.rng.next();
                    bitsLeft = 32;
                }
                int px = x + static_cast<int>(r & 3u);
                int py = y + static_cast<int>((r >> 2) & 3u);
                r >>= 4;
                bitsLeft -= 4;
                if (px < screenW && py < screenH) {
                    FastDraw::drawPixel(offsetX + px, offsetY + py, DrawMode::XOR);
                }
            }
        }
    }
}

WeatherType FogWeatherEffect::getType() const {
    return WeatherType::FOG;
}