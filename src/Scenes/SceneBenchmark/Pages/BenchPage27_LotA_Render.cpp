#include "BenchPage27_LotA_Render.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/FastDraw.h"
#include "../../../Helper/FastRNG.h"
#include "../../../Helper/FixedPoint.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <pgmspace.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;
    constexpr int SPRITE_W = 24;
    constexpr int SPRITE_H = 24;
    constexpr int SPRITE_2BPP_BYTES = (SPRITE_W * SPRITE_H) / 4;

    inline void fbPlotModeR2(uint8_t* buf, int x, int y, uint8_t color) {
        if (!buf || x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        const int physX = (SCREEN_WIDTH - 1) - x;
        const int physY = (SCREEN_HEIGHT - 1) - y;
        const int idx = physX + (physY >> 3) * SCREEN_WIDTH;
        const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        if (color != 0u) buf[idx] |= mask;
        else             buf[idx] &= static_cast<uint8_t>(~mask);
    }

    inline void fbDrawVLineXor(uint8_t* buf, int x, int y, int h) {
        if (!buf || x < 0 || x >= SCREEN_WIDTH || h <= 0) return;
        if (y < 0) { h += y; y = 0; }
        if (y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
        if (h <= 0) return;
        const int physX = (SCREEN_WIDTH - 1) - x;
        const int physY_bottom = (SCREEN_HEIGHT - 1) - y;
        const int physY_top = (SCREEN_HEIGHT - 1) - (y + h - 1);
        const int page_top = physY_top >> 3;
        const int page_bottom = physY_bottom >> 3;
        uint8_t* ptr = &buf[physX + page_top * SCREEN_WIDTH];
        for (int page = page_top; page <= page_bottom; ++page) {
            uint8_t mask = 0xFFu;
            if (page == page_top) mask &= static_cast<uint8_t>(0xFFu << (physY_top & 7));
            if (page == page_bottom) mask &= static_cast<uint8_t>(0xFFu >> (7 - (physY_bottom & 7)));
            *ptr ^= mask;
            ptr += SCREEN_WIDTH;
        }
    }

    // ------------------------------------------------------------------------
    // 1. AssetDrawer::draw2bpp: per-pixel plot vs row-hoisted R2 write
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void draw2bppPerPixel(uint8_t* fb, int rX, int rY, int width, int height, const uint8_t* data, size_t maxBytes) {
        size_t byteIdx = 0;
        const size_t rowBytes = static_cast<size_t>((width + 3) >> 2);
        for (int y = 0; y < height; ++y) {
            const int drawY = rY + y;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) {
                byteIdx += rowBytes;
                continue;
            }
            for (int x = 0; x < width; x += 4) {
                if (byteIdx >= maxBytes) break;
                const uint8_t byteVal = pgm_read_byte(&data[byteIdx++]);
                const uint8_t p0 = (byteVal >> 6) & 0b11;
                if (p0 == 0b00) fbPlotModeR2(fb, rX + x, drawY, 0);
                else if (p0 == 0b01) fbPlotModeR2(fb, rX + x, drawY, 1);
                if (x + 1 < width) {
                    const uint8_t p1 = (byteVal >> 4) & 0b11;
                    if (p1 == 0b00) fbPlotModeR2(fb, rX + x + 1, drawY, 0);
                    else if (p1 == 0b01) fbPlotModeR2(fb, rX + x + 1, drawY, 1);
                }
                if (x + 2 < width) {
                    const uint8_t p2 = (byteVal >> 2) & 0b11;
                    if (p2 == 0b00) fbPlotModeR2(fb, rX + x + 2, drawY, 0);
                    else if (p2 == 0b01) fbPlotModeR2(fb, rX + x + 2, drawY, 1);
                }
                if (x + 3 < width) {
                    const uint8_t p3 = byteVal & 0b11;
                    if (p3 == 0b00) fbPlotModeR2(fb, rX + x + 3, drawY, 0);
                    else if (p3 == 0b01) fbPlotModeR2(fb, rX + x + 3, drawY, 1);
                }
            }
        }
    }

    __attribute__((noinline)) void draw2bppRowHoisted(uint8_t* fb, int rX, int rY, int width, int height, const uint8_t* data, size_t maxBytes) {
        size_t byteIdx = 0;
        const size_t rowBytes = static_cast<size_t>((width + 3) >> 2);
        const int maxDrawX = SCREEN_WIDTH - 1;
        for (int y = 0; y < height; ++y) {
            const int drawY = rY + y;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) {
                byteIdx += rowBytes;
                continue;
            }
            const int physY = (SCREEN_HEIGHT - 1) - drawY;
            const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
            const uint8_t invMask = static_cast<uint8_t>(~mask);
            uint8_t* rowPtr = fb + (physY >> 3) * SCREEN_WIDTH;

            for (int x = 0; x < width; x += 4) {
                if (byteIdx >= maxBytes) break;
                const uint8_t byteVal = pgm_read_byte(&data[byteIdx++]);
                const int baseX = rX + x;

                if (baseX >= 0 && baseX < SCREEN_WIDTH) {
                    const uint8_t p0 = (byteVal >> 6) & 0b11;
                    if (p0 == 0b00) rowPtr[maxDrawX - baseX] &= invMask;
                    else if (p0 == 0b01) rowPtr[maxDrawX - baseX] |= mask;
                }
                if (x + 1 < width && baseX + 1 >= 0 && baseX + 1 < SCREEN_WIDTH) {
                    const uint8_t p1 = (byteVal >> 4) & 0b11;
                    if (p1 == 0b00) rowPtr[maxDrawX - (baseX + 1)] &= invMask;
                    else if (p1 == 0b01) rowPtr[maxDrawX - (baseX + 1)] |= mask;
                }
                if (x + 2 < width && baseX + 2 >= 0 && baseX + 2 < SCREEN_WIDTH) {
                    const uint8_t p2 = (byteVal >> 2) & 0b11;
                    if (p2 == 0b00) rowPtr[maxDrawX - (baseX + 2)] &= invMask;
                    else if (p2 == 0b01) rowPtr[maxDrawX - (baseX + 2)] |= mask;
                }
                if (x + 3 < width && baseX + 3 >= 0 && baseX + 3 < SCREEN_WIDTH) {
                    const uint8_t p3 = byteVal & 0b11;
                    if (p3 == 0b00) rowPtr[maxDrawX - (baseX + 3)] &= invMask;
                    else if (p3 == 0b01) rowPtr[maxDrawX - (baseX + 3)] |= mask;
                }
            }
        }
    }

    // ------------------------------------------------------------------------
    // 2. AssetDrawer::drawTransformed (2BPP): getPixelState vs direct lookup
    // ------------------------------------------------------------------------
    __attribute__((noinline)) int mockGetPixelState2bpp(const uint8_t* bitmap, int w, int h, int x, int y) {
        if (!bitmap || x < 0 || x >= w || y < 0 || y >= h) return -1;
        const int pixelIdx = y * w + x;
        const uint8_t packed = pgm_read_byte(bitmap + (pixelIdx >> 2));
        const uint8_t val = (packed >> (6 - ((pixelIdx & 3) << 1))) & 0b11;
        switch (val) {
            case 0b00: return 0;
            case 0b01: return 1;
            default:   return -1;
        }
    }

    template <bool UseDirect>
    __attribute__((noinline)) void xform2bpp(uint8_t* fb, const uint8_t* bitmap, int srcW, int srcH,
                                             int centerX, int centerY, float scale, float angleDeg) {
        const float rads = angleDeg * DEG_TO_RAD_F;
        const float cosA = TrigUtils::fastCos(rads);
        const float sinA = TrigUtils::fastSin(rads);
        const float invScale = 1.0f / scale;
        const float dSrcX_dDstX = cosA * invScale;
        const float dSrcY_dDstX = -sinA * invScale;
        const float dSrcX_dDstY = sinA * invScale;
        const float dSrcY_dDstY = cosA * invScale;
        const int32_t stepXx = FLOAT_TO_FP(dSrcX_dDstX);
        const int32_t stepYx = FLOAT_TO_FP(dSrcY_dDstX);
        const float cx = srcW * 0.5f;
        const float cy = srcH * 0.5f;
        const int scaledW = static_cast<int>(roundf(srcW * scale * 1.5f));
        const int scaledH = static_cast<int>(roundf(srcH * scale * 1.5f));
        const int destStartX = centerX - scaledW / 2;
        const int destStartY = centerY - scaledH / 2;
        const int dyBegin = std::max(0, -destStartY);
        const int dyEnd   = std::min(scaledH, static_cast<int>(SCREEN_HEIGHT) - destStartY);
        const int dxBegin = std::max(0, -destStartX);
        const int dxEnd   = std::min(scaledW, static_cast<int>(SCREEN_WIDTH) - destStartX);
        if (dyBegin >= dyEnd || dxBegin >= dxEnd) return;

        const float startRelX = static_cast<float>(dxBegin) - (scaledW * 0.5f);
        for (int dy = dyBegin; dy < dyEnd; ++dy) {
            const int screenY = destStartY + dy;
            const int physY = (SCREEN_HEIGHT - 1) - screenY;
            const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
            const uint8_t invMask = static_cast<uint8_t>(~mask);
            uint8_t* dp = fb + (physY >> 3) * SCREEN_WIDTH + ((SCREEN_WIDTH - 1) - (destStartX + dxBegin));

            const float relY = static_cast<float>(dy) - (scaledH * 0.5f);
            int32_t srcX_fp = FLOAT_TO_FP(startRelX * dSrcX_dDstX + relY * dSrcX_dDstY + cx);
            int32_t srcY_fp = FLOAT_TO_FP(startRelX * dSrcY_dDstX + relY * dSrcY_dDstY + cy);

            for (int dx = dxBegin; dx < dxEnd; ++dx) {
                const int px = FP_TO_INT(srcX_fp);
                const int py = FP_TO_INT(srcY_fp);
                if (px >= 0 && px < srcW && py >= 0 && py < srcH) {
                    int pixelState = -1;
                    if constexpr (UseDirect) {
                        const int pixelIdx = py * srcW + px;
                        const uint8_t packed = pgm_read_byte(bitmap + (pixelIdx >> 2));
                        const uint8_t val = (packed >> (6 - ((pixelIdx & 3) << 1))) & 0b11;
                        if (val == 0b00) pixelState = 0;
                        else if (val == 0b01) pixelState = 1;
                    } else {
                        pixelState = mockGetPixelState2bpp(bitmap, srcW, srcH, px, py);
                    }
                    if (pixelState != -1) {
                        if (pixelState != 0) *dp |= mask;
                        else                 *dp &= invMask;
                    }
                }
                --dp;
                srcX_fp += stepXx;
                srcY_fp += stepYx;
            }
        }
    }

    // ------------------------------------------------------------------------
    // 3. AuroraWeatherEffect: rng.next(100) + roundf vs spatialDither01
    // ------------------------------------------------------------------------
    struct Curtain { float baseY, amplitude, frequency, timeOffset; int thickness; };

    __attribute__((noinline)) void auroraRngRoundf(uint8_t* fb, const Curtain* curtains, int count, float alpha, FastRNG& rng) {
        constexpr float invW = 1.0f / static_cast<float>(SCREEN_WIDTH);
        for (int i = 0; i < count; ++i) {
            const auto& c = curtains[i];
            const float halfThick = c.thickness * 0.5f;
            float phase = c.timeOffset;
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                const float thresh = (static_cast<float>(x) * invW * 70.0f + 30.0f) * alpha;
                if (static_cast<float>(rng.next(100)) > thresh) {
                    phase += c.frequency;
                    continue;
                }
                const float yPos = c.baseY + TrigUtils::fastSin(phase) * c.amplitude;
                const int startY = static_cast<int>(roundf(yPos - halfThick));
                fbDrawVLineXor(fb, x, startY, c.thickness);
                phase += c.frequency;
            }
        }
    }

    __attribute__((noinline)) void auroraSpatialDither(uint8_t* fb, const Curtain* curtains, int count, float alpha) {
        constexpr float invW = 1.0f / static_cast<float>(SCREEN_WIDTH);
        for (int i = 0; i < count; ++i) {
            const auto& c = curtains[i];
            const float halfThick = c.thickness * 0.5f;
            float phase = c.timeOffset;
            const int animSeed = static_cast<int>(c.timeOffset * 16.0f) + i * 31;
            const int baseYInt = static_cast<int>(c.baseY);
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                const float thresh01 = (static_cast<float>(x) * invW * 0.70f + 0.30f) * alpha;
                if (FastDraw::spatialDither01(x + animSeed, baseYInt) > thresh01) {
                    phase += c.frequency;
                    continue;
                }
                const float yPos = c.baseY + TrigUtils::fastSin(phase) * c.amplitude;
                const int startY = static_cast<int>(yPos - halfThick);
                fbDrawVLineXor(fb, x, startY, c.thickness);
                phase += c.frequency;
            }
        }
    }
}

