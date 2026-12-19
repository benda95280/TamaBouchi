#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class BenchPage17_PixelBlit : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "P18: PIXEL BLIT"; }
    const char* getConsoleHeader() const override { return "=== PAGE 18: DIRECT BUFFER VS PER-PIXEL DRAW ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results{};
};
