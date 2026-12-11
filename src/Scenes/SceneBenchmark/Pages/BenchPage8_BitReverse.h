#pragma once
#include "../BenchmarkCommon.h"

class BenchPage8_BitReverse : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "9/16: BIT-REVERSAL / FLIP"; }
    const char* getConsoleHeader() const override { return "[9/16: BIT-REVERSAL / FLIP]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static void flip_FlashLUT(const uint8_t* src, uint8_t* dst, size_t len);
    static void flip_RamLUT(const uint8_t* src, uint8_t* dst, size_t len, const uint8_t* ramLut);
    static void flip_Parallel32(const uint32_t* src32, uint32_t* dst32, size_t words);
    static void flip_Parallel64(const uint64_t* src64, uint64_t* dst64, size_t dwords);
    static void flip_BitShiftScalar(const uint8_t* src, uint8_t* dst, size_t len);
};