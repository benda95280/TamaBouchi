#include "BenchPage5_CoordCache.h"
#include <esp_timer.h>
#include <esp_cpu.h>

uint8_t BenchPage5_CoordCache::noiseCache_SignedMod(int x, int y, const uint8_t map[32][64]) {
    int mx = x % 64;
    if (mx < 0) mx += 64;
    int my = y % 32;
    if (my < 0) my += 32;
    return map[my][mx];
}

uint8_t BenchPage5_CoordCache::noiseCache_Lemire(int x, int y, const uint8_t map[32][64]) {
    uint32_t ux = static_cast<uint32_t>(x);
    uint32_t uy = static_cast<uint32_t>(y);
    uint32_t mx = static_cast<uint32_t>((static_cast<uint64_t>(ux) * 64) >> 32);
    uint32_t my = static_cast<uint32_t>((static_cast<uint64_t>(uy) * 32) >> 32);
    return map[my][mx];
}

uint8_t BenchPage5_CoordCache::noiseCache_Bitmask(int x, int y, const uint8_t map[32][64]) {
    return map[y & 31][x & 63];
}

uint32_t BenchPage5_CoordCache::rleWalk_DivMod(const uint8_t* runs, size_t count, int frameW) {
    uint32_t checksum = 0;
    int drawnPixels = 0;
    for (size_t i = 0; i < count; ++i) {
        int len = runs[i];
        int x = drawnPixels % frameW;
        int y = drawnPixels / frameW;
        checksum += x + y;
        drawnPixels += len;
    }
    return checksum;
}

uint32_t BenchPage5_CoordCache::rleWalk_Incremental(const uint8_t* runs, size_t count, int frameW) {
    uint32_t checksum = 0;
    int curX = 0;
    int curY = 0;
    for (size_t i = 0; i < count; ++i) {
        int len = runs[i];
        checksum += curX + curY;
        curX += len;
        while (curX >= frameW) {
            curX -= frameW;
            curY++;
        }
    }
    return checksum;
}

void BenchPage5_CoordCache::run(const BenchmarkTestData& data) {
    uint8_t dummyMap[32][64];
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 64; ++x) dummyMap[y][x] = static_cast<uint8_t>(x ^ y);
    }

    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    _results[0] = runBenchmark<uint8_t>("Cache (Mod %)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        return noiseCache_SignedMod(i - 500, (i >> 1) - 250, dummyMap);
    });
    _results[1] = runBenchmark<uint8_t>("Cache (Lemire)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return noiseCache_Lemire(i - 500, (i >> 1) - 250, dummyMap);
    });
    _results[2] = runBenchmark<uint8_t>("Cache (Bit &)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return noiseCache_Bitmask(i - 500, (i >> 1) - 250, dummyMap);
    });

    uint8_t testRuns[32];
    for (int i = 0; i < 32; ++i) testRuns[i] = (i % 5) + 1;
    constexpr int kRleIters = BenchmarkTestData::BENCH_ITERATIONS / 10;
    _results[3] = runBenchmark<uint32_t>("RLE Walk (/% )", kRleIters, static_cast<float>(kRleIters), 0.0f, [&](int) {
        return rleWalk_DivMod(testRuns, 32, 32);
    });
    _results[4] = runBenchmark<uint32_t>("RLE Walk (+-=)", kRleIters, static_cast<float>(kRleIters), _results[3].avgCycles, [&](int) {
        return rleWalk_Incremental(testRuns, 32, 32);
    });
}