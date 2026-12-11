#pragma once
#include "../BenchmarkCommon.h"

class BenchPage14_PageFlipBlit : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "15/16: 3D PERSPECTIVE BLIT"; }
    const char* getConsoleHeader() const override { return "[15/16: 3D PERSPECTIVE PIXEL BLITTING]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 3> _results;

    static void blit_LambdaPixel(uint8_t* dst, const uint8_t* src, int w, int h);
    static void blit_DirectPage(uint8_t* dst, const uint8_t* src, int w, int h);
    static void blit_ColumnWord32(uint8_t* dst, const uint8_t* src, int w, int h);
};