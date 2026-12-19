#include "BenchPage18_WeatherRender.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/FastRNG.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;

    struct Curtain {
        float baseY, amplitude, frequency, timeOffset;
        int thickness;
    };

    inline void fbDrawPixelXor(uint8_t* buf, int x, int y) {
        if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        int physX = SCREEN_WIDTH - 1 - x;
        int physY = SCREEN_HEIGHT - 1 - y;
        buf[physX + (physY >> 3) * SCREEN_WIDTH] ^= static_cast<uint8_t>(1u << (physY & 7));
    }

    inline void fbDrawVLineXor(uint8_t* buf, int x, int y, int h) {
        if (x < 0 || x >= SCREEN_WIDTH || h <= 0) return;
        if (y < 0) { h += y; y = 0; }
        if (y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
        if (h <= 0) return;
        int physX = SCREEN_WIDTH - 1 - x;
        int physY_bottom = SCREEN_HEIGHT - 1 - y;
        int physY_top = SCREEN_HEIGHT - 1 - (y + h - 1);
        int page_top = physY_top >> 3;
        int page_bottom = physY_bottom >> 3;
        uint8_t* ptr = &buf[physX + page_top * SCREEN_WIDTH];
        for (int page = page_top; page <= page_bottom; ++page) {
            uint8_t mask = 0xFFu;
            if (page == page_top) mask &= static_cast<uint8_t>(0xFFu << (physY_top & 7));
            if (page == page_bottom) mask &= static_cast<uint8_t>(0xFFu >> (7 - (physY_bottom & 7)));
            *ptr ^= mask;
            ptr += SCREEN_WIDTH;
        }
    }

    __attribute__((noinline)) void auroraCurrent(uint8_t* buf, const Curtain* curtains, int count, float alpha, FastRNG& rng) {
        for (int i = 0; i < count; ++i) {
            const auto& c = curtains[i];
            for (float x = 0; x < SCREEN_WIDTH; x += 1.0f) {
                if (rng.next(100) > (x / SCREEN_WIDTH * 70.0f + 30.0f) * alpha) continue;
                float y_offset = TrigUtils::fastSin(x * c.frequency + c.timeOffset) * c.amplitude;
                float y_pos = c.baseY + y_offset;
                for (int t = 0; t < c.thickness; ++t) {
                    int drawX = static_cast<int>(roundf(x));
                    int drawY = static_cast<int>(roundf(y_pos + t - c.thickness / 2.0f));
                    fbDrawPixelXor(buf, drawX, drawY);
                }
            }
        }
    }

    __attribute__((noinline)) void auroraFastVLine(uint8_t* buf, const Curtain* curtains, int count, float alpha, FastRNG& rng) {
        constexpr float INV_SCREEN_W = 1.0f / static_cast<float>(SCREEN_WIDTH);
        for (int i = 0; i < count; ++i) {
            const auto& c = curtains[i];
            float halfThick = c.thickness * 0.5f;
            float phase = c.timeOffset;
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                float thresh = (static_cast<float>(x) * INV_SCREEN_W * 70.0f + 30.0f) * alpha;
                if (static_cast<float>(rng.next(100)) > thresh) {
                    phase += c.frequency;
                    continue;
                }
                float y_pos = c.baseY + TrigUtils::fastSin(phase) * c.amplitude;
                int startY = static_cast<int>(roundf(y_pos - halfThick));
                fbDrawVLineXor(buf, x, startY, c.thickness);
                phase += c.frequency;
            }
        }
    }

    __attribute__((noinline)) void fogCurrentSim(uint8_t* buf, const uint8_t* noiseMap, float threshold, FastRNG& rng) {
        constexpr int step = 4;
        for (int x = 0; x < SCREEN_WIDTH; x += step) {
            int columnStartY = 20 + ((noiseMap[x & 63] * 15) >> 8);
            for (int y = columnStartY; y < SCREEN_HEIGHT; y += step) {
                float vFade = 1.0f;
                int dist = y - columnStartY;
                if (dist < 10) vFade = static_cast<float>(dist) / 10.0f;
                float n1 = noiseMap[((y & 31) * 64) + (x & 63)] / 255.0f;
                float n2 = noiseMap[(((y * 2) & 31) * 64) + ((x * 2) & 63)] / 255.0f;
                float combined = n1 * 0.6f + n2 * 0.4f;
                if (combined > threshold) {
                    float baseI = (combined - threshold) / (1.0f - threshold);
                    float finalI = std::min(1.0f, baseI * vFade);
                    if (finalI > 0.0f) {
                        int pixels = static_cast<int>(roundf(finalI * (step * step * 0.75f)));
                        for (int p = 0; p < pixels; ++p) {
                            int px = x + static_cast<int>(rng.next(0, step));
                            int py = y + static_cast<int>(rng.next(0, step));
                            if (px < SCREEN_WIDTH && py < SCREEN_HEIGHT) {
                                fbDrawPixelXor(buf, px, py);
                            }
                        }
                    }
                }
            }
        }
    }

    __attribute__((noinline)) void fogFixedPointOpt(uint8_t* buf, const uint8_t* noiseMap, uint8_t thresholdByte, FastRNG& rng) {
        constexpr int step = 4;
        uint32_t denom = 255u - thresholdByte;
        uint32_t invRange = denom > 0 ? (65536u / denom) : 65536u;
        for (int x = 0; x < SCREEN_WIDTH; x += step) {
            int columnStartY = 20 + ((noiseMap[x & 63] * 15) >> 8);
            int physXBase = SCREEN_WIDTH - 1 - x;
            for (int y = columnStartY; y < SCREEN_HEIGHT; y += step) {
                uint32_t n1 = noiseMap[((y & 31) * 64) + (x & 63)];
                uint32_t n2 = noiseMap[(((y * 2) & 31) * 64) + ((x * 2) & 63)];
                uint32_t combined = (n1 * 154u + n2 * 102u) >> 8;
                if (combined <= thresholdByte) continue;

                uint32_t baseI_q8 = std::min<uint32_t>(255u, ((combined - thresholdByte) * invRange) >> 8);
                int dist = y - columnStartY;
                if (dist < 10) baseI_q8 = (baseI_q8 * static_cast<uint32_t>(dist)) / 10u;
                int pixels = static_cast<int>((baseI_q8 * 12u + 128u) >> 8);
                if (pixels <= 0) continue;

                // Pick random positions inside 4x4 cell using a single rng.next call per 4 pixels!
                uint32_t r = rng.next();
                int bitsLeft = 32;
                for (int p = 0; p < pixels; ++p) {
                    if (bitsLeft < 4) { r = rng.next(); bitsLeft = 32; }
                    int dx = static_cast<int>(r & 3u);
                    int dy = static_cast<int>((r >> 2) & 3u);
                    r >>= 4;
                    bitsLeft -= 4;
                    int py = y + dy;
                    if (py < SCREEN_HEIGHT) {
                        int physX = physXBase - dx;
                        int physY = SCREEN_HEIGHT - 1 - py;
                        buf[physX + (physY >> 3) * SCREEN_WIDTH] ^= static_cast<uint8_t>(1u << (physY & 7));
                    }
                }
            }
        }
    }

    struct RainbowSeg { int16_t x1, y1, x2, y2; };

    __attribute__((noinline)) uint32_t rainbowCurrent(int cx, int cy, int startR, int bands, int thick, int spacing) {
        uint32_t accum = 0;
        for (int b = 0; b < bands; ++b) {
            int r = startR + b * (thick + spacing);
            int prevX = -1, prevY = -1;
            for (int deg = 180; deg <= 360; deg += 6) {
                float rad = static_cast<float>(deg) * (PI_F / 180.0f);
                int x = cx + static_cast<int>(roundf(TrigUtils::fastCos(rad) * r));
                int y = cy + static_cast<int>(roundf(TrigUtils::fastSin(rad) * r));
                if (prevX != -1) {
                    accum += static_cast<uint32_t>(x + y + prevX + prevY);
                }
                prevX = x;
                prevY = y;
            }
        }
        return accum;
    }

    __attribute__((noinline)) uint32_t rainbowCachedLUT(const RainbowSeg* segs, size_t count) {
        uint32_t accum = 0;
        for (size_t i = 0; i < count; ++i) {
            accum += static_cast<uint32_t>(segs[i].x2 + segs[i].y2 + segs[i].x1 + segs[i].y1);
        }
        return accum;
    }
}

