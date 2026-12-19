#include "BenchPage17_PixelBlit.h"
#include "../../../GlobalMappings.h"
#include "../../../Helper/GeneratedAssets.h"
#include "../../../Helper/AssetDrawer.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <pgmspace.h>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;

    inline void fbDrawPixelR2(uint8_t* buf, int x, int y, uint8_t mode) {
        if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
        int physX = SCREEN_WIDTH - 1 - x;
        int physY = SCREEN_HEIGHT - 1 - y;
        int idx = physX + (physY >> 3) * SCREEN_WIDTH;
        uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        if (mode == 1)      buf[idx] |= mask;
        else if (mode == 0) buf[idx] &= static_cast<uint8_t>(~mask);
        else                buf[idx] ^= mask;
    }

    __attribute__((noinline)) void drawHLineCurrent(uint8_t* buf, int x, int y, int w) {
        if (y < 0 || y >= SCREEN_HEIGHT || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
        if (w <= 0) return;
        int physY = SCREEN_HEIGHT - 1 - y;
        uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        int baseIdx = (physY >> 3) * SCREEN_WIDTH;
        for (int i = 0; i < w; ++i) {
            int physX = SCREEN_WIDTH - 1 - (x + i);
            buf[physX + baseIdx] |= mask;
        }
    }

    __attribute__((noinline)) void drawHLineFast(uint8_t* buf, int x, int y, int w) {
        if (y < 0 || y >= SCREEN_HEIGHT || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
        if (w <= 0) return;
        int physY = SCREEN_HEIGHT - 1 - y;
        uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
        uint8_t* p = buf + (physY >> 3) * SCREEN_WIDTH + (SCREEN_WIDTH - 1 - x);
        for (int i = 0; i < w; ++i) {
            *p-- |= mask;
        }
    }

    __attribute__((noinline)) void draw2bppCurrent(uint8_t* buf, int rX, int rY, int width, int height, const uint8_t* data) {
        size_t byteIdx = 0;
        for (int y = 0; y < height; ++y) {
            int drawY = rY + y;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) {
                byteIdx += (width + 3) >> 2;
                continue;
            }
            for (int x = 0; x < width; x += 4) {
                uint8_t byteVal = pgm_read_byte(&data[byteIdx++]);
                uint8_t p0 = (byteVal >> 6) & 0b11;
                if (p0 <= 1) fbDrawPixelR2(buf, rX + x, drawY, p0);
                if (x + 1 < width) {
                    uint8_t p1 = (byteVal >> 4) & 0b11;
                    if (p1 <= 1) fbDrawPixelR2(buf, rX + x + 1, drawY, p1);
                }
                if (x + 2 < width) {
                    uint8_t p2 = (byteVal >> 2) & 0b11;
                    if (p2 <= 1) fbDrawPixelR2(buf, rX + x + 2, drawY, p2);
                }
                if (x + 3 < width) {
                    uint8_t p3 = byteVal & 0b11;
                    if (p3 <= 1) fbDrawPixelR2(buf, rX + x + 3, drawY, p3);
                }
            }
        }
    }

    __attribute__((noinline)) void draw2bppRowDirect(uint8_t* buf, int rX, int rY, int width, int height, const uint8_t* data) {
        size_t byteIdx = 0;
        for (int y = 0; y < height; ++y) {
            int drawY = rY + y;
            if (drawY < 0 || drawY >= SCREEN_HEIGHT) {
                byteIdx += (width + 3) >> 2;
                continue;
            }
            int physY = SCREEN_HEIGHT - 1 - drawY;
            uint8_t mask = static_cast<uint8_t>(1u << (physY & 7));
            uint8_t invMask = static_cast<uint8_t>(~mask);
            uint8_t* rowBase = buf + (physY >> 3) * SCREEN_WIDTH;

            for (int x = 0; x < width; x += 4) {
                uint8_t byteVal = pgm_read_byte(&data[byteIdx++]);
                int screenX = rX + x;
                for (int k = 0; k < 4 && (x + k) < width; ++k) {
                    int sx = screenX + k;
                    uint8_t p = (byteVal >> (6 - k * 2)) & 0b11;
                    if (sx >= 0 && sx < SCREEN_WIDTH && p <= 1) {
                        int physX = SCREEN_WIDTH - 1 - sx;
                        if (p == 1) rowBase[physX] |= mask;
                        else        rowBase[physX] &= invMask;
                    }
                }
            }
        }
    }

    __attribute__((noinline)) void fade2x2Current(uint8_t* buf, const uint8_t* maskBits) {
        for (int yc = 0; yc < 32; ++yc) {
            int logY = yc * 2;
            int rowOff = yc * 64;
            for (int xc = 0; xc < 64; ++xc) {
                int idx = rowOff + xc;
                if ((maskBits[idx >> 3] >> (idx & 7)) & 1u) {
                    int logX = xc * 2;
                    fbDrawPixelR2(buf, logX,     logY,     0);
                    fbDrawPixelR2(buf, logX + 1, logY,     0);
                    fbDrawPixelR2(buf, logX,     logY + 1, 0);
                    fbDrawPixelR2(buf, logX + 1, logY + 1, 0);
                }
            }
        }
    }

    __attribute__((noinline)) void fade2x2Direct(uint8_t* buf, const uint8_t* maskBits) {
        for (int yc = 0; yc < 32; ++yc) {
            int physYNext = SCREEN_HEIGHT - 1 - (yc * 2 + 1);
            int pageBase = (physYNext >> 3) * SCREEN_WIDTH;
            uint8_t clearPair = static_cast<uint8_t>(~(0x03u << (physYNext & 7)));
            int rowOff = yc * 64;
            uint8_t* pagePtr = buf + pageBase;
            for (int xc = 0; xc < 64; ++xc) {
                int idx = rowOff + xc;
                if ((maskBits[idx >> 3] >> (idx & 7)) & 1u) {
                    int physX = SCREEN_WIDTH - 1 - (xc * 2);
                    pagePtr[physX]     &= clearPair;
                    pagePtr[physX - 1] &= clearPair;
                }
            }
        }
    }
}

