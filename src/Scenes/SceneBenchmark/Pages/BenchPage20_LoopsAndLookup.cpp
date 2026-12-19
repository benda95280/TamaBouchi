#include "BenchPage20_LoopsAndLookup.h"
#include "../../../DebugUtils.h"
#include "../../../Helper/Geometry.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cstring>

namespace {
    struct BenchParticle { float x, y, vx, vy; };

    __attribute__((noinline)) float stepParticlesLinear(BenchParticle* pool, uint32_t activeMask, float dtFactor) {
        float sum = 0.0f;
        for (int i = 0; i < 30; ++i) {
            if (!(activeMask & (1UL << i))) continue;
            pool[i].x += pool[i].vx * dtFactor;
            pool[i].y += pool[i].vy * dtFactor;
            sum += pool[i].x + pool[i].y;
        }
        return sum;
    }

    __attribute__((noinline)) float stepParticlesCTZ(BenchParticle* pool, uint32_t activeMask, float dtFactor) {
        float sum = 0.0f;
        uint32_t m = activeMask;
        while (m) {
            int i = __builtin_ctz(m);
            m &= (m - 1u);
            pool[i].x += pool[i].vx * dtFactor;
            pool[i].y += pool[i].vy * dtFactor;
            sum += pool[i].x + pool[i].y;
        }
        return sum;
    }

    struct NameEntry { const char* name; uint8_t id; };
    constexpr NameEntry LINEAR_MAP[20] = {
        {"MASTER", 0}, {"ALL", 0}, {"ANIMATOR", 1}, {"GAME_STATS", 2}, {"DIALOG_BOX", 3},
        {"PATH_GENERATOR", 4}, {"CHARACTER_MANAGER", 5}, {"SCENES", 6}, {"WIFI_MANAGER", 7},
        {"SLEEP_CONTROLLER", 8}, {"HARDWARE_INPUT", 9}, {"SYSTEM", 10}, {"EFFECTS_MANAGER", 11},
        {"WEATHER", 12}, {"PARTICLE_SYSTEM", 13}, {"TASK", 14}, {"DEEP_SLEEP", 15},
        {"U8G2_WEBSTREAM", 16}, {"STREAMER", 16}, {"EDGE", 17}
    };
    constexpr const char* DIRECT_MAP[18] = {
        "MASTER", "ANIMATOR", "GAME_STATS", "DIALOG_BOX", "PATH_GENERATOR", "CHARACTER_MANAGER",
        "SCENES", "WIFI_MANAGER", "SLEEP_CONTROLLER", "HARDWARE_INPUT", "SYSTEM", "EFFECTS_MANAGER",
        "WEATHER", "PARTICLE_SYSTEM", "TASK", "DEEP_SLEEP", "U8G2_WEBSTREAM", "EDGE"
    };

    __attribute__((noinline)) const char* lookupNameLinear(uint8_t feat) {
        for (size_t i = 0; i < 20; ++i) {
            if (LINEAR_MAP[i].id == feat) return LINEAR_MAP[i].name;
        }
        return "UNKNOWN";
    }

    __attribute__((noinline)) const char* lookupNameO1(uint8_t feat) {
        return (feat < 18) ? DIRECT_MAP[feat] : "UNKNOWN";
    }

    struct BenchPipe {
        float x, width, gapY, gapHeight, hazardH;
        bool hasTopHazard, hasBottomHazard;
    };

    __attribute__((noinline)) bool collideCurrent(const BenchPipe& p, const Geometry::Rect& bird) {
        if (bird.intersects({p.x, 0.0f, p.width, p.gapY})) return true;
        if (bird.intersects({p.x, p.gapY + p.gapHeight, p.width, 64.0f - (p.gapY + p.gapHeight)})) return true;
        if (p.hasTopHazard && bird.intersects({p.x, p.gapY - p.hazardH, p.width, p.hazardH})) return true;
        if (p.hasBottomHazard && bird.intersects({p.x, p.gapY + p.gapHeight, p.width, p.hazardH})) return true;
        return false;
    }

