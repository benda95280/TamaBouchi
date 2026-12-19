#include "BenchPage28_LotA_MasksMath.h"
#include "../../../GlobalMappings.h"
#include "../../../DebugUtils.h"
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cmath>
#include <cstring>
#include <memory>

namespace {
    constexpr int FB_SIZE = (SCREEN_WIDTH * SCREEN_HEIGHT) / 8;
    constexpr int FADE_CHUNK_SIZE = 2;
    constexpr int FADE_W_CHUNKS = SCREEN_WIDTH / FADE_CHUNK_SIZE;   // 64
    constexpr int FADE_H_CHUNKS = SCREEN_HEIGHT / FADE_CHUNK_SIZE;  // 32
    constexpr int FADE_TOTAL_CHUNKS = FADE_W_CHUNKS * FADE_H_CHUNKS; // 2048
    constexpr int FADE_MASK_BYTES = (FADE_TOTAL_CHUNKS + 7) / 8;     // 256

    inline void clearAligned2x2Buf(uint8_t* buf, int logX, int logY) {
        if (!buf || logX < 0 || logX + 1 >= SCREEN_WIDTH || logY < 0 || logY + 1 >= SCREEN_HEIGHT) return;
        const int physX = (SCREEN_WIDTH - 1) - logX;
        const int physYNext = (SCREEN_HEIGHT - 1) - (logY + 1);
        const int page = physYNext >> 3;
        const uint8_t invMask = static_cast<uint8_t>(~(3u << (physYNext & 7)));
        uint8_t* p = buf + page * SCREEN_WIDTH + (physX - 1);
        p[0] &= invMask;
        p[1] &= invMask;
    }

    __attribute__((noinline)) void fadeBitScan(uint8_t* fb, const uint8_t* mask) {
        for (int yc = 0; yc < FADE_H_CHUNKS; ++yc) {
            const int logY = yc * FADE_CHUNK_SIZE;
            const int rowOffset = yc * FADE_W_CHUNKS;
            for (int xc = 0; xc < FADE_W_CHUNKS; ++xc) {
                const int idx = rowOffset + xc;
                if ((mask[idx >> 3] & (1u << (idx & 7))) != 0u) {
                    clearAligned2x2Buf(fb, xc * FADE_CHUNK_SIZE, logY);
                }
            }
        }
    }

    __attribute__((noinline)) void fadeByteSkip(uint8_t* fb, const uint8_t* mask) {
        for (int yc = 0; yc < FADE_H_CHUNKS; ++yc) {
            const int logY = yc * FADE_CHUNK_SIZE;
            const int rowOffset = yc * FADE_W_CHUNKS;
            for (int xc = 0; xc < FADE_W_CHUNKS; ) {
                const int bitIdx = rowOffset + xc;
                if ((bitIdx & 7) == 0 && xc + 8 <= FADE_W_CHUNKS && mask[bitIdx >> 3] == 0u) {
                    xc += 8;
                    continue;
                }
                if ((mask[bitIdx >> 3] & (1u << (bitIdx & 7))) != 0u) {
                    clearAligned2x2Buf(fb, xc * FADE_CHUNK_SIZE, logY);
                }
                ++xc;
            }
        }
    }

    __attribute__((noinline)) bool angleCheckFmodf(float newAngle, float lastAngle, float minRad) {
        float diff = fmodf(newAngle - lastAngle + PI_F, TWO_PI_F);
        if (diff < 0.0f) diff += TWO_PI_F;
        return fabsf(diff - PI_F) >= minRad;
    }

    inline float normalizeAngleLocal(float angle) {
        while (angle <= -PI_F) angle += TWO_PI_F;
        while (angle > PI_F) angle -= TWO_PI_F;
        return angle;
    }

    __attribute__((noinline)) bool angleCheckNormalize(float newAngle, float lastAngle, float minRad) {
        return fabsf(normalizeAngleLocal(newAngle - lastAngle)) >= minRad;
    }

    __attribute__((noinline)) void concatStrcat(char* out, size_t size, const char* const* parts, size_t count) {
        out[0] = '\0';
        size_t pos = 0;
        for (size_t i = 0; i < count; ++i) {
            if (i > 0) {
                const char* sep = ", ";
                const size_t sepLen = strlen(sep);
                if (pos + sepLen < size) {
                    strcat(out + pos, sep);
                    pos += sepLen;
                } else break;
            }
            const size_t len = strlen(parts[i]);
            if (pos + len < size) {
                strcat(out + pos, parts[i]);
                pos += len;
            } else break;
        }
    }

    __attribute__((noinline)) void concatMemcpy(char* out, size_t size, const char* const* parts, size_t count) {
        out[0] = '\0';
        size_t pos = 0;
        for (size_t i = 0; i < count; ++i) {
            if (i > 0) {
                static constexpr char sep[] = ", ";
                static constexpr size_t sepLen = sizeof(sep) - 1;
                if (pos + sepLen < size) {
                    memcpy(out + pos, sep, sepLen);
                    pos += sepLen;
                    out[pos] = '\0';
                } else break;
            }
            const size_t len = strlen(parts[i]);
            if (pos + len < size) {
                memcpy(out + pos, parts[i], len);
                pos += len;
                out[pos] = '\0';
            } else break;
        }
    }
}