void BenchPage17_PixelBlit::run(const BenchmarkTestData& /*data*/) {
    auto fbBase = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbOpt  = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fadeMask = std::make_unique<uint8_t[]>(256);
    if (!fbBase || !fbOpt || !fadeMask) {
        debugPrint(DebugFeature::SYSTEM, "  [Verify] BenchPage17 alloc failed!");
        return;
    }

    // 1. drawHLine current vs pointer stride
    constexpr int HLINE_ITERS = 200;
    memset(fbBase.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < HLINE_ITERS; ++it) {
            for (int y = 0; y < SCREEN_HEIGHT; ++y) {
                drawHLineCurrent(fbBase.get(), (y * 3) & 31, y, 80);
            }
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "HLine Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / HLINE_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < HLINE_ITERS; ++it) {
            for (int y = 0; y < SCREEN_HEIGHT; ++y) {
                drawHLineFast(fbOpt.get(), (y * 3) & 31, y, 80);
            }
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / HLINE_ITERS;
        _results[1] = { "HLine Ptr", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }
    size_t hlineDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    // 2. AssetDrawer::draw2bpp (32x32 packed 2bpp buffer decoded from Asset_Med_Fiole)
    constexpr int SPRITE_ITERS = 200;
    const size_t fiolePixels = static_cast<size_t>(Asset_Med_Fiole.width) * static_cast<size_t>(Asset_Med_Fiole.height);
    const size_t fiole2bppBytes = (fiolePixels + 3u) >> 2;
    auto fioleFlat = std::make_unique<uint8_t[]>(fiolePixels);
    auto fiole2bpp = std::make_unique<uint8_t[]>(fiole2bppBytes);
    if (!fioleFlat || !fiole2bpp) return;
    memset(fiole2bpp.get(), 0xAA, fiole2bppBytes);
    AssetDrawer::decodeRleFrame(Asset_Med_Fiole, std::span<uint8_t>(fioleFlat.get(), fiolePixels), 0);
    for (size_t px = 0; px < fiolePixels; ++px) {
        uint8_t v = fioleFlat[px];
        uint8_t code = (v == 0u) ? 0b00u : ((v == 1u) ? 0b01u : 0b10u);
        size_t bi = px >> 2;
        int sh = 6 - static_cast<int>((px & 3u) << 1);
        fiole2bpp[bi] = static_cast<uint8_t>((fiole2bpp[bi] & ~(0b11u << sh)) | (code << sh));
    }

    memset(fbBase.get(), 0xAA, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < SPRITE_ITERS; ++it) {
            draw2bppCurrent(fbBase.get(), 48, 16, Asset_Med_Fiole.width, Asset_Med_Fiole.height, fiole2bpp.get());
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "2bpp Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / SPRITE_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0xAA, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < SPRITE_ITERS; ++it) {
            draw2bppRowDirect(fbOpt.get(), 48, 16, Asset_Med_Fiole.width, Asset_Med_Fiole.height, fiole2bpp.get());
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / SPRITE_ITERS;
        _results[3] = { "2bpp RowPtr", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }
    size_t spriteDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    // 3. Fade 2x2 chunk loop (~50% chunks active)
    constexpr int FADE_ITERS = 100;
    for (int i = 0; i < 256; ++i) fadeMask[i] = 0xAAu; // alternating 50% bits
    memset(fbBase.get(), 0xFF, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < FADE_ITERS; ++it) {
            fade2x2Current(fbBase.get(), fadeMask.get());
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Fade 2x2 Cur", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FADE_ITERS, 1.0f };
    }
    memset(fbOpt.get(), 0xFF, FB_SIZE);
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int it = 0; it < FADE_ITERS; ++it) {
            fade2x2Direct(fbOpt.get(), fadeMask.get());
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / FADE_ITERS;
        _results[5] = { "Fade 2x2 Dir", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[4].avgCycles / optCyc };
    }
    size_t fadeDiffs = benchDiffBytes(fbBase.get(), fbOpt.get(), FB_SIZE);

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] HLine diffs=%lu | 2bpp diffs=%lu | Fade2x2 diffs=%lu | hashes=0x%08lX/0x%08lX\r\n",
                static_cast<unsigned long>(hlineDiffs),
                static_cast<unsigned long>(spriteDiffs),
                static_cast<unsigned long>(fadeDiffs),
                static_cast<unsigned long>(benchHashBytes(fbBase.get(), FB_SIZE)),
                static_cast<unsigned long>(benchHashBytes(fbOpt.get(), FB_SIZE)));
}
