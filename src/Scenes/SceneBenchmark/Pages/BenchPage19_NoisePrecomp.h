#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage19_NoisePrecomp : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P20: NOISE"; }
    const char* getConsoleHeader() const override { return "=== PAGE 20: NOISECACHE PRECOMPUTE & LIVE VS CACHED ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 4> _results{};
};
