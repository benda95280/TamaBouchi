#include "BenchPage2_SqrtAtan2.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>

float BenchPage2_SqrtAtan2::sqrt_Std(float x) {
    return sqrtf(x);
}

float BenchPage2_SqrtAtan2::sqrt_FastFPU(float x) {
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

uint32_t BenchPage2_SqrtAtan2::isqrt_Integer(uint32_t val) {
    uint32_t temp, g = 0;
    uint32_t b = 0x8000;
    uint32_t bshft = 15;
    do {
        if (val >= (temp = (((g << 1) + b) << bshft--))) {
            g += b;
            val -= temp;
        }
    } while (b >>= 1);
    return g;
}

float BenchPage2_SqrtAtan2::atan2_Std(float y, float x) {
    return atan2f(y, x);
}

float BenchPage2_SqrtAtan2::atan2_FastApproximation(float y, float x) {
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

void BenchPage2_SqrtAtan2::run(const BenchmarkTestData& data) {
    // 1. Sqrt Std (BASELINE)
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += sqrt_Std(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "sqrtf (Std)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Sqrt Fast FPU
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += sqrt_FastFPU(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "sqrt (FastFPU)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. Integer Sqrt
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += isqrt_Integer(static_cast<uint32_t>(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]));
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "isqrt (Integer)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. Atan2 Std (BASELINE)
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int sIdx = i & (BenchmarkTestData::TEST_SAMPLES - 1);
            sink += atan2_Std(data.testVecY[sIdx], data.testVecX[sIdx]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "atan2f (Std)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 5. Atan2 Fast Approx
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int sIdx = i & (BenchmarkTestData::TEST_SAMPLES - 1);
            sink += atan2_FastApproximation(data.testVecY[sIdx], data.testVecX[sIdx]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "atan2 (Approx)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[3].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}