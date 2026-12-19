#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage24_GaugeAndSunLoops : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P25: GAUGE/SUN"; }
    const char* getConsoleHeader() const override { return "=== PAGE 25: GAUGE ARCS, SUN RAYS & MOON DITHER ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
