#include "BenchPage2_SqrtAtan2.h"
#include "../../../Helper/TrigUtils.h"
#include <cmath>

float BenchPage2_SqrtAtan2::sqrt_Std(float x) {
    return sqrtf(x);
}

float BenchPage2_SqrtAtan2::sqrt_FastFPU(float x) {
    return TrigUtils::fastSqrt(x);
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
    return TrigUtils::fastAtan2(y, x);
}

void BenchPage2_SqrtAtan2::run(const BenchmarkTestData& data) {
    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    _results[0] = runBenchmark<float>("sqrtf (Std)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        return sqrt_Std(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
    });
    _results[1] = runBenchmark<float>("sqrt (FastFPU)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return sqrt_FastFPU(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
    });
    _results[2] = runBenchmark<uint32_t>("isqrt (Integer)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return isqrt_Integer(static_cast<uint32_t>(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]));
    });
    _results[3] = runBenchmark<float>("atan2f (Std)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        int sIdx = i & (BenchmarkTestData::TEST_SAMPLES - 1);
        return atan2_Std(data.testVecY[sIdx], data.testVecX[sIdx]);
    });
    _results[4] = runBenchmark<float>("atan2 (Approx)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[3].avgCycles, [&](int i) {
        int sIdx = i & (BenchmarkTestData::TEST_SAMPLES - 1);
        return atan2_FastApproximation(data.testVecY[sIdx], data.testVecX[sIdx]);
    });
}