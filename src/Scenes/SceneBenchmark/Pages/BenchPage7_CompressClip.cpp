#include "BenchPage7_CompressClip.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include "../../../Helper/Geometry.h"

size_t BenchPage7_CompressClip::rleCompress_ByteScan(const uint8_t* src, size_t len, uint8_t* dst) {
    size_t dIdx = 0;
    for (size_t i = 0; i < len;) {
        uint8_t b = src[i];
        uint8_t run = 1;
        while (i + run < len && src[i + run] == b && run < 255) run++;
        dst[dIdx++] = run;
        dst[dIdx++] = b;
        i += run;
    }
    return dIdx;
}

// [ALIGNMENT SAFE] 32-bit skip with byte-drain
size_t BenchPage7_CompressClip::rleCompress_Word32Skip(const uint8_t* src, size_t len, uint8_t* dst) {
    size_t dIdx = 0;
    size_t i = 0;

    while (i < len) {
        uint8_t b = src[i];

        if (b == 0) {
            size_t startZero = i;

            while (i < len && src[i] == 0 && ((reinterpret_cast<uintptr_t>(src + i) & 3) != 0) && (i - startZero < 255)) {
                i++;
            }

            while (i + 4 <= len && *reinterpret_cast<const uint32_t*>(src + i) == 0 && (i - startZero < 252)) {
                i += 4;
            }

            while (i < len && src[i] == 0 && (i - startZero < 255)) {
                i++;
            }

            dst[dIdx++] = static_cast<uint8_t>(i - startZero);
            dst[dIdx++] = 0;
            continue;
        }

        uint8_t run = 1;
        while (i + run < len && src[i + run] == b && run < 255) run++;
        dst[dIdx++] = run;
        dst[dIdx++] = b;
        i += run;
    }
    return dIdx;
}

// [ALIGNMENT SAFE] 64-bit skip with 8-byte byte-drain
size_t BenchPage7_CompressClip::rleCompress_Word64Skip(const uint8_t* src, size_t len, uint8_t* dst) {
    size_t dIdx = 0;
    size_t i = 0;

    while (i < len) {
        uint8_t b = src[i];

        if (b == 0) {
            size_t startZero = i;

            while (i < len && src[i] == 0 && ((reinterpret_cast<uintptr_t>(src + i) & 7) != 0) && (i - startZero < 255)) {
                i++;
            }

            while (i + 8 <= len && *reinterpret_cast<const uint64_t*>(src + i) == 0 && (i - startZero < 248)) {
                i += 8;
            }

            while (i < len && src[i] == 0 && (i - startZero < 255)) {
                i++;
            }

            dst[dIdx++] = static_cast<uint8_t>(i - startZero);
            dst[dIdx++] = 0;
            continue;
        }

        uint8_t run = 1;
        while (i + run < len && src[i + run] == b && run < 255) run++;
        dst[dIdx++] = run;
        dst[dIdx++] = b;
        i += run;
    }
    return dIdx;
}

// [ALIGNMENT SAFE] Fused XOR + RLE with 4-byte alignment check
size_t BenchPage7_CompressClip::rle_FusedOnePass(const uint8_t* cur, const uint8_t* prev, size_t len, uint8_t* dst) {
    size_t dIdx = 0;
    size_t i = 0;

    while (i < len) {
        uint8_t b = cur[i] ^ prev[i];

        if (b == 0) {
            size_t startZero = i;

            while (i < len && (cur[i] ^ prev[i]) == 0 && ((reinterpret_cast<uintptr_t>(cur + i) & 3) != 0) && (i - startZero < 255)) {
                i++;
            }

            while (i + 4 <= len && (*reinterpret_cast<const uint32_t*>(cur + i) ^ *reinterpret_cast<const uint32_t*>(prev + i)) == 0 && (i - startZero < 252)) {
                i += 4;
            }

            while (i < len && (cur[i] ^ prev[i]) == 0 && (i - startZero < 255)) {
                i++;
            }

            dst[dIdx++] = static_cast<uint8_t>(i - startZero);
            dst[dIdx++] = 0;
            continue;
        }

        uint8_t run = 1;
        while (i + run < len && (cur[i + run] ^ prev[i + run]) == b && run < 255) run++;
        dst[dIdx++] = run;
        dst[dIdx++] = b;
        i += run;
    }
    return dIdx;
}

