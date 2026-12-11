#pragma once
#include "../BenchmarkCommon.h"
#include <string_view>

class BenchPage15_StringHash : public IBenchmarkPage {
public:
    const char* getTitle() const override { return "16/16: STRING / DICT HASH"; }
    const char* getConsoleHeader() const override { return "[16/16: STRING & DICT LOOKUP]"; }
    void run(const BenchmarkTestData& data) override;
    const BenchResult* getResults() const override { return _results.data(); }
    size_t getResultCount() const override { return _results.size(); }

private:
    std::array<BenchResult, 5> _results;

    static int lookup_Strcmp(const char* name);
    static int lookup_StringView(std::string_view name);
    static int lookup_Fnv1a(std::string_view name);
    static int lookup_Murmur3(std::string_view name);
    static int lookup_CompileFnv1a(std::string_view name);

    static constexpr uint32_t fnv1a_32(std::string_view str) {
        uint32_t hash = 0x811c9dc5;
        for (char c : str) {
            hash ^= static_cast<uint8_t>(c);
            hash *= 0x01000193;
        }
        return hash;
    }
};