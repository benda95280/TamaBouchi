#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage18_WeatherRender : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P19: WEATHER"; }
    const char* getConsoleHeader() const override { return "=== PAGE 19: AURORA, FOG & RAINBOW RENDER ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