void BenchPage18_WeatherRender::run(const BenchmarkTestData& data) {
    auto fbBase = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbOpt  = std::make_unique<uint8_t[]>(FB_SIZE);
    auto noiseMap = std::make_unique<uint8_t[]>(64 * 32);
    if (!fbBase || !fbOpt || !noiseMap) {
        debugPrint(DebugFeature::SYSTEM, "  [Verify] BenchPage18 alloc failed!");
        return;
    }
    for (int i = 0; i < 64 * 32; ++i) noiseMap[i] = static_cast<uint8_t>((i * 37 + 13) & 0xFF);

    Curtain curtains[3] = {
        {16.0f, 6.0f, 0.08f, 0.5f, 6},
        {24.0f, 8.0f, 0.05f, 1.3f, 8},
        {30.0f, 5.0f, 0.11f, 2.1f, 5}
    };

    // 1. Aurora
    constexpr int WEATHER_FRAMES = 60;
    FastRNG rngA, rngB;
    rngA.seed(12345u);
    rngB.seed(12345u);
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int f = 0; f < WEATHER_FRAMES; ++f) {
            auroraCurrent(fbBase.get(), curtains, 3, 1.0f, rngA);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Aurora Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / WEATHER_FRAMES, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int f = 0; f < WEATHER_FRAMES; ++f) {
            auroraFastVLine(fbOpt.get(), curtains, 3, 1.0f, rngB);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / WEATHER_FRAMES;
        _results[1] = { "Aurora VLine", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }
    size_t auroraDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    // 2. Fog
    rngA.seed(99999u);
    rngB.seed(99999u);
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int f = 0; f < WEATHER_FRAMES; ++f) {
            fogCurrentSim(fbBase.get(), noiseMap.get(), 0.45f, rngA);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Fog Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / WEATHER_FRAMES, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int f = 0; f < WEATHER_FRAMES; ++f) {
            fogFixedPointOpt(fbOpt.get(), noiseMap.get(), 115u, rngB);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / WEATHER_FRAMES;
        _results[3] = { "Fog FixedPt", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }

    // 3. Rainbow static arc segments
    constexpr int BANDS = 4;
    constexpr int STEPS = 30;
    std::array<RainbowSeg, BANDS * STEPS> segCache{};
    size_t segIdx = 0;
    for (int b = 0; b < BANDS; ++b) {
        int r = 70 + b * (3 + 2);
        int prevX = -1, prevY = -1;
        for (int deg = 180; deg <= 360; deg += 6) {
            float rad = static_cast<float>(deg) * (PI_F / 180.0f);
            int x = 64 + static_cast<int>(roundf(TrigUtils::fastCos(rad) * r));
            int y = 74 + static_cast<int>(roundf(TrigUtils::fastSin(rad) * r));
            if (prevX != -1 && segIdx < segCache.size()) {
                segCache[segIdx++] = { static_cast<int16_t>(prevX), static_cast<int16_t>(prevY),
                                       static_cast<int16_t>(x), static_cast<int16_t>(y) };
            }
            prevX = x; prevY = y;
        }
    }

    constexpr int RB_ITERS = 500;
    uint32_t rbSumA = 0, rbSumB = 0;
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RB_ITERS; ++i) {
            sink += rainbowCurrent(64, 74, 70, BANDS, 3, 2);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        rbSumA = sink;
        _results[4] = { "Rainbw Trig", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / RB_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RB_ITERS; ++i) {
            sink += rainbowCachedLUT(segCache.data(), segIdx);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        rbSumB = sink;
        float optCyc = static_cast<float>(diff) / RB_ITERS;
        _results[5] = { "Rainbw Cache", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[4].avgCycles / optCyc };
    }

    (void)data;
    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Aurora byteDiffs=%lu | Rainbow coordSumA=%lu coordSumB=%lu match=%s\r\n",
                static_cast<unsigned long>(auroraDiffs),
                static_cast<unsigned long>(rbSumA),
                static_cast<unsigned long>(rbSumB),
                (rbSumA == rbSumB) ? "OK" : "DIFF");
}
