#include "BenchPage4_SinPrng.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <bit>
#include "../../../Helper/TrigUtils.h"

float BenchPage4_SinPrng::sin_FlashLUT(float rad) {
    return TrigUtils::fastSin(rad);
}

float BenchPage4_SinPrng::sin_PureFPU(float rad) {
    while (rad > PI_F)  rad -= TWO_PI_F;
    while (rad < -PI_F) rad += TWO_PI_F;
    return (16.0f * rad * (PI_F - fabsf(rad))) / (5.0f * PI_F * PI_F - 4.0f * fabsf(rad) * (PI_F - fabsf(rad)));
}

float BenchPage4_SinPrng::rng_StdDiv(uint32_t r) {
    return static_cast<float>(r) / static_cast<float>(UINT32_MAX);
}

float BenchPage4_SinPrng::rng_BitCast(uint32_t r) {
    uint32_t val = (r >> 9) | 0x3F800000;
    return std::bit_cast<float>(val) - 1.0f;
}

float BenchPage4_SinPrng::rng_MulShift(uint32_t r) {
    return static_cast<float>(r >> 8) * (1.0f / 16777216.0f);
}

uint32_t BenchPage4_SinPrng::prng_Xorshift32(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

uint32_t BenchPage4_SinPrng::prng_SplitMix32(uint32_t& state) {
    uint32_t z = (state += 0x9E3779B9u);
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    return z ^ (z >> 16);
}

uint32_t BenchPage4_SinPrng::prng_LCG(uint32_t& state) {
    return state = state * 1664525u + 1013904223u;
}

void BenchPage4_SinPrng::run(const BenchmarkTestData& data) {
    // 1. Sin Flash LUT (BASELINE)
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += sin_FlashLUT(data.testAngles[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "sin (FlashLUT)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Sin Pure FPU
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += sin_PureFPU(data.testAngles[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "sin (PureFPU)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. RNG Div (BASELINE)
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += rng_StdDiv(static_cast<uint32_t>(i * 1664525 + 1013904223));
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "RNG (Div)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 4. RNG BitCast
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += rng_BitCast(static_cast<uint32_t>(i * 1664525 + 1013904223));
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "RNG (BitCast)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[2].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 5. RNG MulShift
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += rng_MulShift(static_cast<uint32_t>(i * 1664525 + 1013904223));
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "RNG (MulShift)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[2].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 6. PRNG Xorshift32
    {
        uint32_t state = 0x12345678;
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += prng_Xorshift32(state);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[5] = { "PRNG(Xorshift)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 7. PRNG SplitMix32
    {
        uint32_t state = 0x12345678;
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += prng_SplitMix32(state);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[6] = { "PRNG(SplitMix)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[5].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 8. PRNG LCG
    {
        uint32_t state = 0x12345678;
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += prng_LCG(state);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[7] = { "PRNG (LCG)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[5].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}