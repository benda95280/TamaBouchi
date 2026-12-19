#include "BenchPage9_Unpack2Bpp.h"
#include <esp_timer.h>
#include <esp_cpu.h>

static const uint32_t UNPACK_NIBBLE_LUT[16] = {
    0x00000000, 0x01000000, 0x00010000, 0x01010000,
    0x00000100, 0x01000100, 0x00010100, 0x01010100,
    0x00000001, 0x01000001, 0x00010001, 0x01010001,
    0x00000101, 0x01000101, 0x00010101, 0x01010101
};

uint32_t BenchPage9_Unpack2Bpp::unpack_LookaheadRun(const uint8_t* src, size_t numBytes) {
    uint32_t runsFound = 0;
    int totalPixels = numBytes * 4;
    int x = 0;
    while (x < totalPixels) {
        int byteIdx = x >> 2;
        int bitShift = 6 - ((x & 3) << 1);
        uint8_t startColor = (src[byteIdx] >> bitShift) & 3;
        int runLen = 1;
        for (int nextX = x + 1; nextX < totalPixels; ++nextX) {
            int nByte = nextX >> 2;
            int nShift = 6 - ((nextX & 3) << 1);
            if (((src[nByte] >> nShift) & 3) == startColor) runLen++;
            else break;
        }
        runsFound += runLen;
        x += runLen;
    }
    return runsFound;
}

uint32_t BenchPage9_Unpack2Bpp::unpack_PixelShiftMask(const uint8_t* src, size_t numBytes) {
    uint32_t checksum = 0;
    for (size_t i = 0; i < numBytes; ++i) {
        uint8_t b = src[i];
        checksum += (b >> 6) & 3;
        checksum += (b >> 4) & 3;
        checksum += (b >> 2) & 3;
        checksum += (b & 3);
    }
    return checksum;
}

uint32_t BenchPage9_Unpack2Bpp::unpack_NibbleTableLUT(const uint8_t* src, size_t numBytes) {
    uint32_t checksum = 0;
    for (size_t i = 0; i < numBytes; ++i) {
        uint8_t b = src[i];
        checksum += UNPACK_NIBBLE_LUT[b >> 4];
        checksum += UNPACK_NIBBLE_LUT[b & 0x0F];
    }
    return checksum;
}

uint32_t BenchPage9_Unpack2Bpp::unpack_ByteWordLUT(const uint8_t* src, size_t numBytes) {
    uint32_t checksum = 0;
    for (size_t i = 0; i < numBytes; ++i) {
        uint8_t b = src[i];
        uint32_t w = (UNPACK_NIBBLE_LUT[b >> 4] << 16) | UNPACK_NIBBLE_LUT[b & 0x0F];
        checksum += w;
    }
    return checksum;
}

void BenchPage9_Unpack2Bpp::run(const BenchmarkTestData& data) {
    constexpr int ITER = 1000;
    constexpr size_t BYTES = 256; // 1024 pixels per iteration

    _results[0] = runBenchmark<uint32_t>("Lookahead Run", ITER / 2, (ITER / 2) * 1024.0f, 0.0f, [&](int) {
        return unpack_LookaheadRun(data.curBuffer.data(), BYTES);
    });
    _results[1] = runBenchmark<uint32_t>("Shift & Mask", ITER, ITER * 1024.0f, _results[0].avgCycles, [&](int) {
        return unpack_PixelShiftMask(data.curBuffer.data(), BYTES);
    });
    _results[2] = runBenchmark<uint32_t>("Nibble LUT", ITER, ITER * 1024.0f, _results[0].avgCycles, [&](int) {
        return unpack_NibbleTableLUT(data.curBuffer.data(), BYTES);
    });
    _results[3] = runBenchmark<uint32_t>("Byte Word 32b", ITER, ITER * 1024.0f, _results[0].avgCycles, [&](int) {
        return unpack_ByteWordLUT(data.curBuffer.data(), BYTES);
    });
}