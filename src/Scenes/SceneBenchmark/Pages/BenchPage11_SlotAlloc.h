#pragma once
#include "../BenchmarkCommon.h"

class BenchPage11_SlotAlloc : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "12/16: FREE-SLOT ALLOC"; }
    const char* getConsoleHeader() const override { return "[12/16: FREE-SLOT ALLOCATION]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static int findSlot_LinearScan(const bool* activeArray, int count);
    static int findSlot_RoundRobin(const bool* activeArray, int count, int& lastAlloc);
    static int findSlot_Bitmask32(uint32_t activeMask, int count);
    static int findSlot_Bitmask64(uint64_t activeMask, int count);
    static int findSlot_BitmaskFFS(uint32_t activeMask, int count);
};