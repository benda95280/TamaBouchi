#pragma once

#include <stdint.h>
#include <stddef.h>
#include <array>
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
            testAngles[i] = static_cast<float>((i * 7) % 360) * (PI_F / 180.0f);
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