#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage25_GaugeAndRleAlts : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P26: GAUGE/RLE2"; }
    const char* getConsoleHeader() const override { return "=== PAGE 26: GAUGE ALGORITHMS & RLE2BPP ALTERNATIVES ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 7> _results{};
};
