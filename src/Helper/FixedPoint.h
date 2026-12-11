#ifndef FIXED_POINT_H
#define FIXED_POINT_H

#include <stdint.h>

// Q16.16 Fixed Point Macros
#define FP_SHIFT 16
#define FLOAT_TO_FP(x) (static_cast<int32_t>((x) * 65536.0f))
#define INT_TO_FP(x)   (static_cast<int32_t>(x) << FP_SHIFT)
#define FP_TO_INT(x)   ((x) >> FP_SHIFT)
#define FP_TO_FLOAT(x) (static_cast<float>(x) / 65536.0f)

// Multiply two FP numbers (requires 64-bit intermediate to prevent overflow)
#define FP_MUL(a, b)   (static_cast<int32_t>((static_cast<int64_t>(a) * (b)) >> FP_SHIFT))

#endif // FIXED_POINT_H
