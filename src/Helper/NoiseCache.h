#ifndef NOISE_CACHE_H
#define NOISE_CACHE_H

#include <algorithm>
#include <cstdint>
#include "FastNoiseLite.h"

/**
 * @brief A utility class to precompute and cache noise values in a 2D grid.
 * Useful for performance-critical noise lookups, like background effects.
 * 
 * @tparam W Width of the cache
 * @tparam H Height of the cache
 */
template<uint16_t W, uint16_t H>
class NoiseCache {
    uint8_t map[H][W];

public:
    /**
     * @brief Precomputes noise values and stores them in the cache.
     * Maps noise range [-1.0, 1.0] to [0, 255].
     * 
     * @param noise The FastNoiseLite instance to use
     * @param scale Scaling factor for x and y coordinates
     * @param offsetX X offset for noise sampling
     * @param offsetY Y offset for noise sampling
     */
    void precompute(FastNoiseLite& noise, float scale = 1.0f, float offsetX = 0.0f, float offsetY = 0.0f) {
        const float invW = 1.0f / static_cast<float>(W);
        const float wrapOffsetX = -static_cast<float>(W) * scale + offsetX;

        if constexpr (H == 1) {
            // Validated 1.9x faster on ESP32 (BenchPage31): when H == 1, blendY == 0 so v3/v4 contribute 0.
            for (uint16_t x = 0; x < W; ++x) {
                const float fx = static_cast<float>(x);
                const float nx = fx * scale + offsetX;
                const float nxWrap = fx * scale + wrapOffsetX;

                float v1 = noise.GetNoise(nx, offsetY);
                float v2 = noise.GetNoise(nxWrap, offsetY);

                const float blendX = fx * invW;
                const float invBlendX = 1.0f - blendX;
                float val = v1 * invBlendX + v2 * blendX;

                map[0][x] = static_cast<uint8_t>(std::clamp(static_cast<int>((val + 1.0f) * 127.5f), 0, 255));
            }
            return;
        }

        const float invH = 1.0f / static_cast<float>(H);
        const float wrapOffsetY = -static_cast<float>(H) * scale + offsetY;

        for (uint16_t y = 0; y < H; ++y) {
            const float fy = static_cast<float>(y);
            const float ny = fy * scale + offsetY;
            const float nyWrap = fy * scale + wrapOffsetY;
            const float blendY = fy * invH;
            const float invBlendY = 1.0f - blendY;

            for (uint16_t x = 0; x < W; ++x) {
                const float fx = static_cast<float>(x);
                const float nx = fx * scale + offsetX;
                const float nxWrap = fx * scale + wrapOffsetX;

                // Sample the 4 corners to blend a seamless torus
                float v1 = noise.GetNoise(nx, ny);
                float v2 = noise.GetNoise(nxWrap, ny);
                float v3 = noise.GetNoise(nx, nyWrap);
                float v4 = noise.GetNoise(nxWrap, nyWrap);

                const float blendX = fx * invW;
                const float invBlendX = 1.0f - blendX;

                float valTop = v1 * invBlendX + v2 * blendX;
                float valBot = v3 * invBlendX + v4 * blendX;
                float val = valTop * invBlendY + valBot * blendY;

                map[y][x] = static_cast<uint8_t>(std::clamp(static_cast<int>((val + 1.0f) * 127.5f), 0, 255));
            }
        }
    }

    /**
     * @brief Gets a cached noise value with wrapping support.
     * Uses bitmask for power-of-two dimensions and signed modulo for arbitrary dimensions.
     */
    [[nodiscard]] inline uint8_t get(int x, int y) const {
        if constexpr ((W & (W - 1)) == 0 && (H & (H - 1)) == 0) {
            return map[y & (H - 1)][x & (W - 1)];
        } else {
            int mx = x % static_cast<int>(W);
            if (mx < 0) mx += W;
            int my = y % static_cast<int>(H);
            if (my < 0) my += H;
            return map[my][mx];
        }
    }

    /**
     * @brief Gets a cached noise value without wrapping.
     * Faster than get() but requires x < W and y < H.
     */
    [[nodiscard]] uint8_t getDirect(uint16_t x, uint16_t y) const {
        return map[y][x];
    }

    constexpr uint16_t getWidth() const { return W; }
    constexpr uint16_t getHeight() const { return H; }
};

#endif // NOISE_CACHE_H