bool BenchPage7_CompressClip::clip_CohenSutherland(int& x1, int& y1, int& x2, int& y2) {
    return Geometry::clipLine(x1, y1, x2, y2, 0, 0, 127, 63);
}

bool BenchPage7_CompressClip::clip_LiangBarsky(int& x1, int& y1, int& x2, int& y2) {
    float t0 = 0.0f, t1 = 1.0f;
    float dx = static_cast<float>(x2 - x1);
    float dy = static_cast<float>(y2 - y1);
    float p, q, r;

    for (int edge = 0; edge < 4; ++edge) {
        if (edge == 0)      { p = -dx; q = static_cast<float>(x1 - 0); }
        else if (edge == 1) { p = dx;  q = static_cast<float>(127 - x1); }
        else if (edge == 2) { p = -dy; q = static_cast<float>(y1 - 0); }
        else                { p = dy;  q = static_cast<float>(63 - y1); }

        if (p == 0.0f && q < 0.0f) return false;
        if (p < 0.0f) {
            r = q / p;
            if (r > t1) return false;
            else if (r > t0) t0 = r;
        } else if (p > 0.0f) {
            r = q / p;
            if (r < t0) return false;
            else if (r < t1) t1 = r;
        }
    }
    x2 = static_cast<int>(x1 + t1 * dx);
    y2 = static_cast<int>(y1 + t1 * dy);
    x1 = static_cast<int>(x1 + t0 * dx);
    y1 = static_cast<int>(y1 + t0 * dy);
    return true;
}

void BenchPage7_CompressClip::run(const BenchmarkTestData& data) {
    uint8_t outBuf[2048];

    // 1. RLE Byte Scan (BASELINE)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < 500; ++i) {
            rleCompress_ByteScan(data.curBuffer.data(), 1024, outBuf);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "RLE (Byte)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / 500.0f, 1.0f };
    }

    // 2. RLE Word32 Skip (Safe Aligned)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < 500; ++i) {
            rleCompress_Word32Skip(data.curBuffer.data(), 1024, outBuf);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "RLE (W32Skip)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / 500.0f, _results[0].avgCycles / (static_cast<float>(diff) / 500.0f) };
    }

    // 3. RLE Word64 Skip (Safe Aligned)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < 500; ++i) {
            rleCompress_Word64Skip(data.curBuffer.data(), 1024, outBuf);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "RLE (W64Skip)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / 500.0f, _results[0].avgCycles / (static_cast<float>(diff) / 500.0f) };
    }

    // 4. RLE Fused One-Pass (Safe Aligned)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < 500; ++i) {
            rle_FusedOnePass(data.curBuffer.data(), data.prevBuffer.data(), 1024, outBuf);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "RLE (Fused 1P)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / 500.0f, _results[0].avgCycles / (static_cast<float>(diff) / 500.0f) };
    }

    // 5. Cohen-Sutherland Clipping (BASELINE)
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            int x1 = (i * 13) % 200 - 30;
            int y1 = (i * 29) % 100 - 20;
            int x2 = (i * 37) % 200 - 30;
            int y2 = (i * 47) % 100 - 20;
            clip_CohenSutherland(x1, y1, x2, y2);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Clip(Cohen-S)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), 1.0f };
    }

    // 6. Liang-Barsky Clipping
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS / 10; ++i) {
            int x1 = (i * 13) % 200 - 30;
            int y1 = (i * 29) % 100 - 20;
            int x2 = (i * 37) % 200 - 30;
            int y2 = (i * 47) % 100 - 20;
            clip_LiangBarsky(x1, y1, x2, y2);
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[5] = { "Clip(Liang-B)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10), _results[4].avgCycles / (static_cast<float>(diff) / (BenchmarkTestData::BENCH_ITERATIONS / 10)) };
    }
}