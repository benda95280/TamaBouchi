#include "BenchPage24_GaugeAndSunLoops.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/CircleLUT.h"
#include "../../../Helper/Geometry.h"
#include "../../../Helper/FastDraw.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;

    inline void fbPlotSolidR2(uint8_t* buf, int x, int y) {
        if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        int physX = SCREEN_WIDTH - 1 - x;
        int physY = SCREEN_HEIGHT - 1 - y;
        buf[physX + (physY >> 3) * SCREEN_WIDTH] |= static_cast<uint8_t>(1u << (physY & 7));
    }

    inline void fbBresenhamLineR2(uint8_t* buf, int x0, int y0, int x1, int y1) {
        int dx = abs(x1 - x0);
        int sx = x0 < x1 ? 1 : -1;
        int dy = -abs(y1 - y0);
        int sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            fbPlotSolidR2(buf, x0, y0);
            if (x0 == x1 && y0 == y1) break;
            int e2 = err << 1;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    // ------------------------------------------------------------------------
    // 1. StatsScene::drawCircularGauge rasterization (trig+drawLine vs rot+px)
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void gaugeCurrentTrigLine(uint8_t* buf, int cx, int cy, int radius, int value, int maxVal) {
        if (value <= 0) return;
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;
        float startAngle = -HALF_PI_F;
        float endAngle = startAngle + (fillRatio * TWO_PI_F);
        float step = 1.0f / static_cast<float>(radius);

        for (float a = startAngle; a <= endAngle; a += step) {
            float c = TrigUtils::fastCos(a);
            float s = TrigUtils::fastSin(a);
            fbBresenhamLineR2(buf,
                              cx + static_cast<int>(c * (radius - 2)),
                              cy + static_cast<int>(s * (radius - 2)),
                              cx + static_cast<int>(c * radius),
                              cy + static_cast<int>(s * radius));
        }
    }

    __attribute__((noinline)) void gaugeOptRotPixels(uint8_t* buf, int cx, int cy, int radius, int value, int maxVal) {
        if (value <= 0) return;
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;

        float totalAngle = fillRatio * TWO_PI_F;
        float step = 1.0f / static_cast<float>(radius);
        int steps = static_cast<int>(totalAngle / step) + 1;

        float dc = TrigUtils::fastCos(step);
        float ds = TrigUtils::fastSin(step);
        float c = 0.0f;
        float s = -1.0f;
        float r0 = static_cast<float>(radius - 2);
        float r1 = static_cast<float>(radius - 1);
        float r2 = static_cast<float>(radius);

        for (int i = 0; i < steps; ++i) {
            fbPlotSolidR2(buf, cx + static_cast<int>(c * r0), cy + static_cast<int>(s * r0));
            fbPlotSolidR2(buf, cx + static_cast<int>(c * r1), cy + static_cast<int>(s * r1));
            fbPlotSolidR2(buf, cx + static_cast<int>(c * r2), cy + static_cast<int>(s * r2));
            float nc = c * dc - s * ds;
            float ns = s * dc + c * ds;
            c = nc;
            s = ns;
        }
    }

    // ------------------------------------------------------------------------
    // 2. ProceduralBackground sun rays: 40 trig/frame vs cached endpoints (50ms)
    // ------------------------------------------------------------------------
    struct SunRaySeg { int16_t x1, y1, x2, y2; };

    __attribute__((noinline)) uint32_t sunRaysComputeAndClip(int sunX, int sunY, float phase, float rayScale, int groundY,
                                                             std::array<SunRaySeg, 8>* outSegs = nullptr) {
        constexpr int SUN_INNER_RADIUS = 7;
        int sunOuterRadius = 5 + static_cast<int>(10.0f * rayScale);
        uint32_t acc = 0;

        for (int i = 0; i < 8; ++i) {
            float angle = (TWO_PI_F * 0.125f) * i + phase;
            float rayLenVar = (2.0f * TrigUtils::fastSin(phase * 2.5f + i * 0.7f)) * rayScale;
            int x1 = sunX + static_cast<int>(roundf(TrigUtils::fastCos(angle) * SUN_INNER_RADIUS));
            int y1 = sunY + static_cast<int>(roundf(TrigUtils::fastSin(angle) * SUN_INNER_RADIUS));
            int x2 = sunX + static_cast<int>(roundf(TrigUtils::fastCos(angle) * (sunOuterRadius + rayLenVar)));
            int y2 = sunY + static_cast<int>(roundf(TrigUtils::fastSin(angle) * (sunOuterRadius + rayLenVar)));
            if (Geometry::clipLine(x1, y1, x2, y2, 0, 0, SCREEN_WIDTH - 1, groundY - 1)) {
                acc += static_cast<uint32_t>(x1 + y1 + x2 + y2);
                if (outSegs) {
                    (*outSegs)[i] = { static_cast<int16_t>(x1), static_cast<int16_t>(y1),
                                      static_cast<int16_t>(x2), static_cast<int16_t>(y2) };
                }
            } else if (outSegs) {
                (*outSegs)[i] = { 0, 0, 0, 0 };
            }
        }
        return acc;
    }

    // ------------------------------------------------------------------------
    // 3. ProceduralBackground::drawClippedFilledCircle moon alpha dither
    // ------------------------------------------------------------------------
    __attribute__((noinline)) uint32_t moonDitherMod100(uint8_t* buf, int cx, int cy, int r, int clipY, float alpha) {
        uint32_t count = 0;
        for (int i = -r; i <= r; ++i) {
            int currentY = cy + i;
            if (currentY >= clipY || currentY < 0) continue;
            int halfWidth = CIRCLE_WIDTHS.widths[r][i + r];
            for (int dx = -halfWidth; dx <= halfWidth; ++dx) {
                int pixelX = cx + dx;
                float pixelHash = static_cast<float>(abs(pixelX * 13 + currentY * 7) % 100) / 100.0f;
                if (pixelHash < alpha) {
                    fbPlotSolidR2(buf, pixelX, currentY);
                    ++count;
                }
            }
        }
        return count;
    }

    __attribute__((noinline)) uint32_t moonDitherHashDirect(uint8_t* buf, int cx, int cy, int r, int clipY, float alpha) {
        uint32_t count = 0;
        for (int i = -r; i <= r; ++i) {
            int currentY = cy + i;
            if (currentY >= clipY || currentY < 0) continue;
            int halfWidth = CIRCLE_WIDTHS.widths[r][i + r];
            int xStart = std::max(0, cx - halfWidth);
            int xEnd   = std::min(static_cast<int>(SCREEN_WIDTH) - 1, cx + halfWidth);
            if (xStart > xEnd) continue;

            int physY = SCREEN_HEIGHT - 1 - currentY;
            uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
            uint8_t* p = buf + (physY >> 3) * SCREEN_WIDTH + (SCREEN_WIDTH - 1 - xStart);

            for (int px = xStart; px <= xEnd; ++px) {
                if (FastDraw::spatialDither(px, currentY, alpha)) {
                    *p |= mask;
                    ++count;
                }
                --p;
            }
        }
        return count;
    }
}