    __attribute__((noinline)) bool collideEarlyX(const BenchPipe& p, const Geometry::Rect& bird) {
        if (bird.x + bird.w <= p.x || bird.x >= p.x + p.width) return false;
        if (bird.y < p.gapY) return true;
        if (bird.y + bird.h > p.gapY + p.gapHeight) return true;
        if (p.hasTopHazard && bird.y < p.gapY && (p.gapY - p.hazardH) < bird.y + bird.h && bird.y < p.gapY) return true;
        if (p.hasBottomHazard && (p.gapY + p.gapHeight) < bird.y + bird.h && bird.y < (p.gapY + p.gapHeight + p.hazardH)) return true;
        return false;
    }
}

void BenchPage20_LoopsAndLookup::run(const BenchmarkTestData& data) {
    // 1. ParticleSystem 30-slot linear scan vs __builtin_ctz (3/30 active bits)
    std::array<BenchParticle, 30> poolA{};
    std::array<BenchParticle, 30> poolB{};
    for (int i = 0; i < 30; ++i) {
        poolA[i] = {static_cast<float>(i), static_cast<float>(i * 2), 0.25f, -0.125f};
        poolB[i] = poolA[i];
    }
    constexpr uint32_t ACTIVE_MASK = (1UL << 2) | (1UL << 11) | (1UL << 26);

    float sumA = 0.0f, sumB = 0.0f;
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += stepParticlesLinear(poolA.data(), ACTIVE_MASK, 1.0f);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        sumA = sink;
        _results[0] = { "Part 30Scan", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }
    {
        volatile float sink = 0.0f;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            sink += stepParticlesCTZ(poolB.data(), ACTIVE_MASK, 1.0f);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        sumB = sink;
        float optCyc = static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS;
        _results[1] = { "Part CTZ", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[0].avgCycles / optCyc };
    }

    // 2. DebugUtils feature name linear scan vs O(1) array index
    int lutMismatch = 0;
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            const char* n = lookupNameLinear(static_cast<uint8_t>(i % 18));
            sink += static_cast<uint8_t>(n[0]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "DbgMap Scan", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            const char* n = lookupNameO1(static_cast<uint8_t>(i % 18));
            sink += static_cast<uint8_t>(n[0]);
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS;
        _results[3] = { "DbgMap O(1)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[2].avgCycles / optCyc };
    }
    for (uint8_t f = 0; f < 19; ++f) {
        if (strcmp(lookupNameLinear(f), lookupNameO1(f)) != 0) ++lutMismatch;
    }

    // 3. Pipe collision: 4 pipes per frame, bird only near ~1
    BenchPipe pipes[4] = {
        {10.0f, 14.0f, 18.0f, 22.0f, 4.0f, true, true},
        {45.0f, 14.0f, 24.0f, 22.0f, 4.0f, false, true},
        {80.0f, 14.0f, 12.0f, 22.0f, 4.0f, true, false},
        {115.0f, 14.0f, 20.0f, 22.0f, 4.0f, true, true}
    };
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            const BenchPipe& p = pipes[i & 3];
            Geometry::Rect bird{24.0f, 24.0f + (data.testVecY[i & 255] * 0.25f), 10.0f, 8.0f};
            if (collideCurrent(p, bird)) sink = sink + 1u;
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Pipe 4xAABB", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            const BenchPipe& p = pipes[i & 3];
            Geometry::Rect bird{24.0f, 24.0f + (data.testVecY[i & 255] * 0.25f), 10.0f, 8.0f};
            if (collideEarlyX(p, bird)) sink = sink + 1u;
            asm volatile("" : "+r"(sink));
        }
        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        float optCyc = static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS;
        _results[5] = { "Pipe EarlyX", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        optCyc, _results[4].avgCycles / optCyc };
    }
    int colMismatch = 0;
    for (int x = 0; x < 128; x += 2) {
        for (int y = 0; y < 56; y += 2) {
            Geometry::Rect bird{static_cast<float>(x), static_cast<float>(y), 10.0f, 8.0f};
            for (const auto& p : pipes) {
                if (collideCurrent(p, bird) != collideEarlyX(p, bird)) ++colMismatch;
            }
        }
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] PartSumDiff=%.2e | DbgMismatch=%d | PipeMismatch=%d\r\n",
                static_cast<double>(fabsf(sumA - sumB)),
                lutMismatch,
                colMismatch);
}
