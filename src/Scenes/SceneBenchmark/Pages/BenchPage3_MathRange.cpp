#include "BenchPage3_MathRange.h"
#include <esp_timer.h>
#include <esp_cpu.h>

int32_t BenchPage3_MathRange::fpMul_Q16(int32_t a, int32_t b) {
    return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 16);
}

float BenchPage3_MathRange::floatMul_Native(float a, float b) {
    return a * b;
}

float BenchPage3_MathRange::floatFMA_Hardware(float a, float b, float c) {
#if defined(__XTENSA__)
    float res = c;
    asm volatile ("madd.s %0, %1, %2" : "+f"(res) : "f"(a), "f"(b));
    return res;
#else
    return a * b + c;
#endif
}

uint32_t BenchPage3_MathRange::fastRange32(uint32_t x, uint32_t n) {
    return static_cast<uint32_t>((static_cast<uint64_t>(x) * n) >> 32);
}

void BenchPage3_MathRange::run(const BenchmarkTestData& data) {
    // 1. FP_MUL Q16.16 (BASELINE)
    {
        volatile int32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += fpMul_Q16(static_cast<int32_t>(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]), 0x00018000);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Q16 FP_MUL", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Hardware Float Mul
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += floatMul_Native(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)], 1.5f);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "Hardware Mul", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. Hardware FMA
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink = floatFMA_Hardware(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)], 1.5f, sink);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Hardware FMA", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. Lemire FastRange 32-bit
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += fastRange32(static_cast<uint32_t>(data.testInputs[i & (BenchmarkTestData::TEST_SAMPLES - 1)]), 100);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "FastRange32", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}