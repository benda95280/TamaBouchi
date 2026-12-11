#pragma once
#include "../BenchmarkCommon.h"

class BenchPage12_CollisionAABB : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "13/16: AABB COLLISION"; }
    const char* getConsoleHeader() const override { return "[13/16: AABB COLLISION DETECTION]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static bool aabb_Branching(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh);
    static bool aabb_Branchless(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh);
    static uint32_t aabb_QuadSIMD(float px, float py, float pw, float ph,
                                 const float* ox, const float* oy, const float* ow, const float* oh);
    static bool circleBox_Hypot(float cx, float cy, float cr, float bx, float by, float bw, float bh);
    static bool circleBox_FastFPU(float cx, float cy, float cr, float bx, float by, float bw, float bh);
};