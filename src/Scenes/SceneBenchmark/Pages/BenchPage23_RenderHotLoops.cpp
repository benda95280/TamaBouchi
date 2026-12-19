#include "BenchPage23_RenderHotLoops.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/GeneratedAssets.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <pgmspace.h>
#include <algorithm>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;

    // ------------------------------------------------------------------------
    // 1. FastDraw::drawBox2x2 baseline vs direct 2-column vertical-pair write
    // ------------------------------------------------------------------------
    inline void fbDrawPixelSolidR2(uint8_t* buf, int x, int y) {
        if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        int physX = SCREEN_WIDTH - 1 - x;
        int physY = SCREEN_HEIGHT - 1 - y;
        buf[physX + (physY >> 3) * SCREEN_WIDTH] |= static_cast<uint8_t>(1u << (physY & 7));
    }

    __attribute__((noinline)) void box2x2FourPixels(uint8_t* buf, int x, int y) {
        fbDrawPixelSolidR2(buf, x, y);
        fbDrawPixelSolidR2(buf, x + 1, y);
        fbDrawPixelSolidR2(buf, x, y + 1);
        fbDrawPixelSolidR2(buf, x + 1, y + 1);
    }

    __attribute__((noinline)) void box2x2DirectSolid(uint8_t* buf, int x, int y) {
        if (x < -1 || x >= SCREEN_WIDTH || y < -1 || y >= SCREEN_HEIGHT) return;

        // Interior fast path (non-edge clipped 2x2 block)
        if (x >= 0 && x + 1 < SCREEN_WIDTH && y >= 0 && y + 1 < SCREEN_HEIGHT) {
            int physX = SCREEN_WIDTH - 1 - x;
            int physY0 = SCREEN_HEIGHT - 1 - y;
            int bit0 = physY0 & 7;
            if (bit0 != 0) {
                int idx = physX + (physY0 >> 3) * SCREEN_WIDTH;
                uint8_t pairMask = static_cast<uint8_t>(0x03u << (bit0 - 1));
                buf[idx] |= pairMask;
                buf[idx - 1] |= pairMask;
            } else {
                // Straddles OLED page boundary: (physY0 % 8 == 0) -> bit 0 of page, bit 7 of (page - 1)
                int page = physY0 >> 3;
                int idxBot = physX + page * SCREEN_WIDTH;
                int idxTop = idxBot - SCREEN_WIDTH;
                buf[idxBot] |= 0x01u;
                buf[idxBot - 1] |= 0x01u;
                buf[idxTop] |= 0x80u;
                buf[idxTop - 1] |= 0x80u;
            }
            return;
        }

        fbDrawPixelSolidR2(buf, x, y);
        fbDrawPixelSolidR2(buf, x + 1, y);
        fbDrawPixelSolidR2(buf, x, y + 1);
        fbDrawPixelSolidR2(buf, x + 1, y + 1);
    }

    // ------------------------------------------------------------------------
    // 2. FastDraw::applyPageFlip3D inner blit baseline vs hoisted borders + ptrs
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void applyFlip3DCurrent(uint8_t* livePtr, const uint8_t* srcPtr, float angle) {
        memset(livePtr, 0, FB_SIZE);

        int srcY_map[SCREEN_HEIGHT];
        int widths_map[SCREEN_HEIGHT];
        for (int i = 0; i < SCREEN_HEIGHT; ++i) { srcY_map[i] = -1; widths_map[i] = 0; }

        float cosTheta = TrigUtils::fastCos(angle);
        float sinTheta = TrigUtils::fastSin(angle);
        int maxY = 0;

        for (int y = 0; y < SCREEN_HEIGHT; ++y) {
            float y_rot = y * cosTheta;
            float z_rot = y * sinTheta;
            float scale = PAGE_FLIP_PERSPECTIVE_Z / (PAGE_FLIP_PERSPECTIVE_Z + z_rot);
            int yp = static_cast<int>(y_rot * scale);
            if (yp >= 0 && yp < SCREEN_HEIGHT) {
                srcY_map[yp] = y;
                widths_map[yp] = static_cast<int>(SCREEN_WIDTH * scale);
                if (yp > maxY) maxY = yp;
            }
        }

        int last_src = 0;
        int last_w = SCREEN_WIDTH;
        for (int yp = 0; yp <= maxY; ++yp) {
            if (srcY_map[yp] == -1) {
                srcY_map[yp] = last_src;
                widths_map[yp] = last_w;
            } else {
                last_src = srcY_map[yp];
                last_w = widths_map[yp];
            }
        }

        for (int yp = 0; yp <= maxY; ++yp) {
            int sy = srcY_map[yp];
            int w = widths_map[yp];
            if (w <= 0) continue;

            int x_off = (SCREEN_WIDTH / 2) - (w / 2);
            int step_fp = (SCREEN_WIDTH << 16) / w;
            int sx_fp = 0;

            int start_xp = std::max(0, x_off);
            int end_xp = std::min(static_cast<int>(SCREEN_WIDTH), x_off + w);
            if (x_off < 0) sx_fp += step_fp * (-x_off);

            int dPhysY = 63 - yp;
            int dBase = (dPhysY >> 3) * SCREEN_WIDTH;
            uint8_t dMask = static_cast<uint8_t>(1u << (dPhysY & 7));

            int sPhysY = 63 - sy;
            int sBase = (sPhysY >> 3) * SCREEN_WIDTH;
            uint8_t sMask = static_cast<uint8_t>(1u << (sPhysY & 7));

            for (int xp = start_xp; xp < end_xp; ++xp) {
                int sx = sx_fp >> 16;
                if (sx >= SCREEN_WIDTH) sx = SCREEN_WIDTH - 1;

                int sPhysX = 127 - sx;
                int dPhysX = 127 - xp;
                bool isBorder = (yp == 0 || yp == maxY || xp == x_off || xp == x_off + w - 1);
                bool srcPixelOn = (srcPtr[sBase + sPhysX] & sMask) != 0;
                if (isBorder || srcPixelOn) {
                    livePtr[dBase + dPhysX] |= dMask;
                }
                sx_fp += step_fp;
            }
        }
    }

    __attribute__((noinline)) void applyFlip3DOpt(uint8_t* livePtr, const uint8_t* srcPtr, float angle) {
        memset(livePtr, 0, FB_SIZE);

        int srcY_map[SCREEN_HEIGHT];
        int widths_map[SCREEN_HEIGHT];
        for (int i = 0; i < SCREEN_HEIGHT; ++i) { srcY_map[i] = -1; widths_map[i] = 0; }

        float cosTheta = TrigUtils::fastCos(angle);
        float sinTheta = TrigUtils::fastSin(angle);
        int maxY = 0;

        for (int y = 0; y < SCREEN_HEIGHT; ++y) {
            float y_rot = y * cosTheta;
            float z_rot = y * sinTheta;
            float scale = PAGE_FLIP_PERSPECTIVE_Z / (PAGE_FLIP_PERSPECTIVE_Z + z_rot);
            int yp = static_cast<int>(y_rot * scale);
            if (yp >= 0 && yp < SCREEN_HEIGHT) {
                srcY_map[yp] = y;
                widths_map[yp] = static_cast<int>(SCREEN_WIDTH * scale);
                if (yp > maxY) maxY = yp;
            }
        }

        int last_src = 0;
        int last_w = SCREEN_WIDTH;
        for (int yp = 0; yp <= maxY; ++yp) {
            if (srcY_map[yp] == -1) {
                srcY_map[yp] = last_src;
                widths_map[yp] = last_w;
            } else {
                last_src = srcY_map[yp];
                last_w = widths_map[yp];
            }
        }

        for (int yp = 0; yp <= maxY; ++yp) {
            int w = widths_map[yp];
            if (w <= 0) continue;

            int x_off = (SCREEN_WIDTH / 2) - (w / 2);
            int start_xp = std::max(0, x_off);
            int end_xp = std::min(static_cast<int>(SCREEN_WIDTH), x_off + w);
            if (start_xp >= end_xp) continue;

            int dPhysY = 63 - yp;
            uint8_t dMask = static_cast<uint8_t>(1u << (dPhysY & 7));
            uint8_t* dstRow = livePtr + (dPhysY >> 3) * SCREEN_WIDTH;

            if (yp == 0 || yp == maxY) {
                uint8_t* p = dstRow + (127 - start_xp);
                for (int xp = start_xp; xp < end_xp; ++xp) {
                    *p-- |= dMask;
                }
                continue;
            }

            // Left / right border edges hoisted outside inner loop
            int rightEdge = x_off + w - 1;
            if (x_off >= 0 && x_off < SCREEN_WIDTH)     dstRow[127 - x_off] |= dMask;
            if (rightEdge >= 0 && rightEdge < SCREEN_WIDTH) dstRow[127 - rightEdge] |= dMask;

            int intStart = std::max(start_xp, x_off + 1);
            int intEnd   = std::min(end_xp, rightEdge);
            if (intStart >= intEnd) continue;

            int sy = srcY_map[yp];
            int step_fp = (SCREEN_WIDTH << 16) / w;
            int sx_fp = (intStart - x_off) * step_fp;

            int sPhysY = 63 - sy;
            uint8_t sMask = static_cast<uint8_t>(1u << (sPhysY & 7));
            const uint8_t* srcRow = srcPtr + (sPhysY >> 3) * SCREEN_WIDTH + 127;
            uint8_t* pDst = dstRow + (127 - intStart);

            for (int xp = intStart; xp < intEnd; ++xp) {
                int sx = sx_fp >> 16;
                if (sx >= SCREEN_WIDTH) sx = SCREEN_WIDTH - 1;
                if (srcRow[-sx] & sMask) {
                    *pDst |= dMask;
                }
                --pDst;
                sx_fp += step_fp;
            }
        }
    }

    // ------------------------------------------------------------------------
    // 3. AssetDrawer::drawRle2bpp baseline (drawHLine per run) vs row-cached
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void fbDrawHLineMode(uint8_t* buf, int x, int y, int w, uint8_t color) {
        if (y < 0 || y >= SCREEN_HEIGHT || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
        if (w <= 0) return;

        int physY = SCREEN_HEIGHT - 1 - y;
        uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        int baseIdx = (physY >> 3) * SCREEN_WIDTH;

        for (int i = 0; i < w; ++i) {
            int physX = SCREEN_WIDTH - 1 - (x + i);
            if (color == 1) buf[physX + baseIdx] |= mask;
            else            buf[physX + baseIdx] &= static_cast<uint8_t>(~mask);
        }
    }

    __attribute__((noinline)) void drawRle2bppCurrent(uint8_t* buf, int rX, int rY, const GraphicAssetData& asset) {
        int frameW = asset.width;
        int frameH = asset.height;
        int targetPixels = frameW * frameH;
        size_t maxSafeBytes = static_cast<size_t>(targetPixels) * 2u;
        const uint8_t* data = asset.bitmap;

        size_t i = 0;
        int drawnPixels = 0;
        int curX = 0;
        int curY = 0;

        while (drawnPixels < targetPixels && i < maxSafeBytes) {
            uint8_t rleByte = pgm_read_byte(&data[i++]);
            uint8_t color = rleByte & 0b11;
            uint8_t len = (rleByte >> 2) + 1;
            if (drawnPixels + len > targetPixels) {
                len = static_cast<uint8_t>(targetPixels - drawnPixels);
            }
            if (color != 2 && color != 3) {
                fbDrawHLineMode(buf, rX + curX, rY + curY, len, color);
            }
            drawnPixels += len;
            curX += len;
            while (curX >= frameW) {
                curX -= frameW;
                curY++;
            }
        }
    }

    __attribute__((noinline)) void drawRle2bppRowCached(uint8_t* buf, int rX, int rY, const GraphicAssetData& asset) {
        int frameW = asset.width;
        int frameH = asset.height;
        int targetPixels = frameW * frameH;
        size_t maxSafeBytes = static_cast<size_t>(targetPixels) * 2u;
        const uint8_t* data = asset.bitmap;

        size_t i = 0;
        int drawnPixels = 0;
        int curX = 0;
        int curY = 0;

        int cachedY = -1;
        bool yVisible = false;
        uint8_t mask = 0;
        uint8_t invMask = 0xFFu;
        uint8_t* rowPtr = nullptr;

        while (drawnPixels < targetPixels && i < maxSafeBytes) {
            uint8_t rleByte = pgm_read_byte(&data[i++]);
            uint8_t color = rleByte & 0b11;
            uint8_t len = (rleByte >> 2) + 1;
            if (drawnPixels + len > targetPixels) {
                len = static_cast<uint8_t>(targetPixels - drawnPixels);
            }

            if (color <= 1) {
                if (curY != cachedY) {
                    cachedY = curY;
                    int drawY = rY + curY;
                    yVisible = (drawY >= 0 && drawY < SCREEN_HEIGHT);
                    if (yVisible) {
                        int physY = SCREEN_HEIGHT - 1 - drawY;
                        mask = static_cast<uint8_t>(1u << (physY & 7));
                        invMask = static_cast<uint8_t>(~mask);
                        rowPtr = buf + (physY >> 3) * SCREEN_WIDTH;
                    }
                }
                if (yVisible) {
                    int xStart = rX + curX;
                    int w = len;
                    if (xStart < 0) { w += xStart; xStart = 0; }
                    if (xStart + w > SCREEN_WIDTH) w = SCREEN_WIDTH - xStart;
                    if (w > 0) {
                        uint8_t* p = rowPtr + (SCREEN_WIDTH - 1 - xStart);
                        if (color == 1) {
                            for (int k = 0; k < w; ++k) *p-- |= mask;
                        } else {
                            for (int k = 0; k < w; ++k) *p-- &= invMask;
                        }
                    }
                }
            }

            drawnPixels += len;
            curX += len;
            while (curX >= frameW) {
                curX -= frameW;
                curY++;
            }
        }
    }
}

