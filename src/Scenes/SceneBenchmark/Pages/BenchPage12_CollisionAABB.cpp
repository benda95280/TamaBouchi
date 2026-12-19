#include "BenchPage12_CollisionAABB.h"
#include "../../../Helper/Geometry.h"
#include <cmath>
#include <algorithm>

bool BenchPage12_CollisionAABB::aabb_Branching(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return Geometry::checkAABB(ax, ay, aw, ah, bx, by, bw, bh);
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

    constexpr float kDiv = static_cast<float>(BenchmarkTestData::BENCH_ITERATIONS);
    _results[0] = runBenchmark<uint32_t>("Branching AABB", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) -> uint32_t {
        int s = i & 255;
        return aabb_Branching(data.testVecX[s] + 50.0f, data.testVecY[s] + 25.0f, 10.0f, 10.0f, ox[0], oy[0], ow[0], oh[0]);
    });
    _results[1] = runBenchmark<uint32_t>("Branchless AND", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles, [&](int i) -> uint32_t {
        int s = i & 255;
        return aabb_Branchless(data.testVecX[s] + 50.0f, data.testVecY[s] + 25.0f, 10.0f, 10.0f, ox[0], oy[0], ow[0], oh[0]);
    });
    _results[2] = runBenchmark<uint32_t>("SIMD Quad(1v4)", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[0].avgCycles * 4.0f, [&](int i) -> uint32_t {
        int s = i & 255;
        return aabb_QuadSIMD(data.testVecX[s] + 50.0f, data.testVecY[s] + 25.0f, 10.0f, 10.0f, ox, oy, ow, oh);
    });
    _results[3] = runBenchmark<uint32_t>("Circle-Box Std", BenchmarkTestData::BENCH_ITERATIONS, kDiv, 0.0f, [&](int i) -> uint32_t {
        int s = i & 255;
        return circleBox_Hypot(data.testVecX[s] + 50.0f, data.testVecY[s] + 25.0f, 5.0f, ox[0], oy[0], ow[0], oh[0]);
    });
    _results[4] = runBenchmark<uint32_t>("Circle-Box FPU", BenchmarkTestData::BENCH_ITERATIONS, kDiv, _results[3].avgCycles, [&](int i) -> uint32_t {
        int s = i & 255;
        return circleBox_FastFPU(data.testVecX[s] + 50.0f, data.testVecY[s] + 25.0f, 5.0f, ox[0], oy[0], ow[0], oh[0]);
    });
}