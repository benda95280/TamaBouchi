#include "BenchPage11_SlotAlloc.h"
#include <esp_timer.h>
#include <esp_cpu.h>

int BenchPage11_SlotAlloc::findSlot_LinearScan(const bool* activeArray, int count) {
    for (int i = 0; i < count; ++i) {
        if (!activeArray[i]) return i;
    }
    return -1;
}

int BenchPage11_SlotAlloc::findSlot_RoundRobin(const bool* activeArray, int count, int& lastAlloc) {
    for (int i = 0; i < count; ++i) {
        int idx = (lastAlloc + i + 1) % count;
        if (!activeArray[idx]) {
            lastAlloc = idx;
            return idx;
        }
    }
    return -1;
}

int BenchPage11_SlotAlloc::findSlot_Bitmask32(uint32_t activeMask, int count) {
    uint32_t freeMask = ~activeMask;
    if (freeMask == 0) return -1;
    int slot = __builtin_ctz(freeMask);
    return (slot < count) ? slot : -1;
}

int BenchPage11_SlotAlloc::findSlot_Bitmask64(uint64_t activeMask, int count) {
    uint64_t freeMask = ~activeMask;
    if (freeMask == 0) return -1;
    int slot = __builtin_ctzll(freeMask);
    return (slot < count) ? slot : -1;
}

int BenchPage11_SlotAlloc::findSlot_BitmaskFFS(uint32_t activeMask, int count) {
    uint32_t freeMask = ~activeMask;
    int slot = __builtin_ffs(freeMask) - 1;
    return (slot >= 0 && slot < count) ? slot : -1;
}

void BenchPage11_SlotAlloc::run(const BenchmarkTestData& data) {
    constexpr int POOL_SIZE = 30; // Matching MAX_PARTICLES
    bool activePool[POOL_SIZE];
    uint32_t activeMask = 0x35555555; // Alternating active states

    for (int i = 0; i < POOL_SIZE; ++i) {
        activePool[i] = (activeMask & (1 << i)) != 0;
    }

    // 1. Linear Scan (BASELINE)
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += findSlot_LinearScan(activePool, POOL_SIZE);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Linear Scan", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Round-Robin Scan
    {
        volatile int sink = 0;
        int lastAlloc = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += findSlot_RoundRobin(activePool, POOL_SIZE, lastAlloc);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "Round-Robin", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. Bitmask CTZ (32-bit)
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += findSlot_Bitmask32(activeMask, POOL_SIZE);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "Bitmask CTZ 32", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. Bitmask CTZ (64-bit)
    {
        volatile int sink = 0;
        uint64_t mask64 = (static_cast<uint64_t>(activeMask) << 32) | activeMask;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += findSlot_Bitmask64(mask64, 60);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "Bitmask CTZ 64", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 5. Bitmask FFS
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += findSlot_BitmaskFFS(activeMask, POOL_SIZE);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Bitmask FFS", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}