void BenchPage23_RenderHotLoops::run(const BenchmarkTestData& data) {
    auto fbBase = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbOpt  = std::make_unique<uint8_t[]>(FB_SIZE);
    if (!fbBase || !fbOpt) return;

    // 1. Box2x2 (160 positions across all Y mod 8 & boundary edges x 60 sweeps)
    constexpr int BOX_SWEEPS = 60;
    constexpr int BOX_PTS = 160;
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < BOX_SWEEPS; ++it) {
            for (int p = 0; p < BOX_PTS; ++p) {
                int bx = ((p * 11) % (SCREEN_WIDTH + 2)) - 1;
                int by = ((p * 5) % (SCREEN_HEIGHT + 2)) - 1;
                box2x2FourPixels(fbBase.get(), bx, by);
            }
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Box2x2 4Px", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BOX_SWEEPS * BOX_PTS), 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < BOX_SWEEPS; ++it) {
            for (int p = 0; p < BOX_PTS; ++p) {
                int bx = ((p * 11) % (SCREEN_WIDTH + 2)) - 1;
                int by = ((p * 5) % (SCREEN_HEIGHT + 2)) - 1;
                box2x2DirectSolid(fbOpt.get(), bx, by);
            }
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / (BOX_SWEEPS * BOX_PTS);
        _results[1] = { "Box2x2 Dir", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }
    size_t boxDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    // 2. applyPageFlip3D inner blit across flip angles
    constexpr int FLIP_ITERS = 48;
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FLIP_ITERS; ++i) {
            float angle = 0.1f + (static_cast<float>(i & 15) * (1.3f / 15.0f));
            applyFlip3DCurrent(fbBase.get(), data.curBuffer.data(), angle);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Flip3D Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FLIP_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FLIP_ITERS; ++i) {
            float angle = 0.1f + (static_cast<float>(i & 15) * (1.3f / 15.0f));
            applyFlip3DOpt(fbOpt.get(), data.curBuffer.data(), angle);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / FLIP_ITERS;
        _results[3] = { "Flip3D Opt", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }
    size_t flipDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    // 3. AssetDrawer::drawRle2bpp (Asset_Oeuf_Static 32x32)
    constexpr int RLE_ITERS = 150;
    memset(fbBase.get(), 0x55, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RLE_ITERS; ++i) {
            drawRle2bppCurrent(fbBase.get(), 48, 16, Asset_Oeuf_Static);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Rle2b Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / RLE_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0x55, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RLE_ITERS; ++i) {
            drawRle2bppRowCached(fbOpt.get(), 48, 16, Asset_Oeuf_Static);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / RLE_ITERS;
        _results[5] = { "Rle2b Row", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[4].avgCycles / optCyc };
    }
    size_t rleDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Box2x2 diffs=%lu | Flip3D diffs=%lu | Rle2bpp diffs=%lu | hashes=0x%08lX/0x%08lX\r\n",
                static_cast<unsigned long>(boxDiffs),
                static_cast<unsigned long>(flipDiffs),
                static_cast<unsigned long>(rleDiffs),
                static_cast<unsigned long>(benchHashBytes(fbBase.get(), FB_SIZE)),
                static_cast<unsigned long>(benchHashBytes(fbOpt.get(), FB_SIZE)));
}
