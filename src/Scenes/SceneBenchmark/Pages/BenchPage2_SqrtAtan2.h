#pragma once
#include "../BenchmarkCommon.h"

class BenchPage2_SqrtAtan2 : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "3/8: DIRECT SQRT & ATAN2"; }
    const char* getConsoleHeader() const override { return "[3/8: DIRECT SQRT & ATAN2]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static float sqrt_Std(float x);
    static float sqrt_FastFPU(float x);
    static uint32_t isqrt_Integer(uint32_t val);
    static float atan2_Std(float y, float x);
    static float atan2_FastApproximation(float y, float x);
};