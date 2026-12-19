#pragma once
#include "../BenchmarkCommon.h"

class BenchPage29_RngCompare : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "30: FASTRNG VS ARDUINO"; }
    const char* getConsoleHeader() const override { return "FASTRNG VS ARDUINO random()"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results;
};