void BenchPage27_LotA_Render::run(const BenchmarkTestData&) {
    auto fbA = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbB = std::make_unique<uint8_t[]>(FB_SIZE);
    auto sprite = std::make_unique<uint8_t[]>(SPRITE_2BPP_BYTES);
    if (!fbA || !fbB || !sprite) {
        debugPrint(DebugFeature::SYSTEM, "  [Verify] BenchPage27 alloc failed!");
        return;
    }

    for (int i = 0; i < SPRITE_2BPP_BYTES; ++i) {
        sprite[static_cast<size_t>(i)] = static_cast<uint8_t>((i * 53 + 17) & 0xFF);
    }

    // 1. draw2bpp (partially clipped at left edge x = -4)
    constexpr int BPP_ITERS = 400;
    memset(fbA.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BPP_ITERS; ++i) {
            draw2bppPerPixel(fbA.get(), -4, 18, SPRITE_W, SPRITE_H, sprite.get(), SPRITE_2BPP_BYTES);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "2Bpp Pix", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BPP_ITERS, 1.0f };
    }
    memset(fbB.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BPP_ITERS; ++i) {
            draw2bppRowHoisted(fbB.get(), -4, 18, SPRITE_W, SPRITE_H, sprite.get(), SPRITE_2BPP_BYTES);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / BPP_ITERS;
        _results[1] = { "2Bpp Row", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[0].avgCycles / cyc };
    }
    const size_t bppDiffs = benchDiffBytes(fbA.get(), fbB.get(), FB_SIZE);

    // 2. drawTransformed 2BPP (1.4x scale, 28 deg)
    constexpr int XFM_ITERS = 200;
    memset(fbA.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < XFM_ITERS; ++i) {
            xform2bpp<false>(fbA.get(), sprite.get(), SPRITE_W, SPRITE_H, 64, 32, 1.4f, 28.0f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Xfm GetPix", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / XFM_ITERS, 1.0f };
    }
    memset(fbB.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < XFM_ITERS; ++i) {
            xform2bpp<true>(fbB.get(), sprite.get(), SPRITE_W, SPRITE_H, 64, 32, 1.4f, 28.0f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / XFM_ITERS;
        _results[3] = { "Xfm Direct", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[2].avgCycles / cyc };
    }
    const size_t xfmDiffs = benchDiffBytes(fbA.get(), fbB.get(), FB_SIZE);

    // 3. AuroraWeatherEffect dithering
    constexpr int AUR_ITERS = 150;
    const Curtain curtains[3] = {
        { 16.0f, 6.0f, 0.08f, 0.5f, 6 },
        { 24.0f, 8.0f, 0.05f, 1.3f, 8 },
        { 30.0f, 5.0f, 0.11f, 2.1f, 5 }
    };
    FastRNG rng;
    rng.seed(12345u);
    memset(fbA.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < AUR_ITERS; ++i) {
            auroraRngRoundf(fbA.get(), curtains, 3, 0.85f, rng);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Aur RngRnd", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / AUR_ITERS, 1.0f };
    }
    memset(fbB.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < AUR_ITERS; ++i) {
            auroraSpatialDither(fbB.get(), curtains, 3, 0.85f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / AUR_ITERS;
        _results[5] = { "Aur Dither", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[4].avgCycles / cyc };
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] 2Bpp diffs=%lu | Xfm diffs=%lu | Aurora ditherHash=0x%08lX\r\n",
                static_cast<unsigned long>(bppDiffs),
                static_cast<unsigned long>(xfmDiffs),
                static_cast<unsigned long>(benchHashBytes(fbB.get(), FB_SIZE)));
}
