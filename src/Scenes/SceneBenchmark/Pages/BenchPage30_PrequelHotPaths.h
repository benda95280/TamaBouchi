#pragma once
#include "../BenchmarkCommon.h"

class BenchPage30_PrequelHotPaths : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "31: PREQUEL HOT PATHS"; }
    const char* getConsoleHeader() const override { return "PREQUEL _3 BG & _1 CLUSTERING"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 4> _results;
};
