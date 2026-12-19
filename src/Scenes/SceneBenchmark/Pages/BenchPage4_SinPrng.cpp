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
    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    _results[0] = runBenchmark<float>("sin (FlashLUT)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        return sin_FlashLUT(data.testAngles[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
    });
    _results[1] = runBenchmark<float>("sin (PureFPU)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return sin_PureFPU(data.testAngles[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
    });
    _results[2] = runBenchmark<float>("RNG (Div)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        return rng_StdDiv(static_cast<uint32_t>(i * 1664525 + 1013904223));
    });
    _results[3] = runBenchmark<float>("RNG (BitCast)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[2].avgCycles, [&](int i) {
        return rng_BitCast(static_cast<uint32_t>(i * 1664525 + 1013904223));
    });
    _results[4] = runBenchmark<float>("RNG (MulShift)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[2].avgCycles, [&](int i) {
        return rng_MulShift(static_cast<uint32_t>(i * 1664525 + 1013904223));
    });

    uint32_t state5 = 0x12345678, state6 = 0x12345678, state7 = 0x12345678;
    _results[5] = runBenchmark<uint32_t>("PRNG(Xorshift)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int) {
        return prng_Xorshift32(state5);
    });
    _results[6] = runBenchmark<uint32_t>("PRNG(SplitMix)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[5].avgCycles, [&](int) {
        return prng_SplitMix32(state6);
    });
    _results[7] = runBenchmark<uint32_t>("PRNG (LCG)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[5].avgCycles, [&](int) {
        return prng_LCG(state7);
    });
}