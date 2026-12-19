#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage20_LoopsAndLookup : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P21: LOOPS/LUT"; }
    const char* getConsoleHeader() const override { return "=== PAGE 21: PARTICLE CTZ, DEBUG LUT & PIPE EARLY-X ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
