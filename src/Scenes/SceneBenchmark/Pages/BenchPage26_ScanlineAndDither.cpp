#include "BenchPage26_ScanlineAndDither.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/CircleLUT.h"
#include "../../../Helper/FixedPoint.h"
#include "../../../Helper/FastDraw.h"
#include "../../../Helper/GeneratedAssets.h"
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

    inline void fbPlotModeR2(uint8_t* buf, int x, int y, uint8_t color) {
        if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        const int physX = (SCREEN_WIDTH - 1) - x;
        const int physY = (SCREEN_HEIGHT - 1) - y;
        const int idx = physX + (physY >> 3) * SCREEN_WIDTH;
        const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        if (color != 0u) buf[idx] |= mask;
        else             buf[idx] &= static_cast<uint8_t>(~mask);
    }

    inline void fbDrawHLineSolidSlow(uint8_t* buf, int x, int y, int w) {
        if (y < 0 || y >= SCREEN_HEIGHT || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
        if (w <= 0) return;
        const int physY = (SCREEN_HEIGHT - 1) - y;
        const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        const int baseIdx = (physY >> 3) * SCREEN_WIDTH;
        for (int i = 0; i < w; ++i) {
            buf[(SCREEN_WIDTH - 1) - (x + i) + baseIdx] |= mask;
        }
    }

    inline uint16_t floatDensityToThresh1024(float density) {
        if (density <= 0.0f) return 0;
        if (density >= 1.0f) return 1024;
        const float scaled = ceilf(density * 1024.0f);
        return (scaled >= 1024.0f) ? 1024u : static_cast<uint16_t>(scaled);
    }

    inline bool spatialDitherInt1024(int x, int y, uint16_t thresh1024) {
        uint32_t seed = (static_cast<uint32_t>(x) * 73856093u) ^ (static_cast<uint32_t>(y) * 19349663u);
        seed = (seed ^ (seed >> 16)) * 0x85ebca6bu;
        return static_cast<uint16_t>(seed & 0x3FFu) < thresh1024;
    }

    // ------------------------------------------------------------------------
    // 1. AssetDrawer::drawTransformed inner pixel loop vs scanline-hoisted row
    // ------------------------------------------------------------------------
    void decodeRleToFlat2bpp(const GraphicAssetData& asset, uint8_t* outFlat) {
        const int total = asset.width * asset.height;
        memset(outFlat, 0xFF, static_cast<size_t>(total));
        const size_t maxBytes = static_cast<size_t>(total) * 2u;
        size_t i = 0;
        int drawn = 0;
        int cx = 0;
        int cy = 0;
        while (drawn < total && i < maxBytes) {
            const uint8_t b = pgm_read_byte(&asset.bitmap[i++]);
            const uint8_t color = b & 0b11;
            uint8_t len = (b >> 2) + 1;
            if (drawn + len > total) len = static_cast<uint8_t>(total - drawn);
            if (color <= 1) {
                for (int k = 0; k < len; ++k) {
                    const int px = cx + k;
                    if (px >= 0 && px < asset.width && cy < asset.height) {
                        outFlat[cy * asset.width + px] = color;
                    }
                }
            }
            drawn += len;
            cx += len;
            while (cx >= asset.width) { cx -= asset.width; cy++; }
        }
    }

    __attribute__((noinline)) void xformCurrentPixel(uint8_t* buf, const uint8_t* flat, int assetW, int assetH,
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

        const float cx = assetW * 0.5f;
        const float cy = assetH * 0.5f;
        const int scaledW = static_cast<int>(roundf(assetW * scale * 1.5f));
        const int scaledH = static_cast<int>(roundf(assetH * scale * 1.5f));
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
            const float relY = static_cast<float>(dy) - (scaledH * 0.5f);
            int32_t srcX_fp = FLOAT_TO_FP(startRelX * dSrcX_dDstX + relY * dSrcX_dDstY + cx);
            int32_t srcY_fp = FLOAT_TO_FP(startRelX * dSrcY_dDstX + relY * dSrcY_dDstY + cy);

            for (int dx = dxBegin; dx < dxEnd; ++dx) {
                const int px = FP_TO_INT(srcX_fp);
                const int py = FP_TO_INT(srcY_fp);
                if (px >= 0 && px < assetW && py >= 0 && py < assetH) {
                    const uint8_t val = flat[py * assetW + px];
                    if (val != 0xFFu) {
                        fbPlotModeR2(buf, destStartX + dx, screenY, val);
                    }
                }
                srcX_fp += stepXx;
                srcY_fp += stepYx;
            }
        }
    }

    __attribute__((noinline)) void xformRowHoisted(uint8_t* buf, const uint8_t* flat, int assetW, int assetH,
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

        const float cx = assetW * 0.5f;
        const float cy = assetH * 0.5f;
        const int scaledW = static_cast<int>(roundf(assetW * scale * 1.5f));
        const int scaledH = static_cast<int>(roundf(assetH * scale * 1.5f));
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
            uint8_t* dp = buf + (physY >> 3) * SCREEN_WIDTH + ((SCREEN_WIDTH - 1) - (destStartX + dxBegin));

            const float relY = static_cast<float>(dy) - (scaledH * 0.5f);
            int32_t srcX_fp = FLOAT_TO_FP(startRelX * dSrcX_dDstX + relY * dSrcX_dDstY + cx);
            int32_t srcY_fp = FLOAT_TO_FP(startRelX * dSrcY_dDstX + relY * dSrcY_dDstY + cy);

            for (int dx = dxBegin; dx < dxEnd; ++dx) {
                const int px = FP_TO_INT(srcX_fp);
                const int py = FP_TO_INT(srcY_fp);
                if (px >= 0 && px < assetW && py >= 0 && py < assetH) {
                    const uint8_t val = flat[py * assetW + px];
                    if (val != 0xFFu) {
                        if (val != 0u) *dp |= mask;
                        else           *dp &= invMask;
                    }
                }
                --dp;
                srcX_fp += stepXx;
                srcY_fp += stepYx;
            }
        }
    }

    // ------------------------------------------------------------------------
    // 2. CloudRenderer Twilight Pass (u8g2 drawHLine + float dither vs W32 + int1024)
    // ------------------------------------------------------------------------
    struct CloudCircleSpec { int8_t rx, ry, r; };
    constexpr CloudCircleSpec TEST_CLOUDS[3][3] = {
        { {-8, 1, 7},  {0, -2, 10}, {9, 1, 8} },
        { {-6, 1, 6},  {2, -1, 9},  {10, 2, 7} },
        { {-7, 2, 7},  {1, -2, 11}, {10, 0, 8} }
    };
    constexpr int CLOUD_ORIGIN_X[3] = { 26, 68, 108 };
    constexpr int CLOUD_ORIGIN_Y[3] = { 13, 18, 12 };

    __attribute__((noinline)) void cloudTwilightCur(uint8_t* buf, float darkness) {
        for (int i = 0; i < 3; ++i) {
            const int cx0 = CLOUD_ORIGIN_X[i];
            const int cy0 = CLOUD_ORIGIN_Y[i];
            for (int ci = 0; ci < 3; ++ci) {
                const int R = TEST_CLOUDS[i][ci].r;
                const int ccx = cx0 + TEST_CLOUDS[i][ci].rx;
                const int ccy = cy0 + TEST_CLOUDS[i][ci].ry;
                for (int dy = -R; dy <= R; ++dy) {
                    const int sy = ccy + dy;
                    if (sy >= cy0 + R || sy < 0 || sy >= SCREEN_HEIGHT) continue;
                    const int xSpan = CIRCLE_WIDTHS.widths[R][dy + R];
                    if (xSpan > 0) fbDrawHLineSolidSlow(buf, ccx - xSpan, sy, xSpan * 2 + 1);
                    else           fbPlotModeR2(buf, ccx, sy, 1);
                }
            }
        }
        for (int i = 0; i < 3; ++i) {
            const int cx0 = CLOUD_ORIGIN_X[i];
            const int cy0 = CLOUD_ORIGIN_Y[i];
            for (int ci = 0; ci < 3; ++ci) {
                const int R = TEST_CLOUDS[i][ci].r - 1;
                const int ccx = cx0 + TEST_CLOUDS[i][ci].rx;
                const int ccy = cy0 + TEST_CLOUDS[i][ci].ry;
                for (int dy = -R; dy <= R; ++dy) {
                    const int sy = ccy + dy;
                    if (sy >= cy0 + R || sy < 0 || sy >= SCREEN_HEIGHT) continue;
                    const int xSpan = CIRCLE_WIDTHS.widths[R][dy + R];
                    if (xSpan > 0) {
                        for (int px = ccx - xSpan; px <= ccx + xSpan; ++px) {
                            if (FastDraw::spatialDither(px, sy, darkness)) {
                                fbPlotModeR2(buf, px, sy, 0);
                            }
                        }
                    }
                }
            }
        }
    }

    __attribute__((noinline)) void cloudTwilightOpt(uint8_t* buf, float darkness) {
        using u32_alias = uint32_t __attribute__((__may_alias__));

        // Pass 1: Row pointer + W32 solid span fill
        for (int i = 0; i < 3; ++i) {
            const int cx0 = CLOUD_ORIGIN_X[i];
            const int cy0 = CLOUD_ORIGIN_Y[i];
            for (int ci = 0; ci < 3; ++ci) {
                const int R = TEST_CLOUDS[i][ci].r;
                const int ccx = cx0 + TEST_CLOUDS[i][ci].rx;
                const int ccy = cy0 + TEST_CLOUDS[i][ci].ry;
                for (int dy = -R; dy <= R; ++dy) {
                    const int sy = ccy + dy;
                    if (sy >= cy0 + R || sy < 0 || sy >= SCREEN_HEIGHT) continue;
                    const int xSpan = CIRCLE_WIDTHS.widths[R][dy + R];
                    int x = ccx - xSpan;
                    int w = xSpan * 2 + 1;
                    if (x < 0) { w += x; x = 0; }
                    if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
                    if (w <= 0) continue;

                    const int physY = (SCREEN_HEIGHT - 1) - sy;
                    const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
                    uint8_t* p = buf + (physY >> 3) * SCREEN_WIDTH + (SCREEN_WIDTH - x - w);
                    if (w >= 8) {
                        while (w > 0 && (reinterpret_cast<uintptr_t>(p) & 3u)) { *p++ |= mask; --w; }
                        const uint32_t m32 = static_cast<uint32_t>(mask) * 0x01010101u;
                        auto* p32 = reinterpret_cast<u32_alias*>(p);
                        while (w >= 4) { *p32++ |= m32; w -= 4; }
                        p = reinterpret_cast<uint8_t*>(p32);
                    }
                    while (w-- > 0) *p++ |= mask;
                }
            }
        }

        // Pass 2: Precomputed integer threshold + hoisted scanline pointer
        const uint16_t thresh1024 = floatDensityToThresh1024(darkness);
        for (int i = 0; i < 3; ++i) {
            const int cx0 = CLOUD_ORIGIN_X[i];
            const int cy0 = CLOUD_ORIGIN_Y[i];
            for (int ci = 0; ci < 3; ++ci) {
                const int R = TEST_CLOUDS[i][ci].r - 1;
                const int ccx = cx0 + TEST_CLOUDS[i][ci].rx;
                const int ccy = cy0 + TEST_CLOUDS[i][ci].ry;
                for (int dy = -R; dy <= R; ++dy) {
                    const int sy = ccy + dy;
                    if (sy >= cy0 + R || sy < 0 || sy >= SCREEN_HEIGHT) continue;
                    const int xSpan = CIRCLE_WIDTHS.widths[R][dy + R];
                    if (xSpan <= 0) continue;

                    const int pxStart = std::max(0, ccx - xSpan);
                    const int pxEnd   = std::min(static_cast<int>(SCREEN_WIDTH) - 1, ccx + xSpan);
                    if (pxStart > pxEnd) continue;

                    const int physY = (SCREEN_HEIGHT - 1) - sy;
                    const uint8_t invMask = static_cast<uint8_t>(~(1u << (physY & 7)));
                    uint8_t* dp = buf + (physY >> 3) * SCREEN_WIDTH + ((SCREEN_WIDTH - 1) - pxStart);
                    for (int px = pxStart; px <= pxEnd; ++px) {
                        if (spatialDitherInt1024(px, sy, thresh1024)) {
                            *dp &= invMask;
                        }
                        --dp;
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------------
    // 3. _1AwakeningSparkScene 64x32 ambient noise dot loop (drawPixel vs row)
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void sparkNoiseCur(uint8_t* buf, const uint8_t* noise64x32, int offX, int offY) {
        for (int y = 0; y < SCREEN_HEIGHT; y += 2) {
            const uint8_t* nRow = noise64x32 + (y >> 1) * 64;
            for (int x = 0; x < SCREEN_WIDTH; x += 2) {
                if (nRow[x >> 1] > 184u) {
                    fbPlotModeR2(buf, offX + x, offY + y, 1);
                }
            }
        }
    }

    __attribute__((noinline)) void sparkNoiseRow(uint8_t* buf, const uint8_t* noise64x32, int offX, int offY) {
        for (int y = 0; y < SCREEN_HEIGHT; y += 2) {
            const int drawY = offY + y;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) continue;
            const int physY = (SCREEN_HEIGHT - 1) - drawY;
            const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
            uint8_t* rowBase = buf + (physY >> 3) * SCREEN_WIDTH + (SCREEN_WIDTH - 1);
            const uint8_t* nRow = noise64x32 + (y >> 1) * 64;

            for (int x = 0; x < SCREEN_WIDTH; x += 2) {
                if (nRow[x >> 1] > 184u) {
                    const int drawX = offX + x;
                    if (drawX >= 0 && drawX < SCREEN_WIDTH) {
                        rowBase[-drawX] |= mask;
                    }
                }
            }
        }
    }
}

void BenchPage26_ScanlineAndDither::run(const BenchmarkTestData&) {
    auto fbCur = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbOpt = std::make_unique<uint8_t[]>(FB_SIZE);
    const int spriteTotal = Asset_Oeuf_Static.width * Asset_Oeuf_Static.height;
    auto flatSprite = std::make_unique<uint8_t[]>(static_cast<size_t>(spriteTotal));
    auto noiseMap = std::make_unique<uint8_t[]>(64u * 32u);
    if (!fbCur || !fbOpt || !flatSprite || !noiseMap) return;

    decodeRleToFlat2bpp(Asset_Oeuf_Static, flatSprite.get());
    for (int i = 0; i < 64 * 32; ++i) {
        noiseMap[static_cast<size_t>(i)] = static_cast<uint8_t>((i * 73 + 19) & 0xFF);
    }

    // 1. AssetDrawer::drawTransformed (32x32 @ 1.5x scale, 35 deg, partial top clip)
    constexpr int XFORM_ITERS = 200;
    memset(fbCur.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < XFORM_ITERS; ++i) {
            xformCurrentPixel(fbCur.get(), flatSprite.get(), Asset_Oeuf_Static.width, Asset_Oeuf_Static.height,
                              64, 24, 1.5f, 35.0f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Xform Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / XFORM_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < XFORM_ITERS; ++i) {
            xformRowHoisted(fbOpt.get(), flatSprite.get(), Asset_Oeuf_Static.width, Asset_Oeuf_Static.height,
                            64, 24, 1.5f, 35.0f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / XFORM_ITERS;
        _results[1] = { "Xform Row", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[0].avgCycles / cyc };
    }
    const size_t xformDiffs = benchDiffBytes(fbCur.get(), fbOpt.get(), FB_SIZE);

    // 2. CloudRenderer Twilight Fade (W32 solid + int1024 hoisted scanline dither)
    constexpr int CLOUD_ITERS = 200;
    memset(fbCur.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < CLOUD_ITERS; ++i) {
            cloudTwilightCur(fbCur.get(), 0.55f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "CloudTw Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / CLOUD_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < CLOUD_ITERS; ++i) {
            cloudTwilightOpt(fbOpt.get(), 0.55f);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / CLOUD_ITERS;
        _results[3] = { "CloudTw Opt", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[2].avgCycles / cyc };
    }
    const size_t cloudDiffs = benchDiffBytes(fbCur.get(), fbOpt.get(), FB_SIZE);

    // 3. _1AwakeningSparkScene 64x32 ambient noise loop
    constexpr int SPARK_ITERS = 300;
    memset(fbCur.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < SPARK_ITERS; ++i) {
            sparkNoiseCur(fbCur.get(), noiseMap.get(), 1, -2);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "SparkBg Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / SPARK_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < SPARK_ITERS; ++i) {
            sparkNoiseRow(fbOpt.get(), noiseMap.get(), 1, -2);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / SPARK_ITERS;
        _results[5] = { "SparkBg Row", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[4].avgCycles / cyc };
    }
    const size_t sparkDiffs = benchDiffBytes(fbCur.get(), fbOpt.get(), FB_SIZE);

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Xform diffs=%lu | Cloud diffs=%lu | Spark diffs=%lu\r\n",
                static_cast<unsigned long>(xformDiffs),
                static_cast<unsigned long>(cloudDiffs),
                static_cast<unsigned long>(sparkDiffs));
}
