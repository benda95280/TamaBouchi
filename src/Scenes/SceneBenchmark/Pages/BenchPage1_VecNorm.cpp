#include "BenchPage1_VecNorm.h"
#include "../../../Helper/TrigUtils.h"
#include <cmath>
#include <bit>

static const float RATIO_INVSQRT_LUT[64] = {
    1.000000f, 0.999874f, 0.999496f, 0.998867f, 0.997989f, 0.996863f, 0.995491f, 0.993876f,
    0.992020f, 0.989927f, 0.987600f, 0.985043f, 0.982260f, 0.979254f, 0.976031f, 0.972594f,
    0.968949f, 0.965099f, 0.961051f, 0.956810f, 0.952381f, 0.947770f, 0.942982f, 0.938023f,
    0.932899f, 0.927616f, 0.922179f, 0.916595f, 0.910870f, 0.905009f, 0.899020f, 0.892908f,
    0.886679f, 0.880340f, 0.873896f, 0.867353f, 0.860718f, 0.853995f, 0.847192f, 0.840313f,
    0.833364f, 0.826351f, 0.819278f, 0.812152f, 0.804977f, 0.797760f, 0.790504f, 0.783215f,
    0.775898f, 0.768557f, 0.761198f, 0.753824f, 0.746440f, 0.739050f, 0.731659f, 0.724270f,
    0.716888f, 0.709516f, 0.702157f, 0.694817f, 0.687497f, 0.680201f, 0.672933f, 0.665695f
};

float BenchPage1_VecNorm::invSqrt_Carmack(float x) {
    float xhalf = 0.5f * x;
    uint32_t i = std::bit_cast<uint32_t>(x);
    i = 0x5f3759df - (i >> 1);
    float y = std::bit_cast<float>(i);
    return y * (1.5f - xhalf * y * y);
}

void BenchPage1_VecNorm::vecNorm_Carmack(float& dx, float& dy) {
    float inv = invSqrt_Carmack(dx * dx + dy * dy);
    dx *= inv;
    dy *= inv;
}

void BenchPage1_VecNorm::vecNorm_StdFPU(float& dx, float& dy) {
    float inv = 1.0f / sqrtf(dx * dx + dy * dy);
    dx *= inv;
    dy *= inv;
}

void BenchPage1_VecNorm::vecNorm_RatioLUT(float& dx, float& dy) {
    float ax = fabsf(dx);
    float ay = fabsf(dy);
    float maxV = fmaxf(ax, ay);
    float minV = fminf(ax, ay);
    if (maxV < 0.0001f) return;

#if defined(__XTENSA__)
    float invMax;
    asm volatile ("recip0.s %0, %1" : "=f"(invMax) : "f"(maxV));
    float ratio = minV * invMax;
    int idx = static_cast<int>(ratio * 63.0f);
    float invHypot = RATIO_INVSQRT_LUT[idx & 63] * invMax;
#else
    float ratio = minV / maxV;
    int idx = static_cast<int>(ratio * 63.0f);
    float invHypot = RATIO_INVSQRT_LUT[idx & 63] / maxV;
#endif

    dx *= invHypot;
    dy *= invHypot;
}

void BenchPage1_VecNorm::vecNorm_DualILP_1NR(float& dx1, float& dy1, float& dx2, float& dy2) {
    TrigUtils::fastNormalize2D_Dual(dx1, dy1, dx2, dy2);
}

void BenchPage1_VecNorm::vecNorm_QuadILP_Raw(float& x1, float& y1, float& x2, float& y2,
                                             float& x3, float& y3, float& x4, float& y4) {
    TrigUtils::fastNormalize2D_Quad(x1, y1, x2, y2, x3, y3, x4, y4);
}

void BenchPage1_VecNorm::vecNorm_QuadILP_1NR(float& x1, float& y1, float& x2, float& y2,
                                             float& x3, float& y3, float& x4, float& y4) {
    vecNorm_DualILP_1NR(x1, y1, x2, y2);
    vecNorm_DualILP_1NR(x3, y3, x4, y4);
}

