#pragma once
#include "../BenchmarkCommon.h"

class BenchPage6_FbLines : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "7/8: FRAMEBUFFER LINES"; }
    const char* getConsoleHeader() const override { return "[7/8: FRAMEBUFFER PRIMITIVES]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static void hline_ByteIterative(uint8_t* buf, int x, int y, int w);
    static void hline_Word32Bulk(uint8_t* buf, int x, int y, int w);
    static void hline_Word64Bulk(uint8_t* buf, int x, int y, int w);
    static void vline_PageByPage(uint8_t* buf, int x, int y, int h);
    static void vline_StrideDirect(uint8_t* buf, int x, int y, int h);
};