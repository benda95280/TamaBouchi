#include "BenchPage21_GeometryAndGauges.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/FixedPoint.h"
#include "../../../Helper/GeneratedAssets.h"
#include "../../../Helper/AssetDrawer.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;

    __attribute__((noinline)) uint32_t gearCurrent24Trig(int cx, int cy, int r, float angle) {
        uint32_t sum = 0;
        for (int i = 0; i < 6; ++i) {
            float a = angle + (static_cast<float>(i) * (PI_F / 3.0f));
            int x1 = cx + static_cast<int>(TrigUtils::fastCos(a) * r);
            int y1 = cy + static_cast<int>(TrigUtils::fastSin(a) * r);
            int x2 = cx + static_cast<int>(TrigUtils::fastCos(a) * (r + 2));
            int y2 = cy + static_cast<int>(TrigUtils::fastSin(a) * (r + 2));
            sum += static_cast<uint32_t>(x1 + y1 + x2 + y2);
        }
        return sum;
    }

    __attribute__((noinline)) uint32_t gearRotStepOpt(int cx, int cy, int r, float angle) {
        constexpr float COS60 = 0.5f;
        constexpr float SIN60 = 0.86602540f;
        float c = TrigUtils::fastCos(angle);
        float s = TrigUtils::fastSin(angle);
        float rf = static_cast<float>(r);
        float r2f = static_cast<float>(r + 2);
        uint32_t sum = 0;
        for (int i = 0; i < 6; ++i) {
            int x1 = cx + static_cast<int>(c * rf);
            int y1 = cy + static_cast<int>(s * rf);
            int x2 = cx + static_cast<int>(c * r2f);
            int y2 = cy + static_cast<int>(s * r2f);
            sum += static_cast<uint32_t>(x1 + y1 + x2 + y2);
            float nc = c * COS60 - s * SIN60;
            float ns = s * COS60 + c * SIN60;
            c = nc;
            s = ns;
        }
        return sum;
    }

    __attribute__((noinline)) uint32_t gaugeCurrentTrig(int cx, int cy, int radius, int value, int maxVal) {
        uint32_t sum = 0;
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;
        float startAngle = -PI_F * 0.5f;
        float endAngle = startAngle + fillRatio * TWO_PI_F;
        float step = 1.0f / static_cast<float>(radius);
        for (float a = startAngle; a <= endAngle; a += step) {
            float c = TrigUtils::fastCos(a);
            float s = TrigUtils::fastSin(a);
            sum += static_cast<uint32_t>(
                (cx + static_cast<int>(c * (radius - 2))) +
                (cy + static_cast<int>(s * (radius - 2))) +
                (cx + static_cast<int>(c * radius)) +
                (cy + static_cast<int>(s * radius)));
        }
        return sum;
    }

    __attribute__((noinline)) uint32_t gaugeRotMatrixOpt(int cx, int cy, int radius, int value, int maxVal) {
        uint32_t sum = 0;
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;
        float totalAngle = fillRatio * TWO_PI_F;
        float step = 1.0f / static_cast<float>(radius);
        int steps = static_cast<int>(totalAngle / step) + 1;
        // Recurrence starting at startAngle = -PI/2 -> (c=0, s=-1)
        float dc = TrigUtils::fastCos(step);
        float ds = TrigUtils::fastSin(step);
        float c = 0.0f;
        float s = -1.0f;
        float rIn = static_cast<float>(radius - 2);
        float rOut = static_cast<float>(radius);
        for (int i = 0; i < steps; ++i) {
            sum += static_cast<uint32_t>(
                (cx + static_cast<int>(c * rIn)) +
                (cy + static_cast<int>(s * rIn)) +
                (cx + static_cast<int>(c * rOut)) +
                (cy + static_cast<int>(s * rOut)));
            float nc = c * dc - s * ds;
            float ns = s * dc + c * ds;
            c = nc;
            s = ns;
        }
        return sum;
    }

    inline void fbSet2bppPixelR2(uint8_t* buf, int screenX, int screenY, uint8_t color) {
        int physX = SCREEN_WIDTH - 1 - screenX;
        int physY = SCREEN_HEIGHT - 1 - screenY;
        int idx = physX + (physY >> 3) * SCREEN_WIDTH;
        uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        if (color != 0) buf[idx] |= mask;
        else            buf[idx] &= static_cast<uint8_t>(~mask);
    }

    __attribute__((noinline)) void xformCurrentSim(uint8_t* buf, const GraphicAssetData& asset,
                                                   int posX, int posY, float scale, float angleDeg,
                                                   uint8_t* decodeBuf) {
        float rads = angleDeg * (PI_F / 180.0f);
        float cosA = TrigUtils::fastCos(rads);
        float sinA = TrigUtils::fastSin(rads);
        float invScale = 1.0f / scale;
        float dSrcX_dDstX = cosA * invScale;
        float dSrcY_dDstX = -sinA * invScale;
        float dSrcX_dDstY = sinA * invScale;
        float dSrcY_dDstY = cosA * invScale;
        int32_t stepXx = FLOAT_TO_FP(dSrcX_dDstX);
        int32_t stepYx = FLOAT_TO_FP(dSrcY_dDstX);

        float cx = asset.width * 0.5f;
        float cy = asset.height * 0.5f;
        int scaledW = static_cast<int>(asset.width * scale * 1.5f);
        int scaledH = static_cast<int>(asset.height * scale * 1.5f);
        int destStartX = posX - scaledW / 2;
        int destStartY = posY - scaledH / 2;

        AssetDrawer::decodeRleFrame(asset, std::span<uint8_t>(decodeBuf, asset.width * asset.height), 0);

        for (int dy = 0; dy < scaledH; ++dy) {
            int screenY = destStartY + dy;
            if (screenY < 0 || screenY >= SCREEN_HEIGHT) continue;
            float relY = dy - (scaledH * 0.5f);
            float startRelX = -(scaledW * 0.5f);
            int32_t srcX_fp = FLOAT_TO_FP(startRelX * dSrcX_dDstX + relY * dSrcX_dDstY + cx);
            int32_t srcY_fp = FLOAT_TO_FP(startRelX * dSrcY_dDstX + relY * dSrcY_dDstY + cy);
            for (int dx = 0; dx < scaledW; ++dx) {
                int screenX = destStartX + dx;
                if (screenX >= 0 && screenX < SCREEN_WIDTH) {
                    int px = FP_TO_INT(srcX_fp);
                    int py = FP_TO_INT(srcY_fp);
                    if (px >= 0 && px < asset.width && py >= 0 && py < asset.height) {
                        uint8_t val = decodeBuf[py * asset.width + px];
                        if (val != 0xFFu) {
                            fbSet2bppPixelR2(buf, screenX, screenY, val);
                        }
                    }
                }
                srcX_fp += stepXx;
                srcY_fp += stepYx;
            }
        }
    }

    __attribute__((noinline)) void xformTightScaleOpt(uint8_t* buf, const GraphicAssetData& asset,
                                                      int posX, int posY, float scale, uint8_t* decodeBuf) {
        // Angle == 0: 1.0x bounding box, pre-clipped loops, direct row pointer
        int scaledW = static_cast<int>(asset.width * scale);
        int scaledH = static_cast<int>(asset.height * scale);
        int destStartX = posX - scaledW / 2;
        int destStartY = posY - scaledH / 2;

        int32_t stepXx = FLOAT_TO_FP(1.0f / scale);
        int32_t srcXStart = FLOAT_TO_FP((-(scaledW * 0.5f)) / scale + (asset.width * 0.5f));
        int32_t srcY = FLOAT_TO_FP((-(scaledH * 0.5f)) / scale + (asset.height * 0.5f));

        int dyBegin = std::max(0, -destStartY);
        int dyEnd = std::min(scaledH, SCREEN_HEIGHT - destStartY);
        int dxBegin = std::max(0, -destStartX);
        int dxEnd = std::min(scaledW, SCREEN_WIDTH - destStartX);
        srcY += dyBegin * stepXx;
        srcXStart += dxBegin * stepXx;

        AssetDrawer::decodeRleFrame(asset, std::span<uint8_t>(decodeBuf, asset.width * asset.height), 0);

        for (int dy = dyBegin; dy < dyEnd; ++dy) {
            int py = FP_TO_INT(srcY);
            if (py >= 0 && py < asset.height) {
                int screenY = destStartY + dy;
                int physY = SCREEN_HEIGHT - 1 - screenY;
                uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
                uint8_t invMask = static_cast<uint8_t>(~mask);
                uint8_t* rowBase = buf + (physY >> 3) * SCREEN_WIDTH;
                const uint8_t* srcRow = decodeBuf + py * asset.width;

                int32_t srcX_fp = srcXStart;
                uint8_t* pOut = rowBase + (SCREEN_WIDTH - 1 - (destStartX + dxBegin));
                for (int dx = dxBegin; dx < dxEnd; ++dx) {
                    int px = FP_TO_INT(srcX_fp);
                    if (px >= 0 && px < asset.width) {
                        uint8_t val = srcRow[px];
                        if (val != 0xFFu) {
                            if (val != 0) *pOut |= mask;
                            else          *pOut &= invMask;
                        }
                    }
                    srcX_fp += stepXx;
                    --pOut;
                }
            }
            srcY += stepXx;
        }
    }
}