void BenchPage28_LotA_MasksMath::run(const BenchmarkTestData& data) {
    auto fbA = std::make_unique<uint8_t[]>(FB_SIZE);
    auto fbB = std::make_unique<uint8_t[]>(FB_SIZE);
    auto mask = std::make_unique<uint8_t[]>(FADE_MASK_BYTES);
    if (!fbA || !fbB || !mask) {
        debugPrint(DebugFeature::SYSTEM, "  [Verify] BenchPage28 alloc failed!");
        return;
    }

    // Sparse fade mask (~15% active chunks, early stage of fade-out)
    memset(mask.get(), 0, FADE_MASK_BYTES);
    for (int b = 0; b < FADE_MASK_BYTES; b += 6) {
        mask[static_cast<size_t>(b)] = 0x29u;
    }

    constexpr int FADE_ITERS = 300;
    memset(fbA.get(), 0xFF, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FADE_ITERS; ++i) {
            fadeBitScan(fbA.get(), mask.get());
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[0] = { "Fade Bit", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / FADE_ITERS, 1.0f };
    }
    memset(fbB.get(), 0xFF, FB_SIZE);
    {
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < FADE_ITERS; ++i) {
            fadeByteSkip(fbB.get(), mask.get());
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / FADE_ITERS;
        _results[1] = { "Fade Byte", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[0].avgCycles / cyc };
    }
    const size_t fadeDiffs = benchDiffBytes(fbA.get(), fbB.get(), FB_SIZE);

    // 2. Angle constraint: fmodf vs normalizeAngle
    constexpr int ANG_ITERS = 4000;
    constexpr float minRad = 25.0f * DEG_TO_RAD_F;
    uint32_t angMismatches = 0;
    for (int i = 0; i < BenchmarkTestData::TEST_SAMPLES; ++i) {
        const float a1 = data.testAngles[static_cast<size_t>(i)] - PI_F;
        const float a2 = data.testAngles[static_cast<size_t>((i + 73) & 255)] - PI_F;
        if (angleCheckFmodf(a1, a2, minRad) != angleCheckNormalize(a1, a2, minRad)) {
            ++angMismatches;
        }
    }
    _results[2] = runBenchmark<uint32_t>("Ang Fmodf", ANG_ITERS, ANG_ITERS, 0.0f, [&](int i) {
        const float a1 = data.testAngles[static_cast<size_t>(i & 255)] - PI_F;
        const float a2 = data.testAngles[static_cast<size_t>((i + 73) & 255)] - PI_F;
        return angleCheckFmodf(a1, a2, minRad) ? 1u : 0u;
    });
    _results[3] = runBenchmark<uint32_t>("Ang Norm", ANG_ITERS, ANG_ITERS, _results[2].avgCycles, [&](int i) {
        const float a1 = data.testAngles[static_cast<size_t>(i & 255)] - PI_F;
        const float a2 = data.testAngles[static_cast<size_t>((i + 73) & 255)] - PI_F;
        return angleCheckNormalize(a1, a2, minRad) ? 1u : 0u;
    });

    // 3. WeatherManager::getActiveEffectsString: strcat vs memcpy
    constexpr int STR_ITERS = 2000;
    static constexpr const char* EFFECTS[4] = { "Heavy Rain", "Windy", "Storm", "Fog" };
    char bufA[64]{};
    char bufB[64]{};
    {
        volatile uint32_t sink = 0;
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < STR_ITERS; ++i) {
            concatStrcat(bufA, sizeof(bufA), EFFECTS, 4);
            sink += static_cast<uint32_t>(bufA[0]);
            asm volatile("" : "+r"(sink));
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        _results[4] = { "Eff Strcat", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        static_cast<float>(diff) / STR_ITERS, 1.0f };
    }
    {
        volatile uint32_t sink = 0;
        const int64_t startUs = esp_timer_get_time();
        const uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < STR_ITERS; ++i) {
            concatMemcpy(bufB, sizeof(bufB), EFFECTS, 4);
            sink += static_cast<uint32_t>(bufB[0]);
            asm volatile("" : "+r"(sink));
        }
        const uint32_t diff = esp_cpu_get_cycle_count() - startCycles;
        const float cyc = static_cast<float>(diff) / STR_ITERS;
        _results[5] = { "Eff Memcpy", static_cast<uint32_t>(esp_timer_get_time() - startUs),
                        cyc, _results[4].avgCycles / cyc };
    }

    debugPrintf(DebugFeature::SYSTEM,
                "  [Verify] Fade diffs=%lu | Ang mismatches=%lu | Str match=%s\r\n",
                static_cast<unsigned long>(fadeDiffs),
                static_cast<unsigned long>(angMismatches),
                (strcmp(bufA, bufB) == 0) ? "OK" : "DIFF");
}
