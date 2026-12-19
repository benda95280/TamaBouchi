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
    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    constexpr float dt = 0.033f;

    int32_t px_fp = 10 << 16, py_fp = 20 << 16;
    int32_t dt_fp = 0x00000800; // 0.033 in Q16
    _results[0] = runBenchmark<int32_t>("Q16.16 FP_MUL", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        int sIdx = i & 255;
        int32_t vx_fp = static_cast<int32_t>(data.testVecX[sIdx] * 65536.0f);
        int32_t vy_fp = static_cast<int32_t>(data.testVecY[sIdx] * 65536.0f);
        particleStep_Q16(px_fp, py_fp, vx_fp, vy_fp, dt_fp);
        return px_fp + py_fp;
    });

    float px = 10.0f, py = 20.0f;
    _results[1] = runBenchmark<float>("Scalar Float", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        int sIdx = i & 255;
        particleStep_Float(px, py, data.testVecX[sIdx], data.testVecY[sIdx], dt);
        return px + py;
    });

    float px2[2] = {10.0f, 15.0f}, py2[2] = {20.0f, 25.0f}, vx2[2], vy2[2];
    _results[2] = runBenchmark<float>("Dual FPU (2x)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        int s1 = i & 255, s2 = (i + 1) & 255;
        vx2[0] = data.testVecX[s1]; vx2[1] = data.testVecX[s2];
        vy2[0] = data.testVecY[s1]; vy2[1] = data.testVecY[s2];
        particleStep_DualFPU(px2, py2, vx2, vy2, dt);
        return px2[0] + px2[1];
    }, 2);

    float px4[4] = {10.0f, 15.0f, 20.0f, 25.0f}, py4[4] = {20.0f, 25.0f, 30.0f, 35.0f}, vx4[4], vy4[4];
    _results[3] = runBenchmark<float>("Quad FPU (4x)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        for (int k = 0; k < 4; ++k) {
            int s = (i + k) & 255;
            vx4[k] = data.testVecX[s];
            vy4[k] = data.testVecY[s];
        }
        particleStep_QuadFPU(px4, py4, vx4, vy4, dt);
        return px4[0] + px4[3];
    }, 4);

    float px8[8] = {1,2,3,4,5,6,7,8}, py8[8] = {1,2,3,4,5,6,7,8}, vx8[8], vy8[8];
    _results[4] = runBenchmark<float>("Octa FPU (8x)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        for (int k = 0; k < 8; ++k) {
            int s = (i + k) & 255;
            vx8[k] = data.testVecX[s];
            vy8[k] = data.testVecY[s];
        }
        particleStep_OctaFPU(px8, py8, vx8, vy8, dt);
        return px8[0] + px8[7];
    }, 8);
}