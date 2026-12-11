#include "BenchPage12_CollisionAABB.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <algorithm>

bool BenchPage12_CollisionAABB::aabb_Branching(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

bool BenchPage12_CollisionAABB::aabb_Branchless(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    uint32_t c1 = (ax < bx + bw);
    uint32_t c2 = (ax + aw > bx);
    uint32_t c3 = (ay < by + bh);
    uint32_t c4 = (ay + ah > by);
    return (c1 & c2 & c3 & c4) != 0;
}

uint32_t BenchPage12_CollisionAABB::aabb_QuadSIMD(float px, float py, float pw, float ph,
                                                 const float* ox, const float* oy, const float* ow, const float* oh) {
    uint32_t hitMask = 0;
    for (int i = 0; i < 4; ++i) {
        bool hit = (px < ox[i] + ow[i]) & (px + pw > ox[i]) & (py < oy[i] + oh[i]) & (py + ph > oy[i]);
        hitMask |= (hit << i);
    }
    return hitMask;
}

bool BenchPage12_CollisionAABB::circleBox_Hypot(float cx, float cy, float cr, float bx, float by, float bw, float bh) {
    float nearestX = std::max(bx, std::min(cx, bx + bw));
    float nearestY = std::max(by, std::min(cy, by + bh));
    float deltaX = cx - nearestX;
    float deltaY = cy - nearestY;
    return (deltaX * deltaX + deltaY * deltaY) < (cr * cr);
}

bool BenchPage12_CollisionAABB::circleBox_FastFPU(float cx, float cy, float cr, float bx, float by, float bw, float bh) {
    float nearestX = std::max(bx, std::min(cx, bx + bw));
    float nearestY = std::max(by, std::min(cy, by + bh));
    float deltaX = cx - nearestX;
    float deltaY = cy - nearestY;
    float distSq = deltaX * deltaX + deltaY * deltaY;
    return distSq < (cr * cr);
}

void BenchPage12_CollisionAABB::run(const BenchmarkTestData& data) {
    float ox[4] = { 10.0f, 30.0f, 50.0f, 70.0f };
    float oy[4] = { 10.0f, 20.0f, 15.0f, 40.0f };
    float ow[4] = { 15.0f, 12.0f, 10.0f, 20.0f };
    float oh[4] = { 20.0f, 25.0f, 30.0f, 15.0f };

    // 1. Branching AABB (BASELINE)
    {
        volatile uint32_t hits = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int s = i & 255;
            float px = data.testVecX[s] + 50.0f;
            float py = data.testVecY[s] + 25.0f;
            hits += aabb_Branching(px, py, 10.0f, 10.0f, ox[0], oy[0], ow[0], oh[0]);
            asm volatile("" : "+r"(hits));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Branching AABB", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 2. Branchless AABB
    {
        volatile uint32_t hits = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int s = i & 255;
            float px = data.testVecX[s] + 50.0f;
            float py = data.testVecY[s] + 25.0f;
            hits += aabb_Branchless(px, py, 10.0f, 10.0f, ox[0], oy[0], ow[0], oh[0]);
            asm volatile("" : "+r"(hits));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[1] = { "Branchless AND", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[0].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 3. SIMD Quad AABB (1 vs 4)
    {
        volatile uint32_t hits = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int s = i & 255;
            float px = data.testVecX[s] + 50.0f;
            float py = data.testVecY[s] + 25.0f;
            hits += aabb_QuadSIMD(px, py, 10.0f, 10.0f, ox, oy, ow, oh);
            asm volatile("" : "+r"(hits));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[2] = { "SIMD Quad(1v4)", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, (_results[0].avgCycles * 4.0f) / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }

    // 4. Circle-Box (Hypot / Sqrt)
    {
        volatile uint32_t hits = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int s = i & 255;
            float cx = data.testVecX[s] + 50.0f;
            float cy = data.testVecY[s] + 25.0f;
            hits += circleBox_Hypot(cx, cy, 5.0f, ox[0], oy[0], ow[0], oh[0]);
            asm volatile("" : "+r"(hits));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[3] = { "Circle-Box Std", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, 1.0f };
    }

    // 5. Circle-Box (Fast FPU)
    {
        volatile uint32_t hits = 0;
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();

        for (int i = 0; i < BenchmarkTestData::BENCH_ITERATIONS; ++i) {
            int s = i & 255;
            float cx = data.testVecX[s] + 50.0f;
            float cy = data.testVecY[s] + 25.0f;
            hits += circleBox_FastFPU(cx, cy, 5.0f, ox[0], oy[0], ow[0], oh[0]);
            asm volatile("" : "+r"(hits));
        }

        uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Circle-Box FPU", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS, _results[3].avgCycles / (static_cast<float>(diff) / BenchmarkTestData::BENCH_ITERATIONS) };
    }
}