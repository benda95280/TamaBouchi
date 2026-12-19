#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage26_ScanlineAndDither : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P27: SCAN/DITH"; }
    const char* getConsoleHeader() const override { return "=== PAGE 27: SCANLINE HOISTING & INT DITHER ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
