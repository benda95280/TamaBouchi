#pragma once
#include "../BenchmarkCommon.h"

class BenchPage1_VecNorm : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "2/8: 2D VECTOR NORM"; }
    const char* getConsoleHeader() const override { return "[2/8: 2D VECTOR NORMALIZATION]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 7> _results;

    static float invSqrt_Carmack(float x);
    static void vecNorm_Carmack(float& dx, float& dy);
    static void vecNorm_StdFPU(float& dx, float& dy);
    static void vecNorm_RatioLUT(float& dx, float& dy);
    static void vecNorm_DualILP_1NR(float& dx1, float& dy1, float& dx2, float& dy2);
    static void vecNorm_QuadILP_Raw(float& x1, float& y1, float& x2, float& y2,
                                    float& x3, float& y3, float& x4, float& y4);
    static void vecNorm_QuadILP_1NR(float& x1, float& y1, float& x2, float& y2,
                                    float& x3, float& y3, float& x4, float& y4);
    static void vecNorm_OctaILP_Raw(float* x, float* y);
};