#pragma once
#include "../BenchmarkCommon.h"

class BenchPage31_AuditOpts : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "32: AUDIT OPTS A"; }
    const char* getConsoleHeader() const override { return "NOISE1D / OBJINIT / VCOL8 HOIST"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 6> _results;
};
