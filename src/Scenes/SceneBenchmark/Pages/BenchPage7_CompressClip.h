#pragma once
#include "../BenchmarkCommon.h"

class BenchPage7_CompressClip : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "8/8: COMPRESS & CLIPPING"; }
    const char* getConsoleHeader() const override { return "[8/8: COMPRESS & CLIPPING]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results;

    static size_t rleCompress_ByteScan(const uint8_t* src, size_t len, uint8_t* dst);
    static size_t rleCompress_Word32Skip(const uint8_t* src, size_t len, uint8_t* dst);
    static size_t rleCompress_Word64Skip(const uint8_t* src, size_t len, uint8_t* dst);
    static size_t rle_FusedOnePass(const uint8_t* cur, const uint8_t* prev, size_t len, uint8_t* dst);
    static bool clip_CohenSutherland(int& x1, int& y1, int& x2, int& y2);
    static bool clip_LiangBarsky(int& x1, int& y1, int& x2, int& y2);
};