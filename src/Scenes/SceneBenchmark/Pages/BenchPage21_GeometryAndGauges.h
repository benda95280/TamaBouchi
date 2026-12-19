#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage21_GeometryAndGauges : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P22: GEAR/XFRM"; }
    const char* getConsoleHeader() const override { return "=== PAGE 22: STATSSCENE ROTATION & ANIMATOR SCALE ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
