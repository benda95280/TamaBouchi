#include "BenchPage25_GaugeAndRleAlts.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/TrigUtils.h"
#include "../../../Helper/CircleLUT.h"
#include "../../../Helper/GeneratedAssets.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <pgmspace.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;
    constexpr int GAUGE_RADIUS = 12;
    constexpr int32_t Q14_ONE = 16384;

    inline void fbPlotSolidR2(uint8_t* buf, int x, int y) {
        if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        const int physX = (SCREEN_WIDTH - 1) - x;
        const int physY = (SCREEN_HEIGHT - 1) - y;
        buf[physX + (physY >> 3) * SCREEN_WIDTH] |= static_cast<uint8_t>(1u << (physY & 7));
    }

    inline void fbHLineSolidR2(uint8_t* buf, int x, int y, int w) {
        if (y < 0 || y >= SCREEN_HEIGHT || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
        if (w <= 0) return;

        const int physY = (SCREEN_HEIGHT - 1) - y;
        const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        uint8_t* p = buf + (physY >> 3) * SCREEN_WIDTH + (SCREEN_WIDTH - x - w);
        for (int i = 0; i < w; ++i) {
            *p++ |= mask;
        }
    }

    inline void fbDrawHLineMode(uint8_t* buf, int x, int y, int w, uint8_t color) {
        if (y < 0 || y >= SCREEN_HEIGHT || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
        if (w <= 0) return;

        const int physY = (SCREEN_HEIGHT - 1) - y;
        const uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        const int baseIdx = (physY >> 3) * SCREEN_WIDTH;

        for (int i = 0; i < w; ++i) {
            const int physX = (SCREEN_WIDTH - 1) - (x + i);
            if (color == 1) buf[physX + baseIdx] |= mask;
            else            buf[physX + baseIdx] &= static_cast<uint8_t>(~mask);
        }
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

    inline size_t fbPopCount(const uint8_t* buf, size_t len) {
        size_t total = 0;
        for (size_t i = 0; i < len; ++i) {
            total += static_cast<size_t>(__builtin_popcount(buf[i]));
        }
        return total;
    }

    // ------------------------------------------------------------------------
    // Part A: Circular Gauge Alternatives
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void gaugeCurrentTrigLine(uint8_t* buf, int cx, int cy, int radius, int value, int maxVal) {
        if (value <= 0) return;
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;
        const float startAngle = -HALF_PI_F;
        const float endAngle = startAngle + (fillRatio * TWO_PI_F);
        const float step = 1.0f / static_cast<float>(radius);

        for (float a = startAngle; a <= endAngle; a += step) {
            const float c = TrigUtils::fastCos(a);
            const float s = TrigUtils::fastSin(a);
            fbBresenhamLineR2(buf,
                              cx + static_cast<int>(c * (radius - 2)),
                              cy + static_cast<int>(s * (radius - 2)),
                              cx + static_cast<int>(c * radius),
                              cy + static_cast<int>(s * radius));
        }
    }

    inline int floorDivPos(int num, int den) {
        return (num >= 0) ? (num / den) : -((-num + den - 1) / den);
    }

    inline int ceilDivPos(int num, int den) {
        return (num >= 0) ? ((num + den - 1) / den) : -((-num) / den);
    }

    inline void emitSpanClipped(uint8_t* buf, int cx, int y, int spanL, int spanR,
                                int dy, bool full, bool gtHalf, int32_t qx, int32_t qy) {
        if (spanL > spanR) return;
        if (full) {
            fbHLineSolidR2(buf, cx + spanL, y, (spanR - spanL) + 1);
            return;
        }

        auto clipHalfPlane2 = [&](int l, int r) {
            if (l > r) return;
            const int32_t rhs = static_cast<int32_t>(dy) * qx;
            if (qy > 0) {
                const int minX = ceilDivPos(rhs, qy);
                if (minX > l) l = minX;
            } else if (qy < 0) {
                const int maxX = floorDivPos(-rhs, -qy);
                if (maxX < r) r = maxX;
            } else {
                if (rhs > 0) return;
            }
            if (l <= r) {
                fbHLineSolidR2(buf, cx + l, y, (r - l) + 1);
            }
        };

        if (!gtHalf) {
            // Sector = (dx >= 0) && halfPlane2(dx, dy)
            const int l = std::max(spanL, 0);
            clipHalfPlane2(l, spanR);
        } else {
            // Sector = (dx >= 0) || (dx < 0 && halfPlane2(dx, dy))
            const int posL = std::max(spanL, 0);
            if (posL <= spanR) {
                fbHLineSolidR2(buf, cx + posL, y, (spanR - posL) + 1);
            }
            const int negR = std::min(spanR, -1);
            clipHalfPlane2(spanL, negR);
        }
    }

    // 5A: CircleLUT annulus horizontal spans + 1-trig Q14 half-plane row clip
    __attribute__((noinline)) void gaugeCircleLutSpans(uint8_t* buf, int cx, int cy, int radius, int value, int maxVal) {
        if (value <= 0 || radius <= 2 || radius > 16) return;
        float fillRatio = static_cast<float>(value) / static_cast<float>(maxVal);
        if (fillRatio > 1.0f) fillRatio = 1.0f;

        const bool full = (fillRatio >= 1.0f);
        const bool gtHalf = (fillRatio > 0.5f);
        int32_t qx = 0;
        int32_t qy = 0;
        if (!full) {
            const float endAngle = -HALF_PI_F + (fillRatio * TWO_PI_F);
            qx = static_cast<int32_t>(TrigUtils::fastCos(endAngle) * static_cast<float>(Q14_ONE));
            qy = static_cast<int32_t>(TrigUtils::fastSin(endAngle) * static_cast<float>(Q14_ONE));
        }

        const int rHole = radius - 3;
        for (int dy = -radius; dy <= radius; ++dy) {
            const int drawY = cy + dy;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) continue;

            const int wOut = CIRCLE_WIDTHS.widths[radius][dy + radius];
            if (abs(dy) > rHole) {
                emitSpanClipped(buf, cx, drawY, -wOut, wOut, dy, full, gtHalf, qx, qy);
            } else {
                const int wHole = CIRCLE_WIDTHS.widths[rHole][dy + rHole];
                emitSpanClipped(buf, cx, drawY, -wOut, -wHole - 1, dy, full, gtHalf, qx, qy);
                emitSpanClipped(buf, cx, drawY, wHole + 1, wOut, dy, full, gtHalf, qx, qy);
            }
        }
    }

    // 5B: U8g2-style Andres circle + integer atan octant arc (layered r-2, r-1, r)
    inline void andresArcSingle(uint8_t* buf, int x0, int y0, int rad, uint8_t start, uint8_t end) {
        const uint8_t full = (start == end) ? 1 : 0;
        const uint8_t inverted = (start > end) ? 1 : 0;
        const uint8_t a_start = inverted ? end : start;
        const uint8_t a_end = inverted ? start : end;

        int x = 0;
        int y = rad;
        int d = rad - 1;

        while (y >= x) {
            int32_t ratio = (x * 255) / y;
            ratio = (ratio * (770195 - (ratio - 255) * (ratio + 941))) / 6137491;

            if (full || (((ratio >= a_start && ratio < a_end) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 + y, y0 - x);
            if (full || ((((ratio + a_end) > 63 && (ratio + a_start) <= 63) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 + x, y0 - y);
            if (full || ((((ratio + 64) >= a_start && (ratio + 64) < a_end) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 - x, y0 - y);
            if (full || ((((ratio + a_end) > 127 && (ratio + a_start) <= 127) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 - y, y0 - x);
            if (full || ((((ratio + 128) >= a_start && (ratio + 128) < a_end) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 - y, y0 + x);
            if (full || ((((ratio + a_end) > 191 && (ratio + a_start) <= 191) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 - x, y0 + y);
            if (full || ((((ratio + 192) >= a_start && (ratio + 192) < a_end) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 + x, y0 + y);
            if (full || ((((ratio + a_end) > 255 && (ratio + a_start) <= 255) ? 1u : 0u) ^ inverted)) fbPlotSolidR2(buf, x0 + y, y0 + x);

            if (d >= 2 * x) {
                d = d - 2 * x - 1;
                ++x;
            } else if (d < 2 * (rad - y)) {
                d = d + 2 * y - 1;
                --y;
            } else {
                d = d + 2 * (y - x - 1);
                --y;
                ++x;
            }
        }
    }

    __attribute__((noinline)) void gaugeU8g2Andres(uint8_t* buf, int cx, int cy, int radius, int value, int maxVal) {
        if (value <= 0) return;
        int fill256 = (value * 256) / maxVal;
        if (fill256 >= 256) fill256 = 256;
        // U8g2 arc angles: 0=3 o'clock, CCW+, 64=12 o'clock; clockwise sweep starts at (64 - fill256) to 64
        const uint8_t endByte = 64u;
        const uint8_t startByte = (fill256 >= 256) ? 64u : static_cast<uint8_t>((64 - fill256) & 255);
        andresArcSingle(buf, cx, cy, radius - 2, startByte, endByte);
        andresArcSingle(buf, cx, cy, radius - 1, startByte, endByte);
        andresArcSingle(buf, cx, cy, radius,     startByte, endByte);
    }

    // ------------------------------------------------------------------------
    // Part B: Wide RLE 2bpp Sprite (Asset_Storm_Strike3 128x45) Alternatives
    // ------------------------------------------------------------------------
    __attribute__((noinline)) void drawRle2bppCurrent(uint8_t* buf, int rX, int rY, const GraphicAssetData& asset) {
        const int frameW = asset.width;
        const int frameH = asset.height;
        const int targetPixels = frameW * frameH;
        const size_t maxSafeBytes = static_cast<size_t>(targetPixels) * 2u;
        const uint8_t* data = asset.bitmap;

        size_t i = 0;
        int drawnPixels = 0;
        int curX = 0;
        int curY = 0;

        while (drawnPixels < targetPixels && i < maxSafeBytes) {
            const uint8_t rleByte = pgm_read_byte(&data[i++]);
            const uint8_t color = rleByte & 0b11;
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

    __attribute__((noinline)) void drawRle2bppWord32(uint8_t* buf, int rX, int rY, const GraphicAssetData& asset) {
        const int frameW = asset.width;
        const int frameH = asset.height;
        const int targetPixels = frameW * frameH;
        const size_t maxSafeBytes = static_cast<size_t>(targetPixels) * 2u;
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
            const uint8_t rleByte = pgm_read_byte(&data[i++]);
            const uint8_t color = rleByte & 0b11;
            uint8_t len = (rleByte >> 2) + 1;
            if (drawnPixels + len > targetPixels) {
                len = static_cast<uint8_t>(targetPixels - drawnPixels);
            }

            if (color <= 1) {
                if (curY != cachedY) {
                    cachedY = curY;
                    const int drawY = rY + curY;
                    yVisible = (drawY >= 0 && drawY < SCREEN_HEIGHT);
                    if (yVisible) {
                        const int physY = (SCREEN_HEIGHT - 1) - drawY;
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
                        uint8_t* p = rowPtr + (SCREEN_WIDTH - xStart - w);
                        int rem = w;
                        if (color == 1) {
                            if (rem >= 8) {
                                while (rem > 0 && (reinterpret_cast<uintptr_t>(p) & 3u)) { *p++ |= mask; --rem; }
                                const uint32_t m32 = static_cast<uint32_t>(mask) * 0x01010101u;
                                auto* p32 = reinterpret_cast<uint32_t*>(p);
                                while (rem >= 4) { *p32++ |= m32; rem -= 4; }
                                p = reinterpret_cast<uint8_t*>(p32);
                            }
                            while (rem-- > 0) *p++ |= mask;
                        } else {
                            if (rem >= 8) {
                                while (rem > 0 && (reinterpret_cast<uintptr_t>(p) & 3u)) { *p++ &= invMask; --rem; }
                                const uint32_t im32 = static_cast<uint32_t>(invMask) * 0x01010101u;
                                auto* p32 = reinterpret_cast<uint32_t*>(p);
                                while (rem >= 4) { *p32++ &= im32; rem -= 4; }
                                p = reinterpret_cast<uint8_t*>(p32);
                            }
                            while (rem-- > 0) *p++ &= invMask;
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

    // Native SSD1306 vertical-page column-packed RLE prototype: [count, maskByte, pxByte] per 8px page strip
    struct VColRun {
        uint8_t count;    // Columns in physical buffer order (1..128)
        uint8_t maskByte; // 0 = transparent skip, 0xFF = overwrite, else RMW mask
        uint8_t pxByte;   // Pixel bits (& maskByte)
    };

    struct EncodedSpriteFormats {
        std::vector<std::vector<VColRun>> pageRuns; // 1 entry per physical page (8 pages for 64px height)
        std::vector<uint8_t> solidXbm;              // Horizontal MSB-first 1bpp plane (color == 1)
        std::vector<uint8_t> clearXbm;              // Horizontal MSB-first 1bpp plane (color == 0)
        size_t totalVColBytes = 0;
        int xbmRowBytes = 0;
        int rX = 0;
        int rY = 0;
        int w = 0;
        int h = 0;
    };

    EncodedSpriteFormats encodeSpriteForAlts(const GraphicAssetData& asset, int rX, int rY) {
        EncodedSpriteFormats out;
        out.rX = rX;
        out.rY = rY;
        out.w = asset.width;
        out.h = asset.height;
        out.xbmRowBytes = (asset.width + 7) >> 3;
        out.solidXbm.assign(static_cast<size_t>(out.xbmRowBytes * asset.height), 0u);
        out.clearXbm.assign(static_cast<size_t>(out.xbmRowBytes * asset.height), 0u);

        // Decode 2bpp pixels into flat buffer using exact drawRle2bpp progression
        std::vector<uint8_t> pixels(static_cast<size_t>(asset.width * asset.height), 2u);
        const int targetPixels = asset.width * asset.height;
        const size_t maxSafeBytes = static_cast<size_t>(targetPixels) * 2u;
        size_t idx = 0;
        int drawn = 0;
        int cx = 0;
        int cy = 0;

        while (drawn < targetPixels && idx < maxSafeBytes) {
            const uint8_t rleByte = pgm_read_byte(&asset.bitmap[idx++]);
            const uint8_t color = rleByte & 0b11;
            uint8_t len = (rleByte >> 2) + 1;
            if (drawn + len > targetPixels) len = static_cast<uint8_t>(targetPixels - drawn);

            if (color <= 1) {
                for (int k = 0; k < len; ++k) {
                    const int px = cx + k;
                    if (px >= 0 && px < asset.width && cy < asset.height) {
                        pixels[static_cast<size_t>(cy * asset.width + px)] = color;
                        const size_t byteIdx = static_cast<size_t>(cy * out.xbmRowBytes + (px >> 3));
                        const uint8_t bitMask = static_cast<uint8_t>(1u << (px & 7)); // XBM LSB-first
                        if (color == 1) out.solidXbm[byteIdx] |= bitMask;
                        else            out.clearXbm[byteIdx] |= bitMask;
                    }
                }
            }

            drawn += len;
            cx += len;
            while (cx >= asset.width) {
                cx -= asset.width;
                cy++;
            }
        }

        // Build vertical-page column-packed RLE per physical display page
        const int numPages = SCREEN_HEIGHT >> 3;
        out.pageRuns.resize(static_cast<size_t>(numPages));
        for (int page = 0; page < numPages; ++page) {
            uint8_t colMask[SCREEN_WIDTH]{};
            uint8_t colPx[SCREEN_WIDTH]{};
            for (int physCol = 0; physCol < SCREEN_WIDTH; ++physCol) {
                const int lx = (SCREEN_WIDTH - 1) - physCol - rX;
                if (lx < 0 || lx >= asset.width) continue;
                uint8_t m = 0;
                uint8_t p = 0;
                for (int bit = 0; bit < 8; ++bit) {
                    const int physY = (page << 3) + bit;
                    const int ly = (SCREEN_HEIGHT - 1) - physY - rY;
                    if (ly < 0 || ly >= asset.height) continue;
                    const uint8_t val = pixels[static_cast<size_t>(ly * asset.width + lx)];
                    if (val <= 1) {
                        m |= static_cast<uint8_t>(1u << bit);
                        if (val == 1) p |= static_cast<uint8_t>(1u << bit);
                    }
                }
                colMask[physCol] = m;
                colPx[physCol] = p;
            }

            auto& runs = out.pageRuns[static_cast<size_t>(page)];
            int c = 0;
            while (c < SCREEN_WIDTH) {
                const uint8_t m = colMask[c];
                const uint8_t p = colPx[c];
                uint8_t cnt = 1;
                while (c + cnt < SCREEN_WIDTH && cnt < 128 &&
                       colMask[c + cnt] == m && colPx[c + cnt] == p) {
                    ++cnt;
                }
                runs.push_back({ cnt, m, p });
                c += cnt;
            }
            out.totalVColBytes += runs.size() * sizeof(VColRun);
        }

        return out;
    }

    __attribute__((noinline)) void blitVerticalColRle(uint8_t* buf, const EncodedSpriteFormats& fmt) {
        const size_t numPages = fmt.pageRuns.size();
        for (size_t page = 0; page < numPages; ++page) {
            uint8_t* dst = buf + page * SCREEN_WIDTH;
            const auto& runs = fmt.pageRuns[page];
            int col = 0;
            for (const auto& run : runs) {
                if (run.maskByte != 0) {
                    if (run.maskByte == 0xFFu) {
                        memset(dst + col, run.pxByte, run.count);
                    } else {
                        const uint8_t inv = static_cast<uint8_t>(~run.maskByte);
                        const uint8_t px = run.pxByte;
                        uint8_t* p = dst + col;
                        for (uint8_t k = 0; k < run.count; ++k) {
                            p[k] = (p[k] & inv) | px;
                        }
                    }
                }
                col += run.count;
            }
        }
    }

    // Horizontal 2-plane XBM-style blitter (scans LSB-first byte masks into SSD1306 R2 buffer)
    __attribute__((noinline)) void blitDualPlaneXbm(uint8_t* buf, const EncodedSpriteFormats& fmt) {
        const int rowBytes = fmt.xbmRowBytes;
        for (int ly = 0; ly < fmt.h; ++ly) {
            const int drawY = fmt.rY + ly;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) continue;
            const int physY = (SCREEN_HEIGHT - 1) - drawY;
            const uint8_t yMask = static_cast<uint8_t>(1u << (physY & 7));
            const uint8_t yInv = static_cast<uint8_t>(~yMask);
            uint8_t* rowPtr = buf + (physY >> 3) * SCREEN_WIDTH;

            const uint8_t* solidRow = &fmt.solidXbm[static_cast<size_t>(ly * rowBytes)];
            const uint8_t* clearRow = &fmt.clearXbm[static_cast<size_t>(ly * rowBytes)];

            for (int bx = 0; bx < rowBytes; ++bx) {
                uint8_t sByte = solidRow[bx];
                uint8_t cByte = clearRow[bx];
                if ((sByte | cByte) == 0) continue;

                const int baseX = fmt.rX + (bx << 3);
                for (int bit = 0; bit < 8; ++bit) {
                    const int drawX = baseX + bit;
                    if (drawX >= 0 && drawX < SCREEN_WIDTH) {
                        uint8_t& dst = rowPtr[(SCREEN_WIDTH - 1) - drawX];
                        if (sByte & 1u)      dst |= yMask;
                        else if (cByte & 1u) dst &= yInv;
                    }
                    sByte >>= 1;
                    cByte >>= 1;
                }
            }
        }
    }
}

void BenchPage25_GaugeAndRleAlts::run(const BenchmarkTestData&) {
    auto fbBase   = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbLut    = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbAndres = std::make_unique<uint8_t[]>(FB_SIZE);
    if (!fbBase || !fbLut || !fbAndres) return;

    // ------------------------------------------------------------------------
    // Part A: Circular Gauge Alternatives (100%, 85% > 0.5, 35% <= 0.5)
    // ------------------------------------------------------------------------
    constexpr int GAUGE_ITERS = 250;
    memset(fbBase.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            gaugeCurrentTrigLine(fbBase.get(), 24, 28, GAUGE_RADIUS, 100, 100);
            gaugeCurrentTrigLine(fbBase.get(), 64, 28, GAUGE_RADIUS, 85, 100);
            gaugeCurrentTrigLine(fbBase.get(), 104, 28, GAUGE_RADIUS, 35, 100);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Gauge TrgLn", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / GAUGE_ITERS, 1.0f };
    }

    memset(fbLut.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            gaugeCircleLutSpans(fbLut.get(), 24, 28, GAUGE_RADIUS, 100, 100);
            gaugeCircleLutSpans(fbLut.get(), 64, 28, GAUGE_RADIUS, 85, 100);
            gaugeCircleLutSpans(fbLut.get(), 104, 28, GAUGE_RADIUS, 35, 100);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / GAUGE_ITERS;
        _results[1] = { "Gauge LUT", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[0].avgCycles / cyc };
    }

    memset(fbAndres.get(), 0, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < GAUGE_ITERS; ++i) {
            gaugeU8g2Andres(fbAndres.get(), 24, 28, GAUGE_RADIUS, 100, 100);
            gaugeU8g2Andres(fbAndres.get(), 64, 28, GAUGE_RADIUS, 85, 100);
            gaugeU8g2Andres(fbAndres.get(), 104, 28, GAUGE_RADIUS, 35, 100);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / GAUGE_ITERS;
        _results[2] = { "Gauge Andrs", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[0].avgCycles / cyc };
    }

    const size_t pxTrg = fbPopCount(fbBase.get(), FB_SIZE);
    const size_t pxLut = fbPopCount(fbLut.get(), FB_SIZE);
    const size_t pxAnd = fbPopCount(fbAndres.get(), FB_SIZE);

    // ------------------------------------------------------------------------
    // Part B: Wide RLE 2bpp Blitting (Asset_Storm_Strike3 128x45 frame 0)
    // ------------------------------------------------------------------------
    constexpr int RLE_ITERS = 250;
    const EncodedSpriteFormats encoded = encodeSpriteForAlts(Asset_Storm_Strike3, 0, 10);

    // Seed background with deterministic stripe pattern to prove transparent pixels stay intact
    auto seedBg = [](uint8_t* dst) {
        for (int i = 0; i < FB_SIZE; ++i) {
            dst[i] = static_cast<uint8_t>((i & 1) ? 0xAAu : 0x55u);
        }
    };

    seedBg(fbBase.get());
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RLE_ITERS; ++i) {
            drawRle2bppCurrent(fbBase.get(), 0, 10, Asset_Storm_Strike3);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "Rle128 Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / RLE_ITERS, 1.0f };
    }

    seedBg(fbLut.get());
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RLE_ITERS; ++i) {
            drawRle2bppWord32(fbLut.get(), 0, 10, Asset_Storm_Strike3);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / RLE_ITERS;
        _results[4] = { "Rle128 W32", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[3].avgCycles / cyc };
    }
    const size_t w32Diffs = benchDiffBytes(fbBase.get(), fbLut.get(), FB_SIZE);

    seedBg(fbAndres.get());
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RLE_ITERS; ++i) {
            blitVerticalColRle(fbAndres.get(), encoded);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / RLE_ITERS;
        _results[5] = { "RleVCol 8px", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[3].avgCycles / cyc };
    }
    const size_t vcolDiffs = benchDiffBytes(fbBase.get(), fbAndres.get(), FB_SIZE);

    seedBg(fbAndres.get());
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < RLE_ITERS; ++i) {
            blitDualPlaneXbm(fbAndres.get(), encoded);
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / RLE_ITERS;
        _results[6] = { "Xbm2Plane", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[3].avgCycles / cyc };
    }
    const size_t xbmDiffs = benchDiffBytes(fbBase.get(), fbAndres.get(), FB_SIZE);

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] GaugePx Trg=%lu LUT=%lu And=%lu | RLE128 diffs W32=%lu VCol=%lu XBM=%lu | VColB=%lu XbmB=%lu\r\n",
                static_cast<unsigned long>(pxTrg),
                static_cast<unsigned long>(pxLut),
                static_cast<unsigned long>(pxAnd),
                static_cast<unsigned long>(w32Diffs),
                static_cast<unsigned long>(vcolDiffs),
                static_cast<unsigned long>(xbmDiffs),
                static_cast<unsigned long>(encoded.totalVColBytes),
                static_cast<unsigned long>(encoded.solidXbm.size() + encoded.clearXbm.size()));
}
