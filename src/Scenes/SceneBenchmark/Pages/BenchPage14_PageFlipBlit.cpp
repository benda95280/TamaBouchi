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

    _results[0] = runBenchmarkVoid("Lambda Pixel", FRAMES, static_cast<float>(FRAMES), 0.0f, [&](int) {
        memset(targetBuffer, 0, 1024);
        blit_LambdaPixel(targetBuffer, data.curBuffer.data(), 128, 64);
    });
    _results[1] = runBenchmarkVoid("Direct Page", FRAMES, static_cast<float>(FRAMES), _results[0].avgCycles, [&](int) {
        memset(targetBuffer, 0, 1024);
        blit_DirectPage(targetBuffer, data.curBuffer.data(), 128, 64);
    });
    _results[2] = runBenchmarkVoid("Word32 Blit", FRAMES, static_cast<float>(FRAMES), _results[0].avgCycles, [&](int) {
        memset(targetBuffer, 0, 1024);
        blit_ColumnWord32(targetBuffer, data.curBuffer.data(), 128, 64);
    });
}