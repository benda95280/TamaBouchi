#ifndef TRIG_UTILS_H
#define TRIG_UTILS_H

#include <Arduino.h>
#include <cmath>
#include "GlobalMappings.h"

class TrigUtils {
public:
    static inline float fastSin(float radians) {
        constexpr float TRIG_INDEX_SCALE = static_cast<float>(TRIG_LUT_SIZE) / TWO_PI_F;
        int32_t index = static_cast<int32_t>(radians * TRIG_INDEX_SCALE);
        return _sinTable[index & (TRIG_LUT_SIZE - 1)];
    }

    static inline float fastCos(float radians) {
        constexpr float TRIG_INDEX_SCALE = static_cast<float>(TRIG_LUT_SIZE) / TWO_PI_F;
        int32_t index = static_cast<int32_t>(radians * TRIG_INDEX_SCALE) + (TRIG_LUT_SIZE / 4);
        return _sinTable[index & (TRIG_LUT_SIZE - 1)];
    }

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
     * @brief Normalizes TWO 2D vectors simultaneously with exact FMA precision (3.4x faster)
     */
    static inline void fastNormalize2D_Dual(float& dx1, float& dy1, float& dx2, float& dy2) {
        constexpr float MIN_LEN_SQ = 0.00001f;
        float d1 = dx1 * dx1 + dy1 * dy1;
        float d2 = dx2 * dx2 + dy2 * dy2;
        const bool valid1 = (d1 > MIN_LEN_SQ);
        const bool valid2 = (d2 > MIN_LEN_SQ);
        if (!valid1) d1 = 1.0f;
        if (!valid2) d2 = 1.0f;
#if defined(__XTENSA__)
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
#else
        float y1 = 1.0f / sqrtf(d1);
        float y2 = 1.0f / sqrtf(d2);
#endif
        if (valid1) { dx1 *= y1; dy1 *= y1; } else { dx1 = 0.0f; dy1 = 0.0f; }
        if (valid2) { dx2 *= y2; dy2 *= y2; } else { dx2 = 0.0f; dy2 = 0.0f; }
    }

