#pragma once
#include "../BenchmarkCommon.h"

class BenchPage9_Unpack2Bpp : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "10/16: 2BPP PIXEL UNPACK"; }
    const char* getConsoleHeader() const override { return "[10/16: 2BPP PIXEL UNPACKING]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 4> _results;

    static uint32_t unpack_LookaheadRun(const uint8_t* src, size_t numBytes);
    static uint32_t unpack_PixelShiftMask(const uint8_t* src, size_t numBytes);
    static uint32_t unpack_NibbleTableLUT(const uint8_t* src, size_t numBytes);
    static uint32_t unpack_ByteWordLUT(const uint8_t* src, size_t numBytes);
};