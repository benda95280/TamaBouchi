#include "BenchPage16_FpuMacros.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../DebugUtils.h"
#include <Arduino.h>
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
    // Matches TrigUtils::fastSin exact 256-entry direct lookup (& 255) to isolate out-of-line call overhead
    constexpr int INLINE_SIN_LUT_SIZE = 256;
    consteval float taylorSinQ(float x) {
        float x2 = x * x;
        return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
    }
    consteval std::array<float, INLINE_SIN_LUT_SIZE> makeSinLut256() {
        std::array<float, INLINE_SIN_LUT_SIZE> lut{};
        for (int i = 0; i < 64; ++i) {
            float x = (static_cast<float>(i) / 64.0f) * (PI_F * 0.5f);
            float s = taylorSinQ(x);
            lut[i] = s;
            lut[128 - i] = s;
            lut[128 + i] = -s;
            if (i > 0) lut[256 - i] = -s;
        }
        lut[64] = 1.0f;
        lut[192] = -1.0f;
        return lut;
    }
    constexpr auto INLINE_SIN_LUT = makeSinLut256();
    constexpr float INLINE_TRIG_SCALE = static_cast<float>(INLINE_SIN_LUT_SIZE) / TWO_PI_F;

    inline float inlineFastSin(float rad) {
        int32_t index = static_cast<int32_t>(rad * INLINE_TRIG_SCALE);
        return INLINE_SIN_LUT[index & (INLINE_SIN_LUT_SIZE - 1)];
    }

    __attribute__((noinline)) int formatWeightFloat(char* buf, size_t cap, uint16_t weightGrams) {
        return snprintf(buf, cap, "%.1f kg", static_cast<double>(weightGrams / 1000.0f));
    }

    __attribute__((noinline)) int formatWeightInt(char* buf, size_t cap, uint16_t weightGrams) {
        uint16_t tenths = static_cast<uint16_t>((weightGrams + 50u) / 100u);
        return snprintf(buf, cap, "%u.%u kg", static_cast<unsigned>(tenths / 10u), static_cast<unsigned>(tenths % 10u));
    }
}

void BenchPage16_FpuMacros::run(const BenchmarkTestData& data) {
    // 1. radians() macro (double promotion) vs float multiply
    float radSumBase = 0.0f, radSumOpt = 0.0f, radMaxErr = 0.0f;
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            float deg = data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)];
            float r = static_cast<float>(radians(deg));
            sink += r;
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        radSumBase = sink;
        _results[0] = { "radians() dbl", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        constexpr float LOCAL_DEG_TO_RAD_F = PI_F / 180.0f;
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            float deg = data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)];
            float r = deg * LOCAL_DEG_TO_RAD_F;
            sink += r;
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        radSumOpt = sink;
        float optCyc = static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS;
        _results[1] = { "deg*RAD_F flt", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }
    for (int i = 0; i < BenchmarkTestData::TEST_SAMPLES; ++i) {
        float d = data.testInputs[i];
        float err = fabsf(static_cast<float>(radians(d)) - d * (PI_F / 180.0f));
        if (err > radMaxErr) radMaxErr = err;
    }

    // 2. Out-of-line TrigUtils::fastSin vs inline LUT
    float sinMaxErr = 0.0f;
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += TrigUtils::fastSin(data.testAngles[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "fastSin() OOL", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += inlineFastSin(data.testAngles[i & (BenchmarkTestData::TEST_SAMPLES - 1)]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS;
        _results[3] = { "fastSin INL", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }
    for (int i = 0; i < BenchmarkTestData::TEST_SAMPLES; ++i) {
        float err = fabsf(TrigUtils::fastSin(data.testAngles[i]) - inlineFastSin(data.testAngles[i]));
        if (err > sinMaxErr) sinMaxErr = err;
    }

    // 3. snprintf("%.1f kg") float varargs vs pure integer formatting
    constexpr int FMT_ITERS = 1000;
    char fmtBufA[24]{};
    char fmtBufB[24]{};
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FMT_ITERS; ++i) {
            uint16_t w = static_cast<uint16_t>(500 + ((i * 73) % 4500));
            sink += static_cast<uint32_t>(formatWeightFloat(fmtBufA, sizeof(fmtBufA), w));
            sink += static_cast<uint8_t>(fmtBufA[0]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "snprintf %.1f", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FMT_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FMT_ITERS; ++i) {
            uint16_t w = static_cast<uint16_t>(500 + ((i * 73) % 4500));
            sink += static_cast<uint32_t>(formatWeightInt(fmtBufB, sizeof(fmtBufB), w));
            sink += static_cast<uint8_t>(fmtBufB[0]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / FMT_ITERS;
        _results[5] = { "snprintf int", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[4].avgCycles / optCyc };
    }

    int fmtMismatch = 0;
    uint16_t sampleMismatchW = 0;
    for (int i = 0; i < 100; ++i) {
        uint16_t w = static_cast<uint16_t>(500 + ((i * 73) % 4500));
        formatWeightFloat(fmtBufA, sizeof(fmtBufA), w);
        formatWeightInt(fmtBufB, sizeof(fmtBufB), w);
        if (strcmp(fmtBufA, fmtBufB) != 0) {
            if (fmtMismatch == 0) sampleMismatchW = w;
            fmtMismatch++;
        }
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] radians maxErr=%.2e sumDiff=%.2e | inlineSin maxErr=%.4f | intFmt mismatches=%d (sampleW=%u: '%s' vs '%s')\r\n",
                static_cast<double>(radMaxErr),
                static_cast<double>(fabsf(radSumBase - radSumOpt)),
                static_cast<double>(sinMaxErr),
                fmtMismatch,
                static_cast<unsigned>(sampleMismatchW),
                fmtBufA,
                fmtBufB);
}
