#ifndef PATH_GENERATOR_H
#define PATH_GENERATOR_H

#include "FastNoiseLite.h" // <-- Corrected include path
#include <array>
#include <Arduino.h> // For random()
#include <cstddef>
#include <cstdint>  // For int16_t
#include "GlobalMappings.h"

// --- Define PathPoint Struct HERE ---
struct PathPoint {
    int16_t x;
    int16_t y;
};
// --- End PathPoint Definition ---

static constexpr size_t MAX_PATH_POINTS = 32;

struct FixedPath {
    std::array<PathPoint, MAX_PATH_POINTS> points{};
    uint8_t count = 0;

    void clear() { count = 0; }
    [[nodiscard]] bool empty() const { return count == 0; }
    [[nodiscard]] size_t size() const { return count; }
    void push_back(const PathPoint& p) {
        if (count < MAX_PATH_POINTS) points[count++] = p;
    }
    const PathPoint& operator[](size_t i) const { return points[i]; }
    const PathPoint& back() const { return points[count - 1]; }
};


// --- Path Generation Configuration ---
struct PathGenConfig {
    int minPoints = 15;
    int maxPoints = 25;
    float minStepDistance = 15.0f;
    float maxStepDistance = 40.0f;
    float minAngleDegrees = 30.0f;
    float noiseScale = 0.06f;
    int offscreenMargin = 10;
    int clampMargin = 30;
    unsigned long baseDurationMs = 6000;
    float durationPerPixel = 25.0f;
    unsigned long minDurationMs = 5000;
    unsigned long maxDurationMs = 25000;
    int maxGenAttemptsPerPoint = 30;
    float angleNudgeRad = 15.0f * DEG_TO_RAD_F;
    float returnToCenterBias = 0.4f; // 0.0 to 1.0
    float returnToCenterNudge = 0.2f; // 0.0 to 1.0
};


class PathGenerator {
public:
    PathGenerator(); // Constructor can initialize noise

    // Generates a dynamic path based on noise
    [[nodiscard]] bool generateFlyingPath(FixedPath& outPath,
                            unsigned long& estimatedDurationMs,
                            int screenW, int screenH,
                            const PathGenConfig& config = PathGenConfig()); // Use default config if none provided

private:
    FastNoiseLite _noise;

    // --- Internal Math/Geometry Helpers ---
    // (Moved from _1AwakeningSparkScene)
    float normalizeAngle(float angle);
    float blendAngles(float angle1, float angle2, float weight2);
    bool checkPathAngleConstraint(float newAngle, float lastAngle,
                                 const FixedPath& currentPath,
                                 const PathGenConfig& config);
    void clampPointToBoundary(PathPoint& point, int margin, int screenW, int screenH);
};

#endif // PATH_GENERATOR_H