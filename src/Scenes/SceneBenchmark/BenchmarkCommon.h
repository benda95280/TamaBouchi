#pragma once

#include <stdint.h>
#include <stddef.h>
#include <array>
#include <esp_timer.h>
#include <esp_cpu.h>
#include "../../GlobalMappings.h"

struct BenchResult {
    const char* name;
    uint32_t totalUs;       // Total execution time in µs
    float avgCycles;        // Average CPU clock cycles per op
    float speedupVsBase;    // Relative speedup multiplier vs baseline
};

struct BenchmarkTestData {
    static constexpr int TEST_SAMPLES = 256;
    static constexpr int BENCH_ITERATIONS = 10000;

    alignas(16) std::array<float, TEST_SAMPLES> testInputs;
    alignas(16) std::array<float, TEST_SAMPLES> testAngles;
    alignas(16) std::array<float, TEST_SAMPLES> testVecX;
    alignas(16) std::array<float, TEST_SAMPLES> testVecY;
    alignas(16) std::array<uint8_t, 1024> curBuffer;
    alignas(16) std::array<uint8_t, 1024> prevBuffer;

    void init() {
        for (int i = 0; i < TEST_SAMPLES; ++i) {
            testInputs[i] = 0.5f + static_cast<float>((i * 17) % 4000);
            testAngles[i] = static_cast<float>((i * 7) % 360) * DEG_TO_RAD_F;
            testVecX[i] = static_cast<float>((i * 13) % 128) - 64.0f;
            testVecY[i] = static_cast<float>((i * 29) % 64) - 32.0f;
            if (testVecX[i] == 0.0f && testVecY[i] == 0.0f) testVecX[i] = 1.0f;
        }
        for (size_t i = 0; i < curBuffer.size(); ++i) {
            prevBuffer[i] = ((i % 64) < 6) ? static_cast<uint8_t>(i * 3) : 0;
            curBuffer[i]  = ((i % 64) < 7) ? static_cast<uint8_t>(i * 3 + 1) : 0;
        }
    }
};

class IBenchmarkPage {
public:
    virtual ~IBenchmarkPage() = default;
    virtual const char* getTitle() const = 0;
    virtual const char* getConsoleHeader() const = 0;
    virtual void run(const BenchmarkTestData& data) = 0;
    virtual const BenchResult* getResults() const = 0;
    virtual size_t getResultCount() const = 0;
};

inline uint32_t benchHashBytes(const uint8_t* data, size_t len) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

inline size_t benchDiffBytes(const uint8_t* a, const uint8_t* b, size_t len) {
    size_t diffs = 0;
    for (size_t i = 0; i < len; ++i) {
        if (a[i] != b[i]) ++diffs;
    }
    return diffs;
}

template <typename SinkT, typename Fn>
inline BenchResult runBenchmark(const char* name, int iterations, float cycleDivisor, float baselineCycles, Fn&& fn, int step = 1) {
    volatile SinkT sink{};
    int64_t startUs = esp_timer_get_time();
    uint32_t startCycles = esp_cpu_get_cycle_count();
    for (int i = 0; i < iterations; i += step) {
        sink += fn(i);
        asm volatile("" : "+r"(sink));
    }
    uint32_t diffCycles = esp_cpu_get_cycle_count() - startCycles;
    uint32_t totalUs = static_cast<uint32_t>(esp_timer_get_time() - startUs);
    float avgCycles = static_cast<float>(diffCycles) / cycleDivisor;
    float speedup = (baselineCycles > 0.0f && avgCycles > 0.0f) ? (baselineCycles / avgCycles) : 1.0f;
    return { name, totalUs, avgCycles, speedup };
}

template <typename Fn>
inline BenchResult runBenchmarkVoid(const char* name, int iterations, float cycleDivisor, float baselineCycles, Fn&& fn, int step = 1) {
    int64_t startUs = esp_timer_get_time();
    uint32_t startCycles = esp_cpu_get_cycle_count();
    for (int i = 0; i < iterations; i += step) {
        fn(i);
    }
    uint32_t diffCycles = esp_cpu_get_cycle_count() - startCycles;
    uint32_t totalUs = static_cast<uint32_t>(esp_timer_get_time() - startUs);
    float avgCycles = static_cast<float>(diffCycles) / cycleDivisor;
    float speedup = (baselineCycles > 0.0f && avgCycles > 0.0f) ? (baselineCycles / avgCycles) : 1.0f;
    return { name, totalUs, avgCycles, speedup };
}

template <size_t N>
inline void benchComputeSpeedups(std::array<BenchResult, N>& results, size_t baseIdx) {
    float baseCycles = (baseIdx < N) ? results[baseIdx].avgCycles : 0.0f;
    for (auto& r : results) {
        r.speedupVsBase = (baseCycles > 0.0f && r.avgCycles > 0.0f) ? (baseCycles / r.avgCycles) : 1.0f;
    }
}