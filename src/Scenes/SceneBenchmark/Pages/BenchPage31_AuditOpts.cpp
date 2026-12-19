#include "BenchPage31_AuditOpts.h"
#include "../../../GlobalMappings.h"
#include "../../../DebugUtils.h"
#include "../../../Helper/FastRNG.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/GeneratedAssets.h"
#include "../../../Helper/AssetDrawer.h"
#include "FastNoiseLite.h"
#include <algorithm>
#include <cstring>

namespace {
    constexpr uint16_t kEdgeW = SCREEN_WIDTH / 2;

    void precomputeNoise1D_Cur(uint8_t (&out)[kEdgeW], FastNoiseLite& noise, float scale, float offsetX, float offsetY) {
        const float invW = 1.0f / static_cast<float>(kEdgeW);
        const float wrapOffsetX = -static_cast<float>(kEdgeW) * scale + offsetX;
        const float wrapOffsetY = -scale + offsetY;
        const float ny = offsetY;
        const float nyWrap = wrapOffsetY;

        for (uint16_t x = 0; x < kEdgeW; ++x) {
            const float fx = static_cast<float>(x);
            const float nx = fx * scale + offsetX;
            const float nxWrap = fx * scale + wrapOffsetX;

            float v1 = noise.GetNoise(nx, ny);
            float v2 = noise.GetNoise(nxWrap, ny);
            float v3 = noise.GetNoise(nx, nyWrap);
            float v4 = noise.GetNoise(nxWrap, nyWrap);

            const float blendX = fx * invW;
            const float invBlendX = 1.0f - blendX;

            float valTop = v1 * invBlendX + v2 * blendX;
            float valBot = v3 * invBlendX + v4 * blendX;
            float val = valTop * 1.0f + valBot * 0.0f;

            out[x] = static_cast<uint8_t>(std::clamp(static_cast<int>((val + 1.0f) * 127.5f), 0, 255));
        }
    }

    void precomputeNoise1D_Opt(uint8_t (&out)[kEdgeW], FastNoiseLite& noise, float scale, float offsetX, float offsetY) {
        const float invW = 1.0f / static_cast<float>(kEdgeW);
        const float wrapOffsetX = -static_cast<float>(kEdgeW) * scale + offsetX;
        const float ny = offsetY;

        for (uint16_t x = 0; x < kEdgeW; ++x) {
            const float fx = static_cast<float>(x);
            const float nx = fx * scale + offsetX;
            const float nxWrap = fx * scale + wrapOffsetX;

            float v1 = noise.GetNoise(nx, ny);
            float v2 = noise.GetNoise(nxWrap, ny);

            const float blendX = fx * invW;
            const float invBlendX = 1.0f - blendX;
            float val = v1 * invBlendX + v2 * blendX;

            out[x] = static_cast<uint8_t>(std::clamp(static_cast<int>((val + 1.0f) * 127.5f), 0, 255));
        }
    }

    struct MockTreeInit {
        float branchAngleVar;
        float branchLenVar;
        float swayOffset;
        float cos1, sin1, cos2, sin2;
    };

    __attribute__((noinline)) void initTree_FNL(MockTreeInit& t, float x, float y) {
        FastNoiseLite noise;
        noise.SetNoiseType(FastNoiseLite::NoiseType_Value);
        noise.SetSeed(static_cast<int>(x * 100.0f));
        t.branchAngleVar = (noise.GetNoise(x, y) * 15.0f) * DEG_TO_RAD_F;
        t.branchLenVar = 1.0f + noise.GetNoise(x + 100.0f, y) * 0.2f;
        t.swayOffset = static_cast<float>(static_cast<int>(noise.GetNoise(x, 200.0f) * 500.0f) + 500) / 100.0f;

        float angle1 = -(30.0f * DEG_TO_RAD_F) + t.branchAngleVar;
        float angle2 = (30.0f * DEG_TO_RAD_F) - t.branchAngleVar;
        t.cos1 = TrigUtils::fastCos(angle1);
        t.sin1 = TrigUtils::fastSin(angle1);
        t.cos2 = TrigUtils::fastCos(angle2);
        t.sin2 = TrigUtils::fastSin(angle2);
    }

    __attribute__((noinline)) void initTree_RNG(MockTreeInit& t, float x, float y) {
        FastRNG rng(static_cast<uint32_t>(x * 100.0f) ^ (static_cast<uint32_t>(y * 37.0f) + 0x9E3779B9u));
        t.branchAngleVar = rng.nextFloat(-15.0f, 15.0f) * DEG_TO_RAD_F;
        t.branchLenVar = rng.nextFloat(0.8f, 1.2f);
        t.swayOffset = rng.nextFloat(0.0f, 10.0f);

        float angle1 = -(30.0f * DEG_TO_RAD_F) + t.branchAngleVar;
        float angle2 = (30.0f * DEG_TO_RAD_F) - t.branchAngleVar;
        t.cos1 = TrigUtils::fastCos(angle1);
        t.sin1 = TrigUtils::fastSin(angle1);
        t.cos2 = TrigUtils::fastCos(angle2);
        t.sin2 = TrigUtils::fastSin(angle2);
    }

    void decodeVCol8_Cur(const GraphicAssetData& asset, uint8_t* outBuf, size_t outSize) {
        const int w = asset.width;
        const int h = asset.height;
        const int numPages = (h + 7) >> 3;
        const size_t maxSafeBytes = static_cast<size_t>(w) * static_cast<size_t>(numPages) * 3u;
        size_t i = 0;
        memset(outBuf, 0xFF, std::min(static_cast<size_t>(w) * static_cast<size_t>(h), outSize));

        for (int pg = 0; pg < numPages; ++pg) {
            int col = 0;
            while (col < w && i + 2 < maxSafeBytes) {
                uint8_t count = pgm_read_byte(&asset.bitmap[i]);
                uint8_t mask  = pgm_read_byte(&asset.bitmap[i + 1]);
                uint8_t px    = pgm_read_byte(&asset.bitmap[i + 2]);
                i += 3;
                if (count == 0) break;

                int endCol = std::min(w, col + static_cast<int>(count));
                if (mask != 0) {
                    const int baseY = pg << 3;
                    for (int k = 0; k < 8; ++k) {
                        int y = baseY + k;
                        if (y >= h) break;
                        const uint8_t bit = static_cast<uint8_t>(1u << (7 - k));
                        if (mask & bit) {
                            uint8_t val = (px & bit) ? 1u : 0u;
                            size_t rowOff = static_cast<size_t>(y) * static_cast<size_t>(w);
                            for (int x = col; x < endCol; ++x) {
                                size_t idx = rowOff + static_cast<size_t>(x);
                                if (idx < outSize) outBuf[idx] = val;
                            }
                        }
                    }
                }
                col = endCol;
            }
        }
    }

    void decodeVCol8_Hoist(const GraphicAssetData& asset, uint8_t* outBuf, size_t outSize) {
        const int w = asset.width;
        const int h = asset.height;
        const size_t totalPixels = static_cast<size_t>(w) * static_cast<size_t>(h);
        if (outSize < totalPixels) return;

        const int numPages = (h + 7) >> 3;
        const size_t maxSafeBytes = static_cast<size_t>(w) * static_cast<size_t>(numPages) * 3u;
        size_t i = 0;
        memset(outBuf, 0xFF, totalPixels);

        for (int pg = 0; pg < numPages; ++pg) {
            int col = 0;
            while (col < w && i + 2 < maxSafeBytes) {
                uint8_t count = pgm_read_byte(&asset.bitmap[i]);
                uint8_t mask  = pgm_read_byte(&asset.bitmap[i + 1]);
                uint8_t px    = pgm_read_byte(&asset.bitmap[i + 2]);
                i += 3;
                if (count == 0) break;

                int endCol = std::min(w, col + static_cast<int>(count));
                if (mask != 0) {
                    const int baseY = pg << 3;
                    for (int k = 0; k < 8; ++k) {
                        int y = baseY + k;
                        if (y >= h) break;
                        const uint8_t bit = static_cast<uint8_t>(1u << (7 - k));
                        if (mask & bit) {
                            uint8_t val = (px & bit) ? 1u : 0u;
                            uint8_t* rowPtr = outBuf + static_cast<size_t>(y) * static_cast<size_t>(w);
                            for (int x = col; x < endCol; ++x) {
                                rowPtr[x] = val;
                            }
                        }
                    }
                }
                col = endCol;
            }
        }
    }
}

void BenchPage31_AuditOpts::run(const BenchmarkTestData& /*data*/) {
    // --- 1. NoiseCache<64, 1>::precompute: 2D torus vs 1D ---
    constexpr int kNoiseIters = 100;
    FastNoiseLite edgeNoise;
    edgeNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    edgeNoise.SetFrequency(0.04f);
    edgeNoise.SetFractalOctaves(1);
    edgeNoise.SetSeed(12345);

    uint8_t edgeCur[kEdgeW]{};
    uint8_t edgeOpt[kEdgeW]{};

    _results[0] = runBenchmarkVoid("Noise1D Cur", kNoiseIters, static_cast<float>(kNoiseIters), 0.0f, [&](int i) {
        precomputeNoise1D_Cur(edgeCur, edgeNoise, 1.0f, static_cast<float>(i & 7), 0.0f);
    });
    _results[1] = runBenchmarkVoid("Noise1D Opt", kNoiseIters, static_cast<float>(kNoiseIters), _results[0].avgCycles, [&](int i) {
        precomputeNoise1D_Opt(edgeOpt, edgeNoise, 1.0f, static_cast<float>(i & 7), 0.0f);
    });

    size_t noiseDiffs = benchDiffBytes(edgeCur, edgeOpt, kEdgeW);
    debugPrintf(DebugFeature::SYSTEM, "  [Verify] Noise1D diffs=%u\r\n", static_cast<unsigned>(noiseDiffs));

    // --- 2. SceneObject init: FastNoiseLite vs FastRNG ---
    constexpr int kObjIters = 500;
    volatile float objSink = 0.0f;
    MockTreeInit mockTree{};

    _results[2] = runBenchmarkVoid("ObjInit FNL", kObjIters, static_cast<float>(kObjIters), 0.0f, [&](int i) {
        initTree_FNL(mockTree, static_cast<float>(i & 127), 0.0f);
        objSink = mockTree.branchAngleVar + mockTree.branchLenVar;
    });
    _results[3] = runBenchmarkVoid("ObjInit RNG", kObjIters, static_cast<float>(kObjIters), _results[2].avgCycles, [&](int i) {
        initTree_RNG(mockTree, static_cast<float>(i & 127), 0.0f);
        objSink = mockTree.branchAngleVar + mockTree.branchLenVar;
    });
    (void)objSink;

    // --- 3. AssetDrawer::decodeRleFrame (RLE_VCOL8): per-pixel vs hoisted bounds ---
    constexpr int kVColIters = 200;
    uint8_t decCur[AssetDrawer::MAX_DECODE_BUFFER]{};
    uint8_t decOpt[AssetDrawer::MAX_DECODE_BUFFER]{};

    _results[4] = runBenchmarkVoid("VCol8 Cur", kVColIters, static_cast<float>(kVColIters), 0.0f, [&](int) {
        decodeVCol8_Cur(Asset_Sick_Cold, decCur, sizeof(decCur));
    });
    _results[5] = runBenchmarkVoid("VCol8 Hoist", kVColIters, static_cast<float>(kVColIters), _results[4].avgCycles, [&](int) {
        decodeVCol8_Hoist(Asset_Sick_Cold, decOpt, sizeof(decOpt));
    });

    const size_t spritePixels = static_cast<size_t>(Asset_Sick_Cold.width) * static_cast<size_t>(Asset_Sick_Cold.height);
    size_t vcolDiffs = benchDiffBytes(decCur, decOpt, spritePixels);
    debugPrintf(DebugFeature::SYSTEM, "  [Verify] VCol8 diffs=%u (hash=0x%08lX)\r\n",
                static_cast<unsigned>(vcolDiffs),
                static_cast<unsigned long>(benchHashBytes(decOpt, spritePixels)));
}
