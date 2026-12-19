#ifndef FIXED_POINT_H
#define FIXED_POINT_H

#include <stdint.h>

// Q16.16 Fixed Point Helpers (type-safe, no macro double evaluation)
inline constexpr int FP_SHIFT = 16;

constexpr inline int32_t FLOAT_TO_FP(float x) {
    return static_cast<int32_t>(x * 65536.0f);
}

constexpr inline int32_t FP_TO_INT(int32_t x) {
    return x >> FP_SHIFT;
}

// Multiply two FP numbers (requires 64-bit intermediate to prevent overflow)
constexpr inline int32_t FP_MUL(int32_t a, int32_t b) {
    return static_cast<int32_t>((static_cast<int64_t>(a) * static_cast<int64_t>(b)) >> FP_SHIFT);
}

#endif // FIXED_POINT_H
