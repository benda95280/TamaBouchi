#pragma once

#include <stdint.h>
#include <esp_random.h>

/**
 * @brief A fast pseudo-random number generator using Xorshift algorithm.
 * 
 * Faster and more CPU-efficient than Arduino's random() or esp_random(),
 * making it ideal for tight loops in particle systems, weather effects, and animations.
 * 
 * Note: Not cryptographically secure.
 */
class FastRNG {
private:
    uint32_t _state;

public:
    /**
     * @brief Construct a new FastRNG object.
     * @param seed The initial seed value. Defaults to 0x12345678.
     */
    explicit FastRNG(uint32_t seed = 0x12345678) : _state(seed == 0 ? 0x12345678 : seed) {}

    /**
     * @brief Generates the next 32-bit random number.
     * @return uint32_t A random number.
     */
    [[nodiscard]] inline uint32_t next() {
        _state ^= _state << 13;
        _state ^= _state >> 17;
        _state ^= _state << 5;
        return _state;
    }

/**
     * @brief Generates a random number in [0, max) using Lemire's FastRange (zero division).
     */
    [[nodiscard]] inline uint32_t next(uint32_t max) {
        return static_cast<uint32_t>((static_cast<uint64_t>(next()) * max) >> 32);
    }

    /**
     * @brief Generates a random number in [min, max) using Lemire's FastRange.
     */
    [[nodiscard]] inline int32_t next(int32_t min, int32_t max) {
        if (min >= max) return min;
        return min + static_cast<int32_t>(next(static_cast<uint32_t>(max - min)));
    }

    /**
     * @brief Generates a random float in [0.0, 1.0) using 24-bit mantissa scaling (1 mul.s).
     */
    [[nodiscard]] inline float nextFloat() {
        return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f);
    }


    /**
     * @brief Generates a random float in [min, max).
     */
    [[nodiscard]] inline float nextFloat(float min, float max) {
        return min + nextFloat() * (max - min);
    }

    /**
     * @brief Seeds the RNG with a new value.
     * @param seed The new seed.
     */
    inline void seed(uint32_t seed) {
        _state = (seed == 0 ? 0x12345678 : seed);
    }

    /**
     * @brief Shared fallback instance for components constructed without an injected GameContext::rng.
     * Seeded once on first use from hardware entropy (esp_random()).
     */
    [[nodiscard]] static inline FastRNG& fallback() {
        static FastRNG instance(esp_random() ^ 0x9E3779B9u);
        return instance;
    }
};
