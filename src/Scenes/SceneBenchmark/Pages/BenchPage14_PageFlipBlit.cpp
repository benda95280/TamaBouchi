#include "BenchPage14_PageFlipBlit.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cstring>

void BenchPage14_PageFlipBlit::blit_LambdaPixel(uint8_t* dst, const uint8_t* src, int w, int h) {
    auto getPix = [w, h](const uint8_t* buf, int x, int y) -> bool {
        int px = w - 1 - x;
        int py = h - 1 - y;
        return (buf[(py >> 3) * w + px] & (1 << (py & 7))) != 0;
    };
    auto setPix = [w, h](uint8_t* buf, int x, int y) {
        int px = w - 1 - x;
        int py = h - 1 - y;
        buf[(py >> 3) * w + px] |= (1 << (py & 7));
    };

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (getPix(src, x, y)) {
                setPix(dst, x, y);
            }
        }
    }
}

void BenchPage14_PageFlipBlit::blit_DirectPage(uint8_t* dst, const uint8_t* src, int w, int h) {
    for (int page = 0; page < (h >> 3); ++page) {
        int baseIdx = page * w;
        for (int x = 0; x < w; ++x) {
            int px = w - 1 - x;
            uint8_t byteVal = src[baseIdx + px];
            if (byteVal) {
                dst[baseIdx + px] |= byteVal;
            }
        }
    }
}

void BenchPage14_PageFlipBlit::blit_ColumnWord32(uint8_t* dst, const uint8_t* src, int w, int h) {
    size_t words = (w * (h >> 3)) >> 2;
    const uint32_t* src32 = reinterpret_cast<const uint32_t*>(src);
    uint32_t* dst32 = reinterpret_cast<uint32_t*>(dst);

    for (size_t i = 0; i < words; ++i) {
        dst32[i] |= src32[i];
    }
}

void BenchPage14_PageFlipBlit::run(const BenchmarkTestData& data) {
    alignas(16) uint8_t targetBuffer[1024];
    constexpr int FRAMES = 200;

    // 1. Lambda getPix/setPix (BASELINE)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FRAMES; ++i) {
            memset(targetBuffer, 0, 1024);
            blit_LambdaPixel(targetBuffer, data.curBuffer.data(), 128, 64);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Lambda Pixel", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FRAMES, 1.0f };
    }

    // 2. Direct Page Addressing
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FRAMES; ++i) {
            memset(targetBuffer, 0, 1024);
            blit_DirectPage(targetBuffer, data.curBuffer.data(), 128, 64);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "Direct Page", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FRAMES, _results[0].avgCycles / (static_cast<float>(diff) / FRAMES) };
    }

    // 3. 32-bit Column Word Blit
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FRAMES; ++i) {
            memset(targetBuffer, 0, 1024);
            blit_ColumnWord32(targetBuffer, data.curBuffer.data(), 128, 64);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Word32 Blit", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FRAMES, _results[0].avgCycles / (static_cast<float>(diff) / FRAMES) };
    }
}