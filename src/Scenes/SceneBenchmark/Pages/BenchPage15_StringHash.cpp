#include "BenchPage15_StringHash.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cstring>

static const char* const SCENE_NAMES[16] = {
    "BOOT", "MAIN", "STATS", "PARAMS", "ACTIONS", "SLEEPING", "FLAPPY_GAME", "PLAY_MENU",
    "EFFECTS_TEST", "LANGUAGE_SELECT_PREQUEL", "PREQUEL_STAGE_1", "PREQUEL_STAGE_2",
    "PREQUEL_STAGE_3", "PREQUEL_STAGE_4", "BENCHMARK", "UNKNOWN_SCENE"
};

int BenchPage15_StringHash::lookup_Strcmp(const char* name) {
    for (int i = 0; i < 16; ++i) {
        if (strcmp(name, SCENE_NAMES[i]) == 0) return i;
    }
    return -1;
}

int BenchPage15_StringHash::lookup_StringView(std::string_view name) {
    for (int i = 0; i < 16; ++i) {
        if (name == SCENE_NAMES[i]) return i;
    }
    return -1;
}

int BenchPage15_StringHash::lookup_Fnv1a(std::string_view name) {
    uint32_t hash = 0x811c9dc5;
    for (char c : name) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 0x01000193;
    }

    switch (hash) {
        case fnv1a_32("BOOT"): return 0;
        case fnv1a_32("MAIN"): return 1;
        case fnv1a_32("STATS"): return 2;
        case fnv1a_32("PARAMS"): return 3;
        case fnv1a_32("ACTIONS"): return 4;
        case fnv1a_32("SLEEPING"): return 5;
        case fnv1a_32("FLAPPY_GAME"): return 6;
        case fnv1a_32("PLAY_MENU"): return 7;
        case fnv1a_32("EFFECTS_TEST"): return 8;
        case fnv1a_32("LANGUAGE_SELECT_PREQUEL"): return 9;
        case fnv1a_32("PREQUEL_STAGE_1"): return 10;
        case fnv1a_32("PREQUEL_STAGE_2"): return 11;
        case fnv1a_32("PREQUEL_STAGE_3"): return 12;
        case fnv1a_32("PREQUEL_STAGE_4"): return 13;
        case fnv1a_32("BENCHMARK"): return 14;
        default: return -1;
    }
}

int BenchPage15_StringHash::lookup_Murmur3(std::string_view name) {
    uint32_t h = 0x9747b28c;
    for (char c : name) {
        uint32_t k = static_cast<uint8_t>(c);
        k *= 0xcc9e2d51;
        k = (k << 15) | (k >> 17);
        k *= 0x1b873593;
        h ^= k;
        h = (h << 13) | (h >> 19);
        h = h * 5 + 0xe6546b64;
    }
    return h & 15;
}

int BenchPage15_StringHash::lookup_CompileFnv1a(std::string_view name) {
    return lookup_Fnv1a(name);
}

void BenchPage15_StringHash::run(const BenchmarkTestData& data) {
    // 1. Linear strcmp (BASELINE)
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += lookup_Strcmp(SCENE_NAMES[i & 15]);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Linear strcmp", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Linear std::string_view
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += lookup_StringView(SCENE_NAMES[i & 15]);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "string_view ==", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. FNV-1a Hash + Switch
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += lookup_Fnv1a(SCENE_NAMES[i & 15]);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "FNV-1a Switch", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. Murmur3 Hash
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += lookup_Murmur3(SCENE_NAMES[i & 15]);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "Murmur3-32b", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 5. Compile-time FNV-1a
    {
        volatile int sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += lookup_CompileFnv1a(SCENE_NAMES[i & 15]);
            asm volatile("" : "+r"(sink));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Const FNV-1a", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}