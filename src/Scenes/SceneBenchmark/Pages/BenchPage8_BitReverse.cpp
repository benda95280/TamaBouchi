#include "BenchPage8_BitReverse.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cstring>

static const uint8_t REVERSE_LUT_FLASH[256] PROGMEM = {
    0x00, 0x80, 0x40, 0xC0, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90, 0x50, 0xD0, 0x30, 0xB0, 0x70, 0xF0,
    0x08, 0x88, 0x48, 0xC8, 0x28, 0xA8, 0x68, 0xE8, 0x18, 0x98, 0x58, 0xD8, 0x38, 0xB8, 0x78, 0xF8,
    0x04, 0x84, 0x44, 0xC4, 0x24, 0xA4, 0x64, 0xE4, 0x14, 0x94, 0x54, 0xD4, 0x34, 0xB4, 0x74, 0xF4,
    0x0C, 0x8C, 0x4C, 0xCC, 0x2C, 0xAC, 0x6C, 0xEC, 0x1C, 0x9C, 0x5C, 0xDC, 0x3C, 0xBC, 0x7C, 0xFC,
    0x02, 0x82, 0x42, 0xC2, 0x22, 0xA2, 0x62, 0xE2, 0x12, 0x92, 0x52, 0xD2, 0x32, 0xB2, 0x72, 0xF2,
    0x0A, 0x8A, 0x4A, 0xCA, 0x2A, 0xAA, 0x6A, 0xEA, 0x1A, 0x9A, 0x5A, 0xDA, 0x3A, 0xBA, 0x7A, 0xFA,
    0x06, 0x86, 0x46, 0xC6, 0x26, 0xA6, 0x66, 0xE6, 0x16, 0x96, 0x56, 0xD6, 0x36, 0xB6, 0x76, 0xF6,
    0x0E, 0x8E, 0x4E, 0xCE, 0x2E, 0xAE, 0x6E, 0xEE, 0x1E, 0x9E, 0x5E, 0xDE, 0x3E, 0xBE, 0x7E, 0xFE,
    0x01, 0x81, 0x41, 0xC1, 0x21, 0xA1, 0x61, 0xE1, 0x11, 0x91, 0x51, 0xD1, 0x31, 0xB1, 0x71, 0xF1,
    0x09, 0x89, 0x49, 0xC9, 0x29, 0xA9, 0x69, 0xE9, 0x19, 0x99, 0x59, 0xD9, 0x39, 0xB9, 0x79, 0xF9,
    0x05, 0x85, 0x45, 0xC5, 0x25, 0xA5, 0x65, 0xE5, 0x15, 0x95, 0x55, 0xD5, 0x35, 0xB5, 0x75, 0xF5,
    0x0D, 0x8D, 0x4D, 0xCD, 0x2D, 0xAD, 0x6D, 0xED, 0x1D, 0x9D, 0x5D, 0xDD, 0x3D, 0xBD, 0x7D, 0xFD,
    0x03, 0x83, 0x43, 0xC3, 0x23, 0xA3, 0x63, 0xE3, 0x13, 0x93, 0x53, 0xD3, 0x33, 0xB3, 0x73, 0xF3,
    0x0B, 0x8B, 0x4B, 0xCB, 0x2B, 0xAB, 0x6B, 0xEB, 0x1B, 0x9B, 0x5B, 0xDB, 0x3B, 0xBB, 0x7B, 0xFB,
    0x07, 0x87, 0x47, 0xC7, 0x27, 0xA7, 0x67, 0xE7, 0x17, 0x97, 0x57, 0xD7, 0x37, 0xB7, 0x77, 0xF7,
    0x0F, 0x8F, 0x4F, 0xCF, 0x2F, 0xAF, 0x6F, 0xEF, 0x1F, 0x9F, 0x5F, 0xDF, 0x3F, 0xBF, 0x7F, 0xFF
};

void BenchPage8_BitReverse::flip_FlashLUT(const uint8_t* src, uint8_t* dst, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        dst[i] = REVERSE_LUT_FLASH[src[len - 1 - i]];
    }
}

void BenchPage8_BitReverse::flip_RamLUT(const uint8_t* src, uint8_t* dst, size_t len, const uint8_t* ramLut) {
    for (size_t i = 0; i < len; ++i) {
        dst[i] = ramLut[src[len - 1 - i]];
    }
}

