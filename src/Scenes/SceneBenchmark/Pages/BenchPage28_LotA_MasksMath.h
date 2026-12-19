#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage28_LotA_MasksMath : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P29: LOTA MATH"; }
    const char* getConsoleHeader() const override { return "=== PAGE 29: LOT A MASKS, ANGLE & STRING COPY ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
