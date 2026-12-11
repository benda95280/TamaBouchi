#pragma once
#include "../BenchmarkCommon.h"

class BenchPage13_FastItoa : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "14/16: FAST ITOA JSON"; }
    const char* getConsoleHeader() const override { return "[14/16: INTEGER TO STRING (JSON)]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 4> _results;

    static size_t format_snprintf(char* dst, uint32_t val);
    static size_t format_itoa_std(char* dst, uint32_t val);
    static size_t format_itoa_LUT2(char* dst, uint32_t val);
    static size_t format_to_chars(char* dst, uint32_t val);
};