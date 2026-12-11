#include "BenchPage6_FbLines.h"
#include <esp_timer.h>
#include <esp_cpu.h>

void BenchPage6_FbLines::hline_ByteIterative(uint8_t* buf, int x, int y, int w) {
    uint8_t mask = 1 << (y & 7);
    int baseIdx = (y >> 3) * 128;
    for (int i = 0; i < w; ++i) {
        int physX = 127 - (x + i);
        buf[physX + baseIdx] |= mask;
    }
}

void BenchPage6_FbLines::hline_Word32Bulk(uint8_t* buf, int x, int y, int w) {
    uint8_t mask = 1 << (y & 7);
    int baseIdx = (y >> 3) * 128;
    uint8_t* linePtr = &buf[baseIdx + (127 - (x + w - 1))];

    while (((uintptr_t)linePtr & 3) && w > 0) {
        *linePtr++ |= mask;
        w--;
    }

    uint32_t mask32 = mask | (mask << 8) | (mask << 16) | (mask << 24);
    uint32_t* wordPtr = reinterpret_cast<uint32_t*>(linePtr);
    while (w >= 4) {
        *wordPtr++ |= mask32;
        w -= 4;
    }

    linePtr = reinterpret_cast<uint8_t*>(wordPtr);
    while (w > 0) {
        *linePtr++ |= mask;
        w--;
    }
}

void BenchPage6_FbLines::hline_Word64Bulk(uint8_t* buf, int x, int y, int w) {
    uint8_t mask = 1 << (y & 7);
    int baseIdx = (y >> 3) * 128;
    uint8_t* linePtr = &buf[baseIdx + (127 - (x + w - 1))];

    while (((uintptr_t)linePtr & 7) && w > 0) {
        *linePtr++ |= mask;
        w--;
    }

    uint32_t m32 = mask | (mask << 8) | (mask << 16) | (mask << 24);
    uint64_t m64 = static_cast<uint64_t>(m32) | (static_cast<uint64_t>(m32) << 32);
    uint64_t* dwordPtr = reinterpret_cast<uint64_t*>(linePtr);
    while (w >= 8) {
        *dwordPtr++ |= m64;
        w -= 8;
    }

    linePtr = reinterpret_cast<uint8_t*>(dwordPtr);
    while (w > 0) {
        *linePtr++ |= mask;
        w--;
    }
}

void BenchPage6_FbLines::vline_PageByPage(uint8_t* buf, int x, int y, int h) {
    int physX = 127 - x;
    int pTop = (63 - (y + h - 1)) >> 3;
    int pBottom = (63 - y) >> 3;

    for (int p = pTop; p <= pBottom; ++p) {
        uint8_t mask = 0xFF;
        if (p == pTop)    mask &= (0xFF << ((63 - (y + h - 1)) & 7));
        if (p == pBottom) mask &= (0xFF >> (7 - ((63 - y) & 7)));
        buf[physX + p * 128] |= mask;
    }
}

void BenchPage6_FbLines::vline_StrideDirect(uint8_t* buf, int x, int y, int h) {
    int physX = 127 - x;
    int pTop = (63 - (y + h - 1)) >> 3;
    int pBottom = (63 - y) >> 3;
    uint8_t* ptr = &buf[physX + pTop * 128];

    for (int p = pTop; p <= pBottom; ++p) {
        uint8_t mask = 0xFF;
        if (p == pTop)    mask &= (0xFF << ((63 - (y + h - 1)) & 7));
        if (p == pBottom) mask &= (0xFF >> (7 - ((63 - y) & 7)));
        *ptr |= mask;
        ptr += 128; // Direct stride increment
    }
}

void BenchPage6_FbLines::run(const BenchmarkTestData& data) {
    uint8_t dummyFramebuffer[1024];

    // 1. HLine Byte Iterative (BASELINE)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            hline_ByteIterative(dummyFramebuffer, 10, i & 63, 100);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "HLine (Byte)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), 1.0f };
    }

    // 2. HLine Word32 Bulk
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            hline_Word32Bulk(dummyFramebuffer, 10, i & 63, 100);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "HLine (Word32)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), _results[0].avgCycles / (static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10)) };
    }

    // 3. HLine Word64 Bulk
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            hline_Word64Bulk(dummyFramebuffer, 10, i & 63, 100);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "HLine (Word64)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), _results[0].avgCycles / (static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10)) };
    }

    // 4. VLine Page-by-Page (BASELINE)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            vline_PageByPage(dummyFramebuffer, i & 127, 5, 45);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "VLine (Page)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), 1.0f };
    }

    // 5. VLine Stride Direct
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            vline_StrideDirect(dummyFramebuffer, i & 127, 5, 45);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "VLine (Stride)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), _results[3].avgCycles / (static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10)) };
    }
}