#pragma once
#include "../BenchmarkCommon.h"

class BenchPage4_SinPrng : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "5/8: SINE & PRNG ENGINES"; }
    const char* getConsoleHeader() const override { return "[5/8: SINE & PRNG ENGINES]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 8> _results;

    static float sin_FlashLUT(float rad);
    static float sin_PureFPU(float rad);
    static float rng_StdDiv(uint32_t r);
    static float rng_BitCast(uint32_t r);
    static float rng_MulShift(uint32_t r);
    static uint32_t prng_Xorshift32(uint32_t& state);
    static uint32_t prng_SplitMix32(uint32_t& state);
    static uint32_t prng_LCG(uint32_t& state);
};