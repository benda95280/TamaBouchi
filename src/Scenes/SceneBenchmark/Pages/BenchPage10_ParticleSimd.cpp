#include "BenchPage10_ParticleSimd.h"
#include <esp_timer.h>
#include <esp_cpu.h>

void BenchPage10_ParticleSimd::particleStep_Q16(int32_t& x, int32_t& y, int32_t vx, int32_t vy, int32_t dt_fp) {
    x += static_cast<int32_t>((static_cast<int64_t>(vx) * dt_fp) >> 16);
    y += static_cast<int32_t>((static_cast<int64_t>(vy) * dt_fp) >> 16);
}

void BenchPage10_ParticleSimd::particleStep_Float(float& x, float& y, float vx, float vy, float dt) {
    x += vx * dt;
    y += vy * dt;
}

void BenchPage10_ParticleSimd::particleStep_DualFPU(float* x, float* y, const float* vx, const float* vy, float dt) {
#if defined(__XTENSA__)
    // 4 in/out + 5 in = 9 FPU registers (<= 16)
    asm volatile (
        "madd.s %0, %4, %8\n"
        "madd.s %1, %5, %8\n"
        "madd.s %2, %6, %8\n"
        "madd.s %3, %7, %8\n"
        : "+f"(x[0]), "+f"(x[1]), "+f"(y[0]), "+f"(y[1])
        : "f"(vx[0]), "f"(vx[1]), "f"(vy[0]), "f"(vy[1]), "f"(dt)
    );
#else
    for (int i = 0; i < 2; ++i) {
        x[i] += vx[i] * dt;
        y[i] += vy[i] * dt;
    }
#endif
}

void BenchPage10_ParticleSimd::particleStep_QuadFPU(float* x, float* y, const float* vx, const float* vy, float dt) {
#if defined(__XTENSA__)
    // Block 1: 4 X-coordinates in parallel (4 in/out + 5 in = 9 FPU registers)
    asm volatile (
        "madd.s %0, %4, %8\n"
        "madd.s %1, %5, %8\n"
        "madd.s %2, %6, %8\n"
        "madd.s %3, %7, %8\n"
        : "+f"(x[0]), "+f"(x[1]), "+f"(x[2]), "+f"(x[3])
        : "f"(vx[0]), "f"(vx[1]), "f"(vx[2]), "f"(vx[3]), "f"(dt)
    );
    // Block 2: 4 Y-coordinates in parallel (4 in/out + 5 in = 9 FPU registers)
    asm volatile (
        "madd.s %0, %4, %8\n"
        "madd.s %1, %5, %8\n"
        "madd.s %2, %6, %8\n"
        "madd.s %3, %7, %8\n"
        : "+f"(y[0]), "+f"(y[1]), "+f"(y[2]), "+f"(y[3])
        : "f"(vy[0]), "f"(vy[1]), "f"(vy[2]), "f"(vy[3]), "f"(dt)
    );
#else
    for (int i = 0; i < 4; ++i) {
        x[i] += vx[i] * dt;
        y[i] += vy[i] * dt;
    }
#endif
}

void BenchPage10_ParticleSimd::particleStep_OctaFPU(float* x, float* y, const float* vx, const float* vy, float dt) {
    particleStep_QuadFPU(x, y, vx, vy, dt);
    particleStep_QuadFPU(x + 4, y + 4, vx + 4, vy + 4, dt);
}

void BenchPage10_ParticleSimd::run(const BenchmarkTestData& data) {
    // 1. Q16.16 Fixed Point (BASELINE)
    {
        volatile int32_t sink = 0;
        int32_t px = 10 << 16, py = 20 << 16;
        int32_t dt_fp = 0x00000800; // 0.033 in Q16
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int sIdx = i & 255;
            int32_t vx_fp = static_cast<int32_t>(data.testVecX[sIdx] * 65536.0f);
            int32_t vy_fp = static_cast<int32_t>(data.testVecY[sIdx] * 65536.0f);
            particleStep_Q16(px, py, vx_fp, vy_fp, dt_fp);
            sink += px + py;
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Q16.16 FP_MUL", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Scalar Float Hardware
    {
        volatile float sink = 0.0f;
        float px = 10.0f, py = 20.0f;
        float dt = 0.033f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int sIdx = i & 255;
            particleStep_Float(px, py, data.testVecX[sIdx], data.testVecY[sIdx], dt);
            sink += px + py;
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "Scalar Float", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. Dual FPU (2x)
    {
        volatile float sink = 0.0f;
        float px[2] = {10.0f, 15.0f}, py[2] = {20.0f, 25.0f};
        float vx[2], vy[2];
        float dt = 0.033f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; i += 2) {
            int s1 = i & 255, s2 = (i + 1) & 255;
            vx[0] = data.testVecX[s1]; vx[1] = data.testVecX[s2];
            vy[0] = data.testVecY[s1]; vy[1] = data.testVecY[s2];
            particleStep_DualFPU(px, py, vx, vy, dt);
            sink += px[0] + px[1];
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Dual FPU (2x)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. Quad FPU (4x)
    {
        volatile float sink = 0.0f;
        float px[4] = {10.0f, 15.0f, 20.0f, 25.0f}, py[4] = {20.0f, 25.0f, 30.0f, 35.0f};
        float vx[4], vy[4];
        float dt = 0.033f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; i += 4) {
            for (int k = 0; k < 4; ++k) {
                int s = (i + k) & 255;
                vx[k] = data.testVecX[s];
                vy[k] = data.testVecY[s];
            }
            particleStep_QuadFPU(px, py, vx, vy, dt);
            sink += px[0] + px[3];
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "Quad FPU (4x)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 5. Octa FPU (8x)
    {
        volatile float sink = 0.0f;
        float px[8] = {1,2,3,4,5,6,7,8}, py[8] = {1,2,3,4,5,6,7,8};
        float vx[8], vy[8];
        float dt = 0.033f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; i += 8) {
            for (int k = 0; k < 8; ++k) {
                int s = (i + k) & 255;
                vx[k] = data.testVecX[s];
                vy[k] = data.testVecY[s];
            }
            particleStep_OctaFPU(px, py, vx, vy, dt);
            sink += px[0] + px[7];
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Octa FPU (8x)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}