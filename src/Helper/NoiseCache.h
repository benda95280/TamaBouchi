#ifndef NOISE_CACHE_H
#define NOISE_CACHE_H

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
        for(uint16_t y = 0; y < H; ++y) {
            for(uint16_t x = 0; x < W; ++x) {
                // Sample the 4 corners to blend a seamless torus
                float v1 = noise.GetNoise(x * scale + offsetX, y * scale + offsetY);
                float v2 = noise.GetNoise((x - W) * scale + offsetX, y * scale + offsetY);
                float v3 = noise.GetNoise(x * scale + offsetX, (y - H) * scale + offsetY);
                float v4 = noise.GetNoise((x - W) * scale + offsetX, (y - H) * scale + offsetY);

                float blendX = (float)x / W;
                float blendY = (float)y / H;

                float valTop = v1 * (1 - blendX) + v2 * blendX;
                float valBot = v3 * (1 - blendX) + v4 * blendX;
                float val = valTop * (1 - blendY) + valBot * blendY;

                map[y][x] = static_cast<uint8_t>((val + 1.0f) * 127.5f);
            }
        }
    }

    /**
     * @brief Gets a cached noise value with wrapping support.
     * Uses bitmask for power-of-two dimensions and Lemire FastRange for arbitrary dimensions.
     */
    [[nodiscard]] inline uint8_t get(int x, int y) const {
        if constexpr ((W & (W - 1)) == 0 && (H & (H - 1)) == 0) {
            return map[y & (H - 1)][x & (W - 1)];
        } else {
            uint32_t ux = static_cast<uint32_t>(x);
            uint32_t uy = static_cast<uint32_t>(y);
            uint32_t mx = static_cast<uint32_t>((static_cast<uint64_t>(ux) * W) >> 32);
            uint32_t my = static_cast<uint32_t>((static_cast<uint64_t>(uy) * H) >> 32);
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
