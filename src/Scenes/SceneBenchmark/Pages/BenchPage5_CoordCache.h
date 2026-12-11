#pragma once
#include "../BenchmarkCommon.h"

class BenchPage5_CoordCache : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "6/8: COORD & CACHE MATH"; }
    const char* getConsoleHeader() const override { return "[6/8: COORD & CACHE MATH]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static uint8_t noiseCache_SignedMod(int x, int y, const uint8_t map[32][64]);
    static uint8_t noiseCache_Lemire(int x, int y, const uint8_t map[32][64]);
    static uint8_t noiseCache_Bitmask(int x, int y, const uint8_t map[32][64]);
    static uint32_t rleWalk_DivMod(const uint8_t* runs, size_t count, int frameW);
    static uint32_t rleWalk_Incremental(const uint8_t* runs, size_t count, int frameW);
};