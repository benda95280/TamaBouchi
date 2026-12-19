#include "BenchPage29_RngCompare.h"
#include <Arduino.h>
#include "../../../Helper/FastRNG.h"
#include "../../../DebugUtils.h"

void BenchPage29_RngCompare::run(const BenchmarkTestData&) {
    constexpr int ITERS = BenchmarkTestData::BENCH_ITERATIONS;
    constexpr float kDiv = static_cast<float>(ITERS);

    FastRNG fastRng(esp_random() ^ 0xA5A55A5Au);

    // 1. Range [0, 1000)
    _results[0] = runBenchmark<uint32_t>("rnd(1000)", ITERS, kDiv, 0.0f, [&](int) {
        return static_cast<uint32_t>(random(1000));
    });
    _results[1] = runBenchmark<uint32_t>("fast(1000)", ITERS, kDiv, _results[0].avgCycles, [&](int) {
        return fastRng.next(1000u);
    });

    // 2. Signed range [-50, 51)
    _results[2] = runBenchmark<int32_t>("rnd(-50,51)", ITERS, kDiv, 0.0f, [&](int) {
        return static_cast<int32_t>(random(-50, 51));
    });
    _results[3] = runBenchmark<int32_t>("fast(-50,51)", ITERS, kDiv, _results[2].avgCycles, [&](int) {
        return fastRng.next(-50, 51);
    });

    // 3. Normalized float [0.0f, 1.0f)
    _results[4] = runBenchmark<float>("rnd()/100f", ITERS, kDiv, 0.0f, [&](int) {
        return static_cast<float>(random(0, 100)) / 100.0f;
    });
    _results[5] = runBenchmark<float>("fastFloat()", ITERS, kDiv, _results[4].avgCycles, [&](int) {
        return fastRng.nextFloat();
    });

    // Verification: bounds & mean sanity check
    uint32_t rMin = UINT32_MAX, rMax = 0, rOob = 0;
    uint32_t fMin = UINT32_MAX, fMax = 0, fOob = 0;
    uint64_t rSum = 0, fSum = 0;
    float rFloatSum = 0.0f, fFloatSum = 0.0f;
    constexpr int VERIFY_N = 2000;
    for (int i = 0; i < VERIFY_N; ++i) {
        uint32_t rv = static_cast<uint32_t>(random(1000));
        uint32_t fv = fastRng.next(1000u);
        if (rv < rMin) rMin = rv;
        if (rv > rMax) rMax = rv;
        if (rv >= 1000u) ++rOob;
        rSum += rv;

        if (fv < fMin) fMin = fv;
        if (fv > fMax) fMax = fv;
        if (fv >= 1000u) ++fOob;
        fSum += fv;

        rFloatSum += static_cast<float>(random(0, 100)) / 100.0f;
        fFloatSum += fastRng.nextFloat();
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify n=%d] rnd(1000): [%lu..%lu] mean=%.1f oob=%lu | fast(1000): [%lu..%lu] mean=%.1f oob=%lu | fMean: rnd=%.3f fast=%.3f\r\n",
                VERIFY_N,
                static_cast<unsigned long>(rMin), static_cast<unsigned long>(rMax),
                static_cast<double>(rSum) / static_cast<double>(VERIFY_N),
                static_cast<unsigned long>(rOob),
                static_cast<unsigned long>(fMin), static_cast<unsigned long>(fMax),
                static_cast<double>(fSum) / static_cast<double>(VERIFY_N),
                static_cast<unsigned long>(fOob),
                static_cast<double>(rFloatSum) / static_cast<double>(VERIFY_N),
                static_cast<double>(fFloatSum) / static_cast<double>(VERIFY_N));
}