void BenchPage21_GeometryAndGauges::run(const BenchmarkTestData& data) {
    // 1. StatsScene rotating gear
    constexpr int GEAR_ITERS = 2000;
    uint32_t gearSumA = 0, gearSumB = 0;
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GEAR_ITERS; ++i) {
            sink += gearCurrent24Trig(20, 32, 8, data.testAngles[i & 255]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        gearSumA = sink;
        _results[0] = { "Gear 24Trig", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / GEAR_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GEAR_ITERS; ++i) {
            sink += gearRotStepOpt(20, 32, 8, data.testAngles[i & 255]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        gearSumB = sink;
        float optCyc = static_cast<float>(diff) / GEAR_ITERS;
        _results[1] = { "Gear RotStep", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }

    // 2. StatsScene circular gauge (r=14, 75%)
    constexpr int GAUGE_ITERS = 400;
    uint32_t gaugeSumA = 0, gaugeSumB = 0;
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            sink += gaugeCurrentTrig(64, 32, 14, 75, 100);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        gaugeSumA = sink;
        _results[2] = { "Gauge Trig", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / GAUGE_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            sink += gaugeRotMatrixOpt(64, 32, 14, 75, 100);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        gaugeSumB = sink;
        float optCyc = static_cast<float>(diff) / GAUGE_ITERS;
        _results[3] = { "Gauge RotMat", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }

    // 3. Animator::drawTransformedBitmap (32x32 Asset_Oeuf_Static at scale=1.25, angle=0)
    auto fbBase = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbOpt  = std::make_unique<uint8_t[]>(FB_SIZE);
    auto decodeBuf = std::make_unique<uint8_t[]>(32 * 32);
    size_t xformDiffs = 0;
    if (fbBase && fbOpt && decodeBuf) {
        constexpr int XFORM_ITERS = 60;
        memset(fbBase.get(), 0, FB_SIZE);
        {
            int64_t startUs = esp_timer_get_time();
            uint32_t startCycles = esp_cpu_get_cycle_count();
            for (int i = 0; i < XFORM_ITERS; ++i) {
                xformCurrentSim(fbBase.get(), Asset_Oeuf_Static, 64, 32, 1.25f, 0.0f, decodeBuf.get());
            }
            uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
            _results[4] = { "Xform 1.5xPx", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                            static_cast<float>(diff) / XFORM_ITERS, 1.0f };
        }
        memset(fbOpt.get(), 0, FB_SIZE);
        {
            int64_t startUs = esp_timer_get_time();
            uint32_t startCycles = esp_cpu_get_cycle_count();
            for (int i = 0; i < XFORM_ITERS; ++i) {
                xformTightScaleOpt(fbOpt.get(), Asset_Oeuf_Static, 64, 32, 1.25f, decodeBuf.get());
            }
            uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
            float optCyc = static_cast<float>(diff) / XFORM_ITERS;
            _results[5] = { "Xform Tight", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                            optCyc, _results[4].avgCycles / optCyc };
        }
        xformDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] GearSumDiff=%ld | GaugeSumDiff=%ld | Xform byteDiffs=%lu\r\n",
                static_cast<long>(static_cast<int32_t>(gearSumA) - static_cast<int32_t>(gearSumB)),
                static_cast<long>(static_cast<int32_t>(gaugeSumA) - static_cast<int32_t>(gaugeSumB)),
                static_cast<unsigned long>(xformDiffs));
}
