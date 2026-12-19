#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage27_LotA_Render : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P28: LOTA REND"; }
    const char* getConsoleHeader() const override { return "=== PAGE 28: LOT A RENDER (2BPP / XFORM / AURORA) ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
