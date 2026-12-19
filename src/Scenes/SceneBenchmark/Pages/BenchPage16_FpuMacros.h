#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage16_FpuMacros : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P17: FPU & FMT"; }
    const char* getConsoleHeader() const override { return "=== PAGE 17: FPU PROMOTIONS & PRINTF FORMATTING ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
