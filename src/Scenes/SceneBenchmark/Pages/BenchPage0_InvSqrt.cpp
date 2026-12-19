#include "BenchPage0_InvSqrt.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <bit>

float BenchPage0_InvSqrt::invSqrt_Carmack(float x) {
    float xhalf = 0.5f * x;
    uint32_t i = std::bit_cast<uint32_t>(x);
    i = 0x5f3759df - (i >> 1);
    float y = std::bit_cast<float>(i);
    return y * (1.5f - xhalf * y * y);
}

float BenchPage0_InvSqrt::invSqrt_StdFPU(float x) {
    return 1.0f / sqrtf(x);
}

float BenchPage0_InvSqrt::invSqrt_XtensaRaw(float x) {
#if defined(__XTENSA__)
    float y;
    asm volatile ("rsqrt0.s %0, %1" : "=f"(y) : "f"(x));
    return y;
#else
    return 1.0f / sqrtf(x);
#endif
}

float BenchPage0_InvSqrt::invSqrt_XtensaNativeNR(float x) {
#if defined(__XTENSA__)
    float y;
    asm volatile ("rsqrt0.s %0, %1" : "=f"(y) : "f"(x));
    return y * (1.5f - 0.5f * x * y * y);
#else
    return 1.0f / sqrtf(x);
#endif
}

float BenchPage0_InvSqrt::invSqrt_LibgccFMA(float x) {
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

void BenchPage0_InvSqrt::run(const BenchmarkTestData& data) {
    auto runScalar = [&](int idx, const char* name, float (*func)(float)) {
        _results[idx] = runBenchmark<float>(name, BenchmarkTestData::BENCH_ITERATIONS,
                                            static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS), 0.0f, [&](int i) {
            return func(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
        });
    };

    runScalar(0, "Carmack (Q3)", invSqrt_Carmack);
    runScalar(1, "Std FPU 1/x",  invSqrt_StdFPU); // BASELINE
    runScalar(2, "rsqrt0 (Raw)", invSqrt_XtensaRaw);
    runScalar(3, "rsqrt0 + 1NR", invSqrt_XtensaNativeNR);
    runScalar(4, "Libgcc FMA",   invSqrt_LibgccFMA);

    benchComputeSpeedups(_results, 1);
}