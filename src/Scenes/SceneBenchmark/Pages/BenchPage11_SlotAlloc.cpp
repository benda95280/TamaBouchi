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

    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    _results[0] = runBenchmark<int>("Linear Scan", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int) {
        return findSlot_LinearScan(activePool, POOL_SIZE);
    });
    int lastAlloc = 0;
    _results[1] = runBenchmark<int>("Round-Robin", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int) {
        return findSlot_RoundRobin(activePool, POOL_SIZE, lastAlloc);
    });
    _results[2] = runBenchmark<int>("Bitmask CTZ 32", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int) {
        return findSlot_Bitmask32(activeMask, POOL_SIZE);
    });
    uint64_t mask64 = (static_cast<uint64_t>(activeMask) << 32) | activeMask;
    _results[3] = runBenchmark<int>("Bitmask CTZ 64", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int) {
        return findSlot_Bitmask64(mask64, 60);
    });
    _results[4] = runBenchmark<int>("Bitmask FFS", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int) {
        return findSlot_BitmaskFFS(activeMask, POOL_SIZE);
    });
}