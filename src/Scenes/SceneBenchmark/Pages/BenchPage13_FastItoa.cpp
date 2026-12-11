#include "BenchPage13_FastItoa.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <stdio.h>
#include <cstring>
#include <charconv>

static const char DIGITS_LUT[200] = {
    '0','0','0','1','0','2','0','3','0','4','0','5','0','6','0','7','0','8','0','9',
    '1','0','1','1','1','2','1','3','1','4','1','5','1','6','1','7','1','8','1','9',
    '2','0','2','1','2','2','2','3','2','4','2','5','2','6','2','7','2','8','2','9',
    '3','0','3','1','3','2','3','3','3','4','3','5','3','6','3','7','3','8','3','9',
    '4','0','4','1','4','2','4','3','4','4','4','5','4','6','4','7','4','8','4','9',
    '5','0','5','1','5','2','5','3','5','4','5','5','5','6','5','7','5','8','5','9',
    '6','0','6','1','6','2','6','3','6','4','6','5','6','6','6','7','6','8','6','9',
    '7','0','7','1','7','2','7','3','7','4','7','5','7','6','7','7','7','8','7','9',
    '8','0','8','1','8','2','8','3','8','4','8','5','8','6','8','7','8','8','8','9',
    '9','0','9','1','9','2','9','3','9','4','9','5','9','6','9','7','9','8','9','9'
};

size_t BenchPage13_FastItoa::format_snprintf(char* dst, uint32_t val) {
    return snprintf(dst, 16, "%u", (unsigned int)val);
}

size_t BenchPage13_FastItoa::format_itoa_std(char* dst, uint32_t val) {
    char temp[12];
    int i = 0;
    if (val == 0) { dst[0] = '0'; dst[1] = '\0'; return 1; }
    while (val > 0) {
        temp[i++] = (val % 10) + '0';
        val /= 10;
    }
    for (int j = 0; j < i; ++j) dst[j] = temp[i - 1 - j];
    dst[i] = '\0';
    return i;
}

size_t BenchPage13_FastItoa::format_itoa_LUT2(char* dst, uint32_t val) {
    char temp[12];
    int pos = 11;
    while (val >= 100) {
        uint32_t rem = val % 100;
        val /= 100;
        temp[pos--] = DIGITS_LUT[rem * 2 + 1];
        temp[pos--] = DIGITS_LUT[rem * 2];
    }
    if (val < 10) {
        temp[pos--] = static_cast<char>('0' + val);
    } else {
        temp[pos--] = DIGITS_LUT[val * 2 + 1];
        temp[pos--] = DIGITS_LUT[val * 2];
    }
    size_t len = 11 - pos;
    memcpy(dst, &temp[pos + 1], len);
    dst[len] = '\0';
    return len;
}

size_t BenchPage13_FastItoa::format_to_chars(char* dst, uint32_t val) {
    auto res = std::to_chars(dst, dst + 16, val);
    *res.ptr = '\0';
    return res.ptr - dst;
}

void BenchPage13_FastItoa::run(const BenchmarkTestData& data) {
    char strBuf[32];

    // 1. snprintf (BASELINE)
    {
        volatile size_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            uint32_t val = static_cast<uint32_t>(data.testInputs[i & 255]) * 47;
            sink += format_snprintf(strBuf, val);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "snprintf(%u)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Std Division itoa
    {
        volatile size_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            uint32_t val = static_cast<uint32_t>(data.testInputs[i & 255]) * 47;
            sink += format_itoa_std(strBuf, val);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "Std itoa /10", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. 2-Digit LUT itoa
    {
        volatile size_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            uint32_t val = static_cast<uint32_t>(data.testInputs[i & 255]) * 47;
            sink += format_itoa_LUT2(strBuf, val);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "2-Digit LUT", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. std::to_chars
    {
        volatile size_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            uint32_t val = static_cast<uint32_t>(data.testInputs[i & 255]) * 47;
            sink += format_to_chars(strBuf, val);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "std::to_chars", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}