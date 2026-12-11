#pragma once
#include "../BenchmarkCommon.h"

class BenchPage10_ParticleSimd : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "11/16: PARTICLE SIMD STEP"; }
    const char* getConsoleHeader() const override { return "[11/16: PARTICLE SIMD MOTION STEP]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static void particleStep_Q16(int32_t& x, int32_t& y, int32_t vx, int32_t vy, int32_t dt_fp);
    static void particleStep_Float(float& x, float& y, float vx, float vy, float dt);
    static void particleStep_DualFPU(float* x, float* y, const float* vx, const float* vy, float dt);
    static void particleStep_QuadFPU(float* x, float* y, const float* vx, const float* vy, float dt);
    static void particleStep_OctaFPU(float* x, float* y, const float* vx, const float* vy, float dt);
};