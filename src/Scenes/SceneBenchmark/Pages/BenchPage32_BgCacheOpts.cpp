#include "BenchPage32_BgCacheOpts.h"
#include "../../../GlobalMappings.h"
#include "../../../DebugUtils.h"
#include "../../../Helper/Geometry.h"
#include "../../../Helper/FastDraw.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace {
    struct RaySeg {
        int16_t x1, y1, x2, y2;
        bool active;
    };

    struct ConstelPt {
        int8_t x, y;
    };

    constexpr float kRayCos[8] = {1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f, 0.0f, 0.7071f};
    constexpr float kRaySin[8] = {0.0f, 0.7071f, 1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f};
    constexpr int kGroundY = SCREEN_HEIGHT / 3;
    constexpr ConstelPt kConstelPts[5] = {{0, 0}, {2, 5}, {7, 7}, {5, 2}, {10, 3}};
}

void BenchPage32_BgCacheOpts::run(const BenchmarkTestData& /*data*/) {
    // --- 1. Non-SUNNY Sun Rays: clipLine every frame vs cached endpoints ---
    constexpr int kRayIters = 2000;
    const int sunX = 48;
    const int sunY = 18;
    volatile int raySink = 0;

    std::array<RaySeg, 8> cachedRays{};
    for (int i = 0; i < 8; ++i) {
        int x1 = sunX + static_cast<int>(kRayCos[i] * 7.0f);
        int y1 = sunY + static_cast<int>(kRaySin[i] * 7.0f);
        int x2 = sunX + static_cast<int>(kRayCos[i] * 10.0f);
        int y2 = sunY + static_cast<int>(kRaySin[i] * 10.0f);
        bool ok = Geometry::clipLine(x1, y1, x2, y2, 0, 0, SCREEN_WIDTH - 1, kGroundY - 1);
        cachedRays[i] = {static_cast<int16_t>(x1), static_cast<int16_t>(y1),
                         static_cast<int16_t>(x2), static_cast<int16_t>(y2), ok};
    }

    int sumCur = 0;
    _results[0] = runBenchmarkVoid("SunRay Cur", kRayIters, static_cast<float>(kRayIters), 0.0f, [&](int) {
        int acc = 0;
        for (int i = 0; i < 8; ++i) {
            int x1 = sunX + static_cast<int>(kRayCos[i] * 7.0f);
            int y1 = sunY + static_cast<int>(kRaySin[i] * 7.0f);
            int x2 = sunX + static_cast<int>(kRayCos[i] * 10.0f);
            int y2 = sunY + static_cast<int>(kRaySin[i] * 10.0f);
            if (Geometry::clipLine(x1, y1, x2, y2, 0, 0, SCREEN_WIDTH - 1, kGroundY - 1)) {
                acc += x1 + y1 + x2 + y2;
            }
        }
        sumCur = acc;
        raySink = acc;
    });

    int sumOpt = 0;
    _results[1] = runBenchmarkVoid("SunRay Cach", kRayIters, static_cast<float>(kRayIters), _results[0].avgCycles, [&](int) {
        int acc = 0;
        for (int i = 0; i < 8; ++i) {
            if (cachedRays[i].active) {
                acc += cachedRays[i].x1 + cachedRays[i].y1 + cachedRays[i].x2 + cachedRays[i].y2;
            }
        }
        sumOpt = acc;
        raySink = acc;
    });
    (void)raySink;
    debugPrintf(DebugFeature::SYSTEM, "  [Verify] SunRay cur=%d opt=%d\r\n", sumCur, sumOpt);

    // --- 2. Constellation node persistence: recompute vs precomputed ---
    constexpr int kConstelIters = 2000;
    const int baseX = 24;
    const int baseY = 4;
    const float starVis = 0.65f;
    float cachedPersist[2][5]{};
    for (int c = 0; c < 2; ++c) {
        for (int j = 0; j < 5; ++j) {
            int px = baseX + c * 40 + kConstelPts[j].x;
            int py = baseY + kConstelPts[j].y;
            cachedPersist[c][j] = static_cast<float>((px * 37 + py * 17) % 100) / 100.0f;
        }
    }

    int visCur = 0;
    _results[2] = runBenchmarkVoid("Constel Cur", kConstelIters, static_cast<float>(kConstelIters), 0.0f, [&](int) {
        int vis = 0;
        for (int c = 0; c < 2; ++c) {
            for (int j = 0; j < 5; ++j) {
                int px = baseX + c * 40 + kConstelPts[j].x;
                int py = baseY + kConstelPts[j].y;
                float p = static_cast<float>((px * 37 + py * 17) % 100) / 100.0f;
                if (starVis > p) ++vis;
            }
        }
        visCur = vis;
        asm volatile("" : "+r"(vis));
    });

    int visOpt = 0;
    _results[3] = runBenchmarkVoid("Constel Cch", kConstelIters, static_cast<float>(kConstelIters), _results[2].avgCycles, [&](int) {
        int vis = 0;
        for (int c = 0; c < 2; ++c) {
            for (int j = 0; j < 5; ++j) {
                if (starVis > cachedPersist[c][j]) ++vis;
            }
        }
        visOpt = vis;
        asm volatile("" : "+r"(vis));
    });
    debugPrintf(DebugFeature::SYSTEM, "  [Verify] Constel visCur=%d visOpt=%d\r\n", visCur, visOpt);

    // --- 3. Ground line loop: per-column size check vs hoisted limit ---
    constexpr int kGroundIters = 2000;
    std::array<int8_t, SCREEN_WIDTH> groundOffsets{};
    for (int x = 0; x < SCREEN_WIDTH; ++x) {
        groundOffsets[x] = static_cast<int8_t>((x % 7) - 3);
    }

    uint8_t fbCur[SCREEN_BUFFER_SIZE]{};
    uint8_t fbOpt[SCREEN_BUFFER_SIZE]{};
    const int width = SCREEN_WIDTH;

    _results[4] = runBenchmarkVoid("Ground Cur", kGroundIters, static_cast<float>(kGroundIters), 0.0f, [&](int) {
        for (int x = 0; x < width; ++x) {
            int8_t off = 0;
            if (x < static_cast<int>(groundOffsets.size())) {
                off = groundOffsets[x];
            }
            const int y = kGroundY + off;
            const int idx = ((y >> 3) * SCREEN_WIDTH) + (SCREEN_WIDTH - 1 - x);
            fbCur[idx] |= static_cast<uint8_t>(1u << (7 - (y & 7)));
        }
    });

    _results[5] = runBenchmarkVoid("Ground Hst", kGroundIters, static_cast<float>(kGroundIters), _results[4].avgCycles, [&](int) {
        const int limit = std::min(width, static_cast<int>(groundOffsets.size()));
        for (int x = 0; x < limit; ++x) {
            const int y = kGroundY + groundOffsets[x];
            const int idx = ((y >> 3) * SCREEN_WIDTH) + (SCREEN_WIDTH - 1 - x);
            fbOpt[idx] |= static_cast<uint8_t>(1u << (7 - (y & 7)));
        }
    });

    size_t gDiffs = benchDiffBytes(fbCur, fbOpt, sizeof(fbCur));
    debugPrintf(DebugFeature::SYSTEM, "  [Verify] Ground diffs=%u\r\n", static_cast<unsigned>(gDiffs));
}