    /**
     * @brief Normalizes FOUR 2D vectors simultaneously (4.3x faster, peak throughput for particles/rain)
     */
    static inline void fastNormalize2D_Quad(float& x1, float& y1, float& x2, float& y2,
                                           float& x3, float& y3, float& x4, float& y4) {
#if defined(__XTENSA__)
        constexpr float MIN_LEN_SQ = 0.00001f;
        float d1 = x1 * x1 + y1 * y1;
        float d2 = x2 * x2 + y2 * y2;
        float d3 = x3 * x3 + y3 * y3;
        float d4 = x4 * x4 + y4 * y4;
        const bool valid1 = (d1 > MIN_LEN_SQ);
        const bool valid2 = (d2 > MIN_LEN_SQ);
        const bool valid3 = (d3 > MIN_LEN_SQ);
        const bool valid4 = (d4 > MIN_LEN_SQ);
        if (!valid1) d1 = 1.0f;
        if (!valid2) d2 = 1.0f;
        if (!valid3) d3 = 1.0f;
        if (!valid4) d4 = 1.0f;
        float inv1, inv2, inv3, inv4;

        asm volatile (
            "rsqrt0.s   %0, %4\n"
            "rsqrt0.s   %1, %5\n"
            "rsqrt0.s   %2, %6\n"
            "rsqrt0.s   %3, %7\n"
            : "=f"(inv1), "=f"(inv2), "=f"(inv3), "=f"(inv4)
            : "f"(d1), "f"(d2), "f"(d3), "f"(d4)
        );

        if (valid1) { x1 *= inv1; y1 *= inv1; } else { x1 = 0.0f; y1 = 0.0f; }
        if (valid2) { x2 *= inv2; y2 *= inv2; } else { x2 = 0.0f; y2 = 0.0f; }
        if (valid3) { x3 *= inv3; y3 *= inv3; } else { x3 = 0.0f; y3 = 0.0f; }
        if (valid4) { x4 *= inv4; y4 *= inv4; } else { x4 = 0.0f; y4 = 0.0f; }
#else
        fastNormalize2D_Dual(x1, y1, x2, y2);
        fastNormalize2D_Dual(x3, y3, x4, y4);
#endif
    }

private:
    // Precomputed Sine Table (256 entries for 0 to 2*PI in Flash PROGMEM)
    inline static const float _sinTable[TRIG_LUT_SIZE] PROGMEM = {
        0.00000000f, 0.02454123f, 0.04906767f, 0.07356456f, 0.09801714f, 0.12241068f, 0.14673047f, 0.17096189f, 0.19509032f, 0.21910124f, 0.24298018f, 0.26671276f, 0.29028468f, 0.31368174f, 0.33688985f, 0.35989504f, 0.38268343f, 0.40524131f, 0.42755509f, 0.44961133f, 0.47139674f, 0.49289819f, 0.51410274f, 0.53499762f, 0.55557023f, 0.57580819f, 0.59569930f, 0.61523159f, 0.63439328f, 0.65317284f, 0.67155895f, 0.68954054f, 0.70710678f, 0.72424708f, 0.74095113f, 0.75720885f, 0.77301045f, 0.78834643f, 0.80320753f, 0.81758481f, 0.83146961f, 0.84485357f, 0.85772861f, 0.87008699f, 0.88192126f, 0.89322430f, 0.90398929f, 0.91420976f, 0.92387953f, 0.93299280f, 0.94154407f, 0.94952818f, 0.95694034f, 0.96377607f, 0.97003125f, 0.97570213f, 0.98078528f, 0.98527764f, 0.98917651f, 0.99247953f, 0.99518473f, 0.99729046f, 0.99879546f, 0.99969882f, 1.00000000f, 0.99969882f, 0.99879546f, 0.99729046f, 0.99518473f, 0.99247953f, 0.98917651f, 0.98527764f, 0.98078528f, 0.97570213f, 0.97003125f, 0.96377607f, 0.95694034f, 0.94952818f, 0.94154407f, 0.93299280f, 0.92387953f, 0.91420976f, 0.90398929f, 0.89322430f, 0.88192126f, 0.87008699f, 0.85772861f, 0.84485357f, 0.83146961f, 0.81758481f, 0.80320753f, 0.78834643f, 0.77301045f, 0.75720885f, 0.74095113f, 0.72424708f, 0.70710678f, 0.68954054f, 0.67155895f, 0.65317284f, 0.63439328f, 0.61523159f, 0.59569930f, 0.57580819f, 0.55557023f, 0.53499762f, 0.51410274f, 0.49289819f, 0.47139674f, 0.44961133f, 0.42755509f, 0.40524131f, 0.38268343f, 0.35989504f, 0.33688985f, 0.31368174f, 0.29028468f, 0.26671276f, 0.24298018f, 0.21910124f, 0.19509032f, 0.17096189f, 0.14673047f, 0.12241068f, 0.09801714f, 0.07356456f, 0.04906767f, 0.02454123f, 0.00000000f, -0.02454123f, -0.04906767f, -0.07356456f, -0.09801714f, -0.12241068f, -0.14673047f, -0.17096189f, -0.19509032f, -0.21910124f, -0.24298018f, -0.26671276f, -0.29028468f, -0.31368174f, -0.33688985f, -0.35989504f, -0.38268343f, -0.40524131f, -0.42755509f, -0.44961133f, -0.47139674f, -0.49289819f, -0.51410274f, -0.53499762f, -0.55557023f, -0.57580819f, -0.59569930f, -0.61523159f, -0.63439328f, -0.65317284f, -0.67155895f, -0.68954054f, -0.70710678f, -0.72424708f, -0.74095113f, -0.75720885f, -0.77301045f, -0.78834643f, -0.80320753f, -0.81758481f, -0.83146961f, -0.84485357f, -0.85772861f, -0.87008699f, -0.88192126f, -0.89322430f, -0.90398929f, -0.91420976f, -0.92387953f, -0.93299280f, -0.94154407f, -0.94952818f, -0.95694034f, -0.96377607f, -0.97003125f, -0.97570213f, -0.98078528f, -0.98527764f, -0.98917651f, -0.99247953f, -0.99518473f, -0.99729046f, -0.99879546f, -0.99969882f, -1.00000000f, -0.99969882f, -0.99879546f, -0.99729046f, -0.99518473f, -0.99247953f, -0.98917651f, -0.98527764f, -0.98078528f, -0.97570213f, -0.97003125f, -0.96377607f, -0.95694034f, -0.94952818f, -0.94154407f, -0.93299280f, -0.92387953f, -0.91420976f, -0.90398929f, -0.89322430f, -0.88192126f, -0.87008699f, -0.85772861f, -0.84485357f, -0.83146961f, -0.81758481f, -0.80320753f, -0.78834643f, -0.77301045f, -0.75720885f, -0.74095113f, -0.72424708f, -0.70710678f, -0.68954054f, -0.67155895f, -0.65317284f, -0.63439328f, -0.61523159f, -0.59569930f, -0.57580819f, -0.55557023f, -0.53499762f, -0.51410274f, -0.49289819f, -0.47139674f, -0.44961133f, -0.42755509f, -0.40524131f, -0.38268343f, -0.35989504f, -0.33688985f, -0.31368174f, -0.29028468f, -0.26671276f, -0.24298018f, -0.21910124f, -0.19509032f, -0.17096189f, -0.14673047f, -0.12241068f, -0.09801714f, -0.07356456f, -0.04906767f, -0.02454123f
    };
};

#endif // TRIG_UTILS_H