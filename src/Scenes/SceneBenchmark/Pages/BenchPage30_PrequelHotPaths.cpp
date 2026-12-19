#include "BenchPage30_PrequelHotPaths.h"
#include "../../../Helper/FastDraw.h"
#include "../../../Helper/FastRNG.h"
#include "../../../DebugUtils.h"
#include <cstring>

namespace {
    constexpr int kBgW = 128;
    constexpr int kBgH = 64;
    constexpr int kCellsX = kBgW / 4; // 32
    constexpr int kCellsY = kBgH / 4; // 16
    constexpr int kMaxQuanta = 15;
    constexpr int kMaxPairs = kMaxQuanta * (kMaxQuanta - 1) / 2; // 105

    struct MockQuanta {
        float x, y, radius;
        bool active;
        int clusterId;
    };

    struct MockPair {
        uint8_t q1, q2;
        unsigned long start;
    };

    inline void fbSetPx(uint8_t* fb, int x, int y) {
        if (x < 0 || x >= kBgW || y < 0 || y >= kBgH) return;
        const int idx = ((y >> 3) * kBgW) + (kBgW - 1 - x);
        fb[idx] |= static_cast<uint8_t>(1u << (7 - (y & 7)));
    }
}

void BenchPage30_PrequelHotPaths::run(const BenchmarkTestData& data) {
    // --- 1. _3JourneyWithinScene::drawBackgroundAndZones (512 cells) ---
    constexpr int kBgIters = 200;
    constexpr float kBgDiv = static_cast<float>(kBgIters);

    uint8_t fbCur[1024]{};
    uint8_t fbOpt[1024]{};

    // Synthesize deterministic pseudo-noise maps matching 32x16 cell scale
    uint8_t zoneMap[kCellsY][kCellsX]{};
    uint8_t thicketMap[kCellsY][kCellsX]{};
    uint8_t currentMap[kCellsY][kCellsX]{};
    for (int y = 0; y < kCellsY; ++y) {
        for (int x = 0; x < kCellsX; ++x) {
            uint8_t v = data.curBuffer[((y * kCellsX + x) * 13) & 1023];
            zoneMap[y][x] = static_cast<uint8_t>(v ^ (x * 7 + y * 19));
            thicketMap[y][x] = static_cast<uint8_t>((v * 3 + x * 11 + y * 29) & 0xFF);
            currentMap[y][x] = static_cast<uint8_t>((v * 5 + x * 23 + y * 17) & 0xFF);
        }
    }

    constexpr float kThicketThreshF = -0.35f;
    constexpr float kRapidThreshF = 0.45f;
    constexpr uint8_t kThicketThreshB = static_cast<uint8_t>((kThicketThreshF + 1.0f) * 127.5f); // 82
    constexpr uint8_t kRapidThreshB   = static_cast<uint8_t>((kRapidThreshF + 1.0f) * 127.5f);   // 184
    constexpr uint8_t kThicketHiB     = static_cast<uint8_t>((0.65f + 1.0f) * 127.5f);           // 210
    constexpr uint8_t kThicketLoB     = static_cast<uint8_t>((-0.65f + 1.0f) * 127.5f);          // 44
    constexpr uint8_t kCurrHiB        = static_cast<uint8_t>((0.55f + 1.0f) * 127.5f);           // 197
    constexpr uint8_t kCurrLoB        = static_cast<uint8_t>((-0.55f + 1.0f) * 127.5f);          // 57

    FastRNG rng(0x12345678u);

    _results[0] = runBenchmarkVoid("Jrn3 Cur", kBgIters, kBgDiv, 0.0f, [&](int iter) {
        if (iter == 0) memset(fbCur, 0, sizeof(fbCur));
        for (int cy = 0; cy < kCellsY; ++cy) {
            const int py = cy * 4;
            for (int cx = 0; cx < kCellsX; ++cx) {
                const int px = cx * 4;
                float zoneVal = (static_cast<float>(zoneMap[cy][cx]) / 127.5f) - 1.0f;
                if (zoneVal < kThicketThreshF) {
                    float tv = (static_cast<float>(thicketMap[cy][cx]) / 127.5f) - 1.0f;
                    if (tv > 0.65f) fbSetPx(fbCur, px, py);
                    else if (tv < -0.65f) fbSetPx(fbCur, px + 1, py + 1);
                } else if (zoneVal > kRapidThreshF) {
                    if (rng.next(100u) < 15u) fbSetPx(fbCur, px, py);
                } else {
                    float cv = (static_cast<float>(currentMap[cy][cx]) / 127.5f) - 1.0f;
                    if (cv > 0.55f) fbSetPx(fbCur, px, py);
                    else if (cv < -0.55f && rng.next(100u) < 5u) fbSetPx(fbCur, px, py);
                }
            }
        }
    });

    _results[1] = runBenchmarkVoid("Jrn3 Opt", kBgIters, kBgDiv, _results[0].avgCycles, [&](int iter) {
        if (iter == 0) memset(fbOpt, 0, sizeof(fbOpt));
        for (int cy = 0; cy < kCellsY; ++cy) {
            const int py = cy << 2;
            uint8_t* const pagePtr = fbOpt + ((py >> 3) * kBgW);
            const uint8_t bitHi = static_cast<uint8_t>(1u << (7 - (py & 7)));
            const uint8_t bitLo = static_cast<uint8_t>(1u << (7 - ((py + 1) & 7)));
            const uint8_t* zRow = zoneMap[cy];
            const uint8_t* tRow = thicketMap[cy];
            const uint8_t* cRow = currentMap[cy];
            for (int cx = 0; cx < kCellsX; ++cx) {
                const int px = cx << 2;
                const uint8_t zv = zRow[cx];
                if (zv < kThicketThreshB) {
                    const uint8_t tv = tRow[cx];
                    if (tv > kThicketHiB) pagePtr[kBgW - 1 - px] |= bitHi;
                    else if (tv < kThicketLoB) pagePtr[kBgW - 1 - (px + 1)] |= bitLo;
                } else if (zv > kRapidThreshB) {
                    if (FastDraw::spatialDither1024(px, py, 153u)) pagePtr[kBgW - 1 - px] |= bitHi;
                } else {
                    const uint8_t cv = cRow[cx];
                    if (cv > kCurrHiB) pagePtr[kBgW - 1 - px] |= bitHi;
                    else if (cv < kCurrLoB && FastDraw::spatialDither1024(px, py, 51u)) pagePtr[kBgW - 1 - px] |= bitHi;
                }
            }
        }
    });

    // --- 2. _1AwakeningSparkScene::updateClustering (15 dense quanta) ---
    constexpr int kClustIters = 1000;
    constexpr float kClustDiv = static_cast<float>(kClustIters);

    MockQuanta q[kMaxQuanta];
    for (int i = 0; i < kMaxQuanta; ++i) {
        q[i] = { static_cast<float>((i % 5) * 2), static_cast<float>((i / 5) * 2), 1.5f, true, -1 };
    }

    MockPair pairs[kMaxPairs];
    uint8_t pairCount = 0;
    // Pre-populate dense overlap list (worst case ~105 entries)
    for (int i = 0; i < kMaxQuanta; ++i) {
        for (int j = i + 1; j < kMaxQuanta; ++j) {
            if (pairCount < kMaxPairs) pairs[pairCount++] = { static_cast<uint8_t>(i), static_cast<uint8_t>(j), 100u };
        }
    }

    _results[2] = runBenchmark<uint32_t>("Clust Cur", kClustIters, kClustDiv, 0.0f, [&](int) -> uint32_t {
        uint32_t hits = 0;
        for (int i = 0; i < kMaxQuanta; ++i) {
            if (!q[i].active || q[i].clusterId != -1) continue;
            for (int j = i + 1; j < kMaxQuanta; ++j) {
                if (!q[j].active || q[j].clusterId != -1) continue;
                float dx = q[i].x - q[j].x;
                float dy = q[i].y - q[j].y;
                float distSq = dx * dx + dy * dy;
                float tr = q[i].radius + q[j].radius + 1.0f;
                bool alreadyTracking = false;
                for (uint8_t p = 0; p < pairCount; ++p) {
                    if ((pairs[p].q1 == i && pairs[p].q2 == j) || (pairs[p].q1 == j && pairs[p].q2 == i)) {
                        alreadyTracking = true;
                        break;
                    }
                }
                if (distSq < tr * tr && !alreadyTracking) ++hits;
                else if (alreadyTracking) ++hits;
            }
        }
        return hits;
    });

    uint16_t overlapMask[kMaxQuanta]{};
    for (uint8_t p = 0; p < pairCount; ++p) {
        overlapMask[pairs[p].q1] |= static_cast<uint16_t>(1u << pairs[p].q2);
        overlapMask[pairs[p].q2] |= static_cast<uint16_t>(1u << pairs[p].q1);
    }

    _results[3] = runBenchmark<uint32_t>("Clust Mask", kClustIters, kClustDiv, _results[2].avgCycles, [&](int) -> uint32_t {
        uint32_t hits = 0;
        for (int i = 0; i < kMaxQuanta; ++i) {
            if (!q[i].active || q[i].clusterId != -1) continue;
            const uint16_t rowMask = overlapMask[i];
            for (int j = i + 1; j < kMaxQuanta; ++j) {
                if (!q[j].active || q[j].clusterId != -1) continue;
                float dx = q[i].x - q[j].x;
                float dy = q[i].y - q[j].y;
                float distSq = dx * dx + dy * dy;
                float tr = q[i].radius + q[j].radius + 1.0f;
                const bool alreadyTracking = (rowMask & static_cast<uint16_t>(1u << j)) != 0;
                if (distSq < tr * tr && !alreadyTracking) ++hits;
                else if (alreadyTracking) ++hits;
            }
        }
        return hits;
    });

    const size_t bgDiffs = benchDiffBytes(fbCur, fbOpt, sizeof(fbCur));
    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Jrn3 byteDiffs=%u (incl. dither vs rng) | pairs=%u | mask[0]=0x%04X\r\n",
                static_cast<unsigned int>(bgDiffs),
                static_cast<unsigned int>(pairCount),
                static_cast<unsigned int>(overlapMask[0]));
}
