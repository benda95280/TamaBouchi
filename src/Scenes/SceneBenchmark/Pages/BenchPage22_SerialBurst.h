#pragma once

#include "../BenchmarkCommon.h"
#include <array>

class SerialForwarder;

class BenchPage22_SerialBurst : public IBenchmarkPage {
public:
    void setSerialForwarder(SerialForwarder* sf) { _serial = sf; }

    const char* getTitle() const override { return "P23: SER BURST"; }
    const char* getConsoleHeader() const override { return "=== PAGE 23: SERIALFORWARDER BURST & DROP TEST ==="; }

    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    SerialForwarder* _serial = nullptr;
    std::array<BenchResult, 4> _results{};
};
