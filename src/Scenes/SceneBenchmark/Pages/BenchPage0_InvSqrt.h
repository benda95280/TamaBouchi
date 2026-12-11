#pragma once
#include "../BenchmarkCommon.h"

class BenchPage0_InvSqrt : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "1/8: INVSQRT 1/SQRT(X)"; }
    const char* getConsoleHeader() const override { return "[1/8: INVSQRT 1/SQRT(X)]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static float invSqrt_Carmack(float x);
    static float invSqrt_StdFPU(float x);
    static float invSqrt_XtensaRaw(float x);
    static float invSqrt_XtensaNativeNR(float x);
    static float invSqrt_LibgccFMA(float x);
};