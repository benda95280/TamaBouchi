#include "BenchPage13_FastItoa.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <stdio.h>
#include <cstring>
#include <charconv>
#include "../../../Helper/FastItoa.h"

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
    return FastItoa::u32(dst, val);
}

size_t BenchPage13_FastItoa::format_to_chars(char* dst, uint32_t val) {
    auto res = std::to_chars(dst, dst + 16, val);
    *res.ptr = '\0';
    return res.ptr - dst;
}

void BenchPage13_FastItoa::run(const BenchmarkTestData& data) {
    char strBuf[32];

    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    _results[0] = runBenchmark<size_t>("snprintf(%u)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) {
        return format_snprintf(strBuf, static_cast<uint32_t>(data.testInputs[i & 255]) * 47);
    });
    _results[1] = runBenchmark<size_t>("Std itoa /10", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return format_itoa_std(strBuf, static_cast<uint32_t>(data.testInputs[i & 255]) * 47);
    });
    _results[2] = runBenchmark<size_t>("2-Digit LUT", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return format_itoa_LUT2(strBuf, static_cast<uint32_t>(data.testInputs[i & 255]) * 47);
    });
    _results[3] = runBenchmark<size_t>("std::to_chars", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) {
        return format_to_chars(strBuf, static_cast<uint32_t>(data.testInputs[i & 255]) * 47);
    });
}