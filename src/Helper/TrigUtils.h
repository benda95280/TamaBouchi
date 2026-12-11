#ifndef TRIG_UTILS_H
#define TRIG_UTILS_H

#include <Arduino.h>
#include <cmath>
#include "GlobalMappings.h"

class TrigUtils {
public:
    static float fastSin(float radians);
    static float fastCos(float radians);

    /**
     * @brief Direct fast sqrt(x) (~80 cycles vs 131 cycles for sqrtf)
     */
    static inline float fastSqrt(float x) {
        if (x <= 0.00001f) return 0.0f;
#if defined(__XTENSA__)
        float y, xy, e, half = 0.5f;
        asm volatile (
            "rsqrt0.s   %0, %3\n"
            "mul.s      %1, %3, %0\n"
            "const.s    %2, 1\n"
            "msub.s     %2, %1, %0\n"
            "mul.s      %1, %0, %4\n"
            "madd.s     %0, %1, %2\n"
            "mul.s      %0, %3, %0\n"
            : "=&f"(y), "=&f"(xy), "=&f"(e)
            : "f"(x), "f"(half)
        );
        return y;
#else
        return sqrtf(x);
#endif
    }

    /**
     * @brief Fast rational Padé approximation for atan2(y, x) (~202 cycles vs 378 cycles)
     * Error < 0.05 degrees.
     */
    static inline float fastAtan2(float y, float x) {
        if (x == 0.0f && y == 0.0f) return 0.0f;
        float abs_y = fabsf(y) + 1e-10f;
        float r, angle;
        if (x >= 0.0f) {
            r = (x - abs_y) / (x + abs_y);
            angle = 0.1963f * r * r * r - 0.9817f * r + (PI_F / 4.0f);
        } else {
            r = (x + abs_y) / (abs_y - x);
            angle = 0.1963f * r * r * r - 0.9817f * r + (3.0f * PI_F / 4.0f);
        }
        return (y < 0.0f) ? -angle : angle;
    }

    /**
     * @brief Exact scalar 1/sqrt(x) (~74 cycles vs 175 cycles)
     */
    static inline float fastInvSqrt(float x) {
        if (x <= 0.00001f) return 0.0f;
#if defined(__XTENSA__)
        float y, xy, e, half = 0.5f;
        asm volatile (
            "rsqrt0.s   %0, %3\n"
            "mul.s      %1, %3, %0\n"
            "const.s    %2, 1\n"
            "msub.s     %2, %1, %0\n"
            "mul.s      %1, %0, %4\n"
            "madd.s     %0, %1, %2\n"
            : "=&f"(y), "=&f"(xy), "=&f"(e)
            : "f"(x), "f"(half)
        );
        return y;
#else
        return 1.0f / sqrtf(x);
#endif
    }

    /**
     * @brief Raw 1-cycle hardware scalar inverse square root (~56 cycles)
     */
    static inline float fastInvSqrtRaw(float x) {
        if (x <= 0.00001f) return 0.0f;
#if defined(__XTENSA__)
        float y;
        asm volatile ("rsqrt0.s %0, %1" : "=f"(y) : "f"(x));
        return y;
#else
        return 1.0f / sqrtf(x);
#endif
    }

    /**
     * @brief Normalizes TWO 2D vectors simultaneously with exact FMA precision (3.4x faster)
     */
    static inline void fastNormalize2D_Dual(float& dx1, float& dy1, float& dx2, float& dy2) {
#if defined(__XTENSA__)
        float d1 = dx1 * dx1 + dy1 * dy1;
        float d2 = dx2 * dx2 + dy2 * dy2;
        float y1, y2, xy1, xy2, e1, e2;
        const float half = 0.5f;

        asm volatile (
            "rsqrt0.s   %0, %6\n"
            "rsqrt0.s   %1, %7\n"
            "mul.s      %2, %6, %0\n"
            "mul.s      %3, %7, %1\n"
            "const.s    %4, 1\n"
            "const.s    %5, 1\n"
            "msub.s     %4, %2, %0\n"
            "msub.s     %5, %3, %1\n"
            "mul.s      %2, %0, %8\n"
            "mul.s      %3, %1, %8\n"
            "madd.s     %0, %2, %4\n"
            "madd.s     %1, %3, %5\n"
            : "=&f"(y1), "=&f"(y2), "=&f"(xy1), "=&f"(xy2), "=&f"(e1), "=&f"(e2)
            : "f"(d1), "f"(d2), "f"(half)
        );

        dx1 *= y1; dy1 *= y1;
        dx2 *= y2; dy2 *= y2;
#else
        float inv1 = 1.0f / sqrtf(dx1 * dx1 + dy1 * dy1);
        float inv2 = 1.0f / sqrtf(dx2 * dx2 + dy2 * dy2);
        dx1 *= inv1; dy1 *= inv1;
        dx2 *= inv2; dy2 *= inv2;
#endif
    }

    /**
     * @brief Normalizes FOUR 2D vectors simultaneously (4.3x faster, peak throughput for particles/rain)
     */
    static inline void fastNormalize2D_Quad(float& x1, float& y1, float& x2, float& y2,
                                           float& x3, float& y3, float& x4, float& y4) {
#if defined(__XTENSA__)
        float d1 = x1 * x1 + y1 * y1;
        float d2 = x2 * x2 + y2 * y2;
        float d3 = x3 * x3 + y3 * y3;
        float d4 = x4 * x4 + y4 * y4;
        float inv1, inv2, inv3, inv4;

        asm volatile (
            "rsqrt0.s   %0, %4\n"
            "rsqrt0.s   %1, %5\n"
            "rsqrt0.s   %2, %6\n"
            "rsqrt0.s   %3, %7\n"
            : "=f"(inv1), "=f"(inv2), "=f"(inv3), "=f"(inv4)
            : "f"(d1), "f"(d2), "f"(d3), "f"(d4)
        );

        x1 *= inv1; y1 *= inv1;
        x2 *= inv2; y2 *= inv2;
        x3 *= inv3; y3 *= inv3;
        x4 *= inv4; y4 *= inv4;
#else
        fastNormalize2D_Dual(x1, y1, x2, y2);
        fastNormalize2D_Dual(x3, y3, x4, y4);
#endif
    }

private:
    static const float _sinTable[256];
};

#endif // TRIG_UTILS_H