#pragma once
#include "../BenchmarkCommon.h"

class BenchPage3_MathRange : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "4/8: MATH & FASTRANGE"; }
    const char* getConsoleHeader() const override { return "[4/8: MATH & FASTRANGE]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 4> _results;

    static int32_t fpMul_Q16(int32_t a, int32_t b);
    static float floatMul_Native(float a, float b);
    static float floatFMA_Hardware(float a, float b, float c);
    static uint32_t fastRange32(uint32_t x, uint32_t n);
};