#include "BenchPage19_NoisePrecomp.h"
#include "../../../DebugUtils.h"
#include "FastNoiseLite.h"
#include "../../../Helper/NoiseCache.h"
#include <Arduino.h>
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <memory>

namespace {
    constexpr uint16_t NC_W = 64;
    constexpr uint16_t NC_H = 32;

    __attribute__((noinline)) void precomputeCurrentDiv(NoiseCache<NC_W, NC_H>& cache, FastNoiseLite& noise) {
        cache.precompute(noise, 0.08f, 10.0f, 20.0f);
    }

    __attribute__((noinline)) void precomputeReciprocalOpt(uint8_t* outMap, FastNoiseLite& noise, float scale, float offsetX, float offsetY) {
        constexpr float invW = 1.0f / static_cast<float>(NC_W);
        constexpr float invH = 1.0f / static_cast<float>(NC_H);
        for (uint16_t y = 0; y < NC_H; ++y) {
            float blendY = static_cast<float>(y) * invH;
            float invBlendY = 1.0f - blendY;
            float sy0 = static_cast<float>(y) * scale + offsetY;
            float sy1 = static_cast<float>(y - NC_H) * scale + offsetY;
            uint8_t* row = outMap + static_cast<size_t>(y) * NC_W;
            for (uint16_t x = 0; x < NC_W; ++x) {
                float sx0 = static_cast<float>(x) * scale + offsetX;
                float sx1 = static_cast<float>(x - NC_W) * scale + offsetX;
                float v1 = noise.GetNoise(sx0, sy0);
                float v2 = noise.GetNoise(sx1, sy0);
                float v3 = noise.GetNoise(sx0, sy1);
                float v4 = noise.GetNoise(sx1, sy1);
                float blendX = static_cast<float>(x) * invW;
                float invBlendX = 1.0f - blendX;
                float valTop = v1 * invBlendX + v2 * blendX;
                float valBot = v3 * invBlendX + v4 * blendX;
                float val = valTop * invBlendY + valBot * blendY;
                row[x] = static_cast<uint8_t>((val + 1.0f) * 127.5f);
            }
        }
    }
}

void BenchPage19_NoisePrecomp::run(const BenchmarkTestData& data) {
    auto noisePtr = std::make_unique<FastNoiseLite>();
    auto cacheA = std::make_unique<NoiseCache<NC_W, NC_H>>();
    auto mapB = std::make_unique<uint8_t[]>(static_cast<size_t>(NC_W) * NC_H);
    if (!noisePtr || !cacheA || !mapB) {
        debugPrint(DebugFeature::SYSTEM, "  [Verify] BenchPage19 alloc failed!");
        return;
    }

    FastNoiseLite& noise = *noisePtr;
    noise.SetSeed(1337);
    noise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    noise.SetFrequency(0.08f);
    noise.SetFractalType(FastNoiseLite::FractalType_FBm);
    noise.SetFractalOctaves(2);

    // 1. Precompute 4x torus division vs reciprocal multiplication + hoisted Y
    constexpr int PRE_ITERS = 1;
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < PRE_ITERS; ++i) {
            precomputeCurrentDiv(*cacheA, noise);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Noise PreDiv", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / PRE_ITERS, 1.0f };
    }
    delay(2);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < PRE_ITERS; ++i) {
            precomputeReciprocalOpt(mapB.get(), noise, 0.08f, 10.0f, 20.0f);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / PRE_ITERS;
        _results[1] = { "Noise PreMul", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }
    delay(2);

    int maxCellDiff = 0;
    size_t diffCount = 0;
    for (uint16_t y = 0; y < NC_H; ++y) {
        for (uint16_t x = 0; x < NC_W; ++x) {
            int d = std::abs(static_cast<int>(cacheA->getDirect(x, y)) - static_cast<int>(mapB[y * NC_W + x]));
            if (d > 0) {
                ++diffCount;
                if (d > maxCellDiff) maxCellDiff = d;
            }
        }
    }

    // 2. Live GetNoise vs NoiseCache lookup for 10 cells per frame (_2Cellular scenario)
    constexpr int FRAME_ITERS = 200;
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int f = 0; f < FRAME_ITERS; ++f) {
            for (int c = 0; c < 10; ++c) {
                int idx = (f + c) & (BenchmarkTestData::TEST_SAMPLES - 1);
                sink += noise.GetNoise(data.testVecX[idx], data.testVecY[idx]);
                asm volatile("" : "+r"(sink));
            }
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Live 10xNoise", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FRAME_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int f = 0; f < FRAME_ITERS; ++f) {
            for (int c = 0; c < 10; ++c) {
                int idx = (f + c) & (BenchmarkTestData::TEST_SAMPLES - 1);
                sink += cacheA->get(static_cast<int>(data.testVecX[idx]), static_cast<int>(data.testVecY[idx]));
                asm volatile("" : "+r"(sink));
            }
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / FRAME_ITERS;
        _results[3] = { "Cache 10xGet", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Precompute diffCells=%lu maxDelta=%d | cacheHash=0x%08lX\r\n",
                static_cast<unsigned long>(diffCount),
                maxCellDiff,
                static_cast<unsigned long>(benchHashBytes(mapB.get(), static_cast<size_t>(NC_W) * NC_H)));
}
