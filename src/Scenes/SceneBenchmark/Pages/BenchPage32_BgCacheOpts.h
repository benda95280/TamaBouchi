#pragma once
#include "../BenchmarkCommon.h"

class BenchPage32_BgCacheOpts : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "33: BG CACHE OPTS"; }
    const char* getConsoleHeader() const override { return "SUNRAYS / CONSTEL / GROUND"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results;
};