void BenchPage8_BitReverse::flip_Parallel32(const uint32_t* src32, uint32_t* dst32, size_t words) {
    for (size_t i = 0; i < words; ++i) {
        uint32_t v = src32[words - 1 - i];
        v = ((v >> 1) & 0x55555555) | ((v & 0x55555555) << 1);
        v = ((v >> 2) & 0x33333333) | ((v & 0x33333333) << 2);
        v = ((v >> 4) & 0x0F0F0F0F) | ((v & 0x0F0F0F0F) << 4);
        // Byte swap to reverse order within the 32-bit word
        dst32[i] = __builtin_bswap32(v);
    }
}

void BenchPage8_BitReverse::flip_Parallel64(const uint64_t* src64, uint64_t* dst64, size_t dwords) {
    for (size_t i = 0; i < dwords; ++i) {
        uint64_t v = src64[dwords - 1 - i];
        v = ((v >> 1) & 0x5555555555555555ULL) | ((v & 0x5555555555555555ULL) << 1);
        v = ((v >> 2) & 0x3333333333333333ULL) | ((v & 0x3333333333333333ULL) << 2);
        v = ((v >> 4) & 0x0F0F0F0F0F0F0F0FULL) | ((v & 0x0F0F0F0F0F0F0F0FULL) << 4);
        dst64[i] = __builtin_bswap64(v);
    }
}

void BenchPage8_BitReverse::flip_BitShiftScalar(const uint8_t* src, uint8_t* dst, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        uint8_t b = src[len - 1 - i];
        uint8_t r = 0;
        for (int bit = 0; bit < 8; ++bit) {
            r = (r << 1) | ((b >> bit) & 1);
        }
        dst[i] = r;
    }
}

void BenchPage8_BitReverse::run(const BenchmarkTestData& data) {
    alignas(16) uint8_t outBuf[1024];
    alignas(16) uint8_t ramLut[256];
    memcpy_P(ramLut, REVERSE_LUT_FLASH, 256);

    constexpr int SWEEPS = 500; // 500 sweeps * 1024 bytes = 512 KB

    // 1. Flash LUT (BASELINE)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < SWEEPS; ++i) {
            flip_FlashLUT(data.curBuffer.data(), outBuf, 1024);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Flash LUT (1B)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (SWEEPS * 1024.0f), 1.0f };
    }

    // 2. RAM LUT
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < SWEEPS; ++i) {
            flip_RamLUT(data.curBuffer.data(), outBuf, 1024, ramLut);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "RAM LUT (1B)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (SWEEPS * 1024.0f), _results[0].avgCycles / (static_cast<float>(diff) / (SWEEPS * 1024.0f)) };
    }

    // 3. Parallel 32-bit
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        const uint32_t* src32 = reinterpret_cast<const uint32_t*>(data.curBuffer.data());
        uint32_t* dst32 = reinterpret_cast<uint32_t*>(outBuf);
        for (int i = 0; i < SWEEPS; ++i) {
            flip_Parallel32(src32, dst32, 256);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Parallel 32b", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (SWEEPS * 1024.0f), _results[0].avgCycles / (static_cast<float>(diff) / (SWEEPS * 1024.0f)) };
    }

    // 4. Parallel 64-bit
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        const uint64_t* src64 = reinterpret_cast<const uint64_t*>(data.curBuffer.data());
        uint64_t* dst64 = reinterpret_cast<uint64_t*>(outBuf);
        for (int i = 0; i < SWEEPS; ++i) {
            flip_Parallel64(src64, dst64, 128);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "Parallel 64b", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (SWEEPS * 1024.0f), _results[0].avgCycles / (static_cast<float>(diff) / (SWEEPS * 1024.0f)) };
    }

    // 5. Scalar Bit Shift Loop
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < SWEEPS / 5; ++i) {
            flip_BitShiftScalar(data.curBuffer.data(), outBuf, 1024);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Scalar Loop", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / ((SWEEPS / 5) * 1024.0f), _results[0].avgCycles / (static_cast<float>(diff) / ((SWEEPS / 5) * 1024.0f)) };
    }
}