#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage23_RenderHotLoops : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P24: RENDER"; }
    const char* getConsoleHeader() const override { return "=== PAGE 24: RENDER HOT LOOPS (BOX2X2, FLIP3D, RLE) ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