void BenchPage24_GaugeAndSunLoops::run(const BenchmarkTestData&) {
    auto fbBase = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbOpt  = std::make_unique<uint8_t[]>(FB_SIZE);
    if (!fbBase || !fbOpt) return;

    // 1. StatsScene circular gauge (2 gauges/frame x 120 frames, radius=12, 100%)
    constexpr int GAUGE_ITERS = 120;
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            gaugeCurrentTrigLine(fbBase.get(), 32, 28, 12, 100, 100);
            gaugeCurrentTrigLine(fbBase.get(), 96, 28, 12, 85, 100);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Gauge TrgLn", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / GAUGE_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            gaugeOptRotPixels(fbOpt.get(), 32, 28, 12, 100, 100);
            gaugeOptRotPixels(fbOpt.get(), 96, 28, 12, 85, 100);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / GAUGE_ITERS;
        _results[1] = { "Gauge RotPx", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }
    size_t gaugeByteDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    // 2. Sun rays (600 frames; animation phase advances once every 3 frames @ ~60fps)
    constexpr int SUN_ITERS = 600;
    uint32_t sunSumA = 0, sunSumB = 0;
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        float phase = 0.0f;
        for (int i = 0; i < SUN_ITERS; ++i) {
            if ((i % 3) == 0) phase += 0.025f;
            sink += sunRaysComputeAndClip(64, 12, phase, 0.9f, 21);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        sunSumA = sink;
        _results[2] = { "SunRay Trig", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / SUN_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        std::array<SunRaySeg, 8> cache{};
        float cachedPhase = -1.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        float phase = 0.0f;
        for (int i = 0; i < SUN_ITERS; ++i) {
            if ((i % 3) == 0) phase += 0.025f;
            if (phase != cachedPhase) {
                cachedPhase = phase;
                sunRaysComputeAndClip(64, 12, phase, 0.9f, 21, &cache);
            }
            uint32_t frameAcc = 0;
            for (int k = 0; k < 8; ++k) {
                frameAcc += static_cast<uint32_t>(cache[k].x1 + cache[k].y1 + cache[k].x2 + cache[k].y2);
            }
            sink += frameAcc;
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        sunSumB = sink;
        float optCyc = static_cast<float>(diff) / SUN_ITERS;
        _results[3] = { "SunRay Cach", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }

    // 3. Moon alpha fade circle (% 100 division vs FastDraw::spatialDither direct row ptr)
    constexpr int MOON_ITERS = 400;
    uint32_t moonOnA = 0, moonOnB = 0;
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < MOON_ITERS; ++i) {
            moonOnA += moonDitherMod100(fbBase.get(), 90, 10, 4, 21, 0.5f);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Moon %100", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / MOON_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < MOON_ITERS; ++i) {
            moonOnB += moonDitherHashDirect(fbOpt.get(), 90, 10, 4, 21, 0.5f);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / MOON_ITERS;
        _results[5] = { "Moon Hash", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[4].avgCycles / optCyc };
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Gauge byteDiffs=%lu | SunSum=%lu/%lu match=%s | MoonPx=%lu/%lu\r\n",
                static_cast<unsigned long>(gaugeByteDiffs),
                static_cast<unsigned long>(sunSumA),
                static_cast<unsigned long>(sunSumB),
                (sunSumA == sunSumB) ? "OK" : "DIFF",
                static_cast<unsigned long>(moonOnA / MOON_ITERS),
                static_cast<unsigned long>(moonOnB / MOON_ITERS));
}