void BenchPage1_VecNorm::vecNorm_OctaILP_Raw(float* x, float* y) {
#if defined(__XTENSA__)
    float d0 = x[0]*x[0] + y[0]*y[0], d1 = x[1]*x[1] + y[1]*y[1];
    float d2 = x[2]*x[2] + y[2]*y[2], d3 = x[3]*x[3] + y[3]*y[3];
    float d4 = x[4]*x[4] + y[4]*y[4], d5 = x[5]*x[5] + y[5]*y[5];
    float d6 = x[6]*x[6] + y[6]*y[6], d7 = x[7]*x[7] + y[7]*y[7];
    float inv0, inv1, inv2, inv3, inv4, inv5, inv6, inv7;

    asm volatile (
        "rsqrt0.s   %0, %8\n"   "rsqrt0.s   %1, %9\n"
        "rsqrt0.s   %2, %10\n"  "rsqrt0.s   %3, %11\n"
        "rsqrt0.s   %4, %12\n"  "rsqrt0.s   %5, %13\n"
        "rsqrt0.s   %6, %14\n"  "rsqrt0.s   %7, %15\n"
        : "=f"(inv0), "=f"(inv1), "=f"(inv2), "=f"(inv3),
          "=f"(inv4), "=f"(inv5), "=f"(inv6), "=f"(inv7)
        : "f"(d0), "f"(d1), "f"(d2), "f"(d3),
          "f"(d4), "f"(d5), "f"(d6), "f"(d7)
    );

    x[0] *= inv0; y[0] *= inv0;  x[1] *= inv1; y[1] *= inv1;
    x[2] *= inv2; y[2] *= inv2;  x[3] *= inv3; y[3] *= inv3;
    x[4] *= inv4; y[4] *= inv4;  x[5] *= inv5; y[5] *= inv5;
    x[6] *= inv6; y[6] *= inv6;  x[7] *= inv7; y[7] *= inv7;
#else
    for (int i = 0; i < 8; ++i) vecNorm_StdFPU(x[i], y[i]);
#endif
}

void BenchPage1_VecNorm::run(const BenchmarkTestData& data) {
    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    auto runVec = [&](int idx, const char* name, void (*func)(float&, float&)) {
        _results[idx] = runBenchmark<float>(name, BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
            int sIdx = i & (BenchmarkTestData::TEST_SAMPLES - 1);
            float x = data.testVecX[sIdx], y = data.testVecY[sIdx];
            func(x, y);
            return x + y;
        });
    };

    runVec(0, "Carmack Norm", vecNorm_Carmack);
    runVec(1, "Std FPU Norm", vecNorm_StdFPU); // BASELINE
    runVec(2, "Ratio 1D-LUT", vecNorm_RatioLUT);

    _results[3] = runBenchmark<float>("Dual(1NR FMA)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        int s1 = i & (BenchmarkTestData::TEST_SAMPLES - 1), s2 = (i + 1) & (BenchmarkTestData::TEST_SAMPLES - 1);
        float x1 = data.testVecX[s1], y1 = data.testVecY[s1], x2 = data.testVecX[s2], y2 = data.testVecY[s2];
        vecNorm_DualILP_1NR(x1, y1, x2, y2);
        return x1 + y1 + x2 + y2;
    }, 2);

    _results[4] = runBenchmark<float>("Quad ILP(Raw)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        int s1 = i & (BenchmarkTestData::TEST_SAMPLES - 1), s2 = (i + 1) & (BenchmarkTestData::TEST_SAMPLES - 1);
        int s3 = (i + 2) & (BenchmarkTestData::TEST_SAMPLES - 1), s4 = (i + 3) & (BenchmarkTestData::TEST_SAMPLES - 1);
        float x1 = data.testVecX[s1], y1 = data.testVecY[s1], x2 = data.testVecX[s2], y2 = data.testVecY[s2];
        float x3 = data.testVecX[s3], y3 = data.testVecY[s3], x4 = data.testVecX[s4], y4 = data.testVecY[s4];
        vecNorm_QuadILP_Raw(x1, y1, x2, y2, x3, y3, x4, y4);
        return x1 + y1 + x2 + y2 + x3 + y3 + x4 + y4;
    }, 4);

    _results[5] = runBenchmark<float>("Quad(1NR FMA)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        int s1 = i & (BenchmarkTestData::TEST_SAMPLES - 1), s2 = (i + 1) & (BenchmarkTestData::TEST_SAMPLES - 1);
        int s3 = (i + 2) & (BenchmarkTestData::TEST_SAMPLES - 1), s4 = (i + 3) & (BenchmarkTestData::TEST_SAMPLES - 1);
        float x1 = data.testVecX[s1], y1 = data.testVecY[s1], x2 = data.testVecX[s2], y2 = data.testVecY[s2];
        float x3 = data.testVecX[s3], y3 = data.testVecY[s3], x4 = data.testVecX[s4], y4 = data.testVecY[s4];
        vecNorm_QuadILP_1NR(x1, y1, x2, y2, x3, y3, x4, y4);
        return x1 + y1 + x2 + y2 + x3 + y3 + x4 + y4;
    }, 4);

    float xBuf[8], yBuf[8];
    _results[6] = runBenchmark<float>("Octa ILP(8x)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        for (int k = 0; k < 8; ++k) {
            xBuf[k] = data.testVecX[(i + k) & (BenchmarkTestData::TEST_SAMPLES - 1)];
            yBuf[k] = data.testVecY[(i + k) & (BenchmarkTestData::TEST_SAMPLES - 1)];
        }
        vecNorm_OctaILP_Raw(xBuf, yBuf);
        float sum = 0.0f;
        for (int k = 0; k < 8; ++k) sum += xBuf[k] + yBuf[k];
        return sum;
    }, 8);

    benchComputeSpeedups(_results, 1);
}