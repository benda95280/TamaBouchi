#include "PathGenerator.h"
#include "TrigUtils.h"
#include <cmath>     // For trig, sqrt, abs, round, fmod
#include <algorithm> // For std::min/max
#include "../DebugUtils.h" // Include debug utilities
#include "../GlobalMappings.h"

PathGenerator::PathGenerator() {
    // Initialize noise generator defaults
    _noise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    // Frequency and seed can be set per-generation if needed, or keep defaults
    _noise.SetFrequency(0.05f);
    _noise.SetSeed(esp_random());
}

// --- Math Helpers (from _1AwakeningSparkScene) ---
float PathGenerator::normalizeAngle(float angle) {
    while (angle <= -PI_F) angle += TWO_PI_F;
    while (angle > PI_F) angle -= TWO_PI_F;
    return angle;
}

float PathGenerator::blendAngles(float angle1, float angle2, float weight2) {
    angle1 = normalizeAngle(angle1);
    angle2 = normalizeAngle(angle2);
    float diff = normalizeAngle(angle2 - angle1);
    return normalizeAngle(angle1 + diff * weight2);
}

bool PathGenerator::checkPathAngleConstraint(float newAngle, float lastAngle,
                                            const FixedPath& currentPath,
                                            const PathGenConfig& config) {
    if (currentPath.size() < 2) return true; // No constraint for the first segment
    float minAngleRad = config.minAngleDegrees * DEG_TO_RAD_F;
    if (minAngleRad <= 0.0f) return true; // Constraint disabled

    // Calculate the absolute difference, handling wrap-around PI_F / -PI_F without fmodf
    float actualTurnAngle = fabsf(normalizeAngle(newAngle - lastAngle));
    return actualTurnAngle >= minAngleRad;
}

void PathGenerator::clampPointToBoundary(PathPoint& point, int margin, int screenW, int screenH) {
    int minX = -margin;
    int maxX = screenW + margin;
    int minY = -margin;
    int maxY = screenH + margin;

    // Explicitly cast point members to int for comparison if necessary,
    // though std::max/min with int and int16_t should be okay usually.
    // Casting result back to int16_t.
    point.x = (int16_t)std::max(minX, std::min(maxX, (int)point.x));
    point.y = (int16_t)std::max(minY, std::min(maxY, (int)point.y));
}

// --- Path Generation Logic (adapted from _1AwakeningSparkScene) ---
bool PathGenerator::generateFlyingPath(FixedPath& outPath,
                                      unsigned long& estimatedDurationMs,
                                      int screenW, int screenH,
                                      const PathGenConfig& config) {
    outPath.clear();
    _noise.SetSeed(esp_random()); // Use a new seed each time

    FastRNG& rng = FastRNG::fallback();
    int targetPointsThisPath = rng.next(config.minPoints, config.maxPoints + 1);
    debugPrintf(DebugFeature::PATH_GENERATOR, "PathGen Start: Target %d points. MinAngle=%.1f deg\r\n",
                targetPointsThisPath, static_cast<double>(config.minAngleDegrees));

    PathPoint currentPoint;
    int startEdge = rng.next(4);
    switch (startEdge) {
        case 0: currentPoint = { (int16_t)rng.next(0, screenW), (int16_t)(-config.offscreenMargin) }; break;
        case 1: currentPoint = { (int16_t)rng.next(0, screenW), (int16_t)(screenH + config.offscreenMargin) }; break;
        case 2: currentPoint = { (int16_t)(-config.offscreenMargin), (int16_t)rng.next(0, screenH) }; break;
        default: currentPoint = { (int16_t)(screenW + config.offscreenMargin), (int16_t)rng.next(0, screenH) }; break;
    }
    outPath.push_back(currentPoint);
    debugPrintf(DebugFeature::PATH_GENERATOR, "  Point 0: Start (%d, %d)\r\n", currentPoint.x, currentPoint.y);

    float centerX = screenW / 2.0f;
    float centerY = screenH / 2.0f;
    float lastAngle = TrigUtils::fastAtan2(centerY - currentPoint.y, centerX - currentPoint.x);
    float totalDistance = 0;
    int totalAttempts = 0;

    for (int i = 0; i < targetPointsThisPath; ++i) {
        bool pointFound = false;
        for (int attempt = 1; attempt <= config.maxGenAttemptsPerPoint; ++attempt) {
            totalAttempts++;

            // Get noise value - Use a consistent noise scale
            float noiseVal = _noise.GetNoise(currentPoint.x * config.noiseScale, currentPoint.y * config.noiseScale);
            float angleDelta = noiseVal * PI_F; // Noise determines angle change magnitude/direction

            // Calculate step distance
            float stepDistance = rng.nextFloat(config.minStepDistance, config.maxStepDistance);

            // Calculate potential next angle
            float potentialNextAngle = normalizeAngle(lastAngle + angleDelta);

            // Check if point is way outside boundaries and bias towards center if needed
            bool forceReturn = currentPoint.x < -config.clampMargin || currentPoint.x > screenW + config.clampMargin ||
                               currentPoint.y < -config.clampMargin || currentPoint.y > screenH + config.clampMargin;

            if (forceReturn) {
                float angleToCenter = TrigUtils::fastAtan2(centerY - currentPoint.y, centerX - currentPoint.x);
                // Blend current direction with direction towards center
                float biasWeight = config.returnToCenterBias + rng.nextFloat(0.0f, config.returnToCenterNudge);
                potentialNextAngle = blendAngles(potentialNextAngle, angleToCenter, biasWeight);
                stepDistance *= 0.9f; // Slightly reduce step when returning
                // Fix potential std::max issue by casting
                stepDistance = std::max((float)config.minStepDistance, stepDistance);
                // debugPrintf(DebugFeature::PATH_GENERATOR, "    Forcing return. Bias: %.2f", biasWeight);
            }

            // --- Angle Constraint Check and Correction ---
            bool angleOk = checkPathAngleConstraint(potentialNextAngle, lastAngle, outPath, config);

            if (!angleOk) {
                 // Try nudging slightly first
                float nudgedAngle1 = normalizeAngle(potentialNextAngle + config.angleNudgeRad);
                if (checkPathAngleConstraint(nudgedAngle1, lastAngle, outPath, config)) {
                    potentialNextAngle = nudgedAngle1; angleOk = true;
                    // debugPrintf(DebugFeature::PATH_GENERATOR, "    Angle Nudged + %.1f deg", degrees(config.angleNudgeRad));
                } else {
                    float nudgedAngle2 = normalizeAngle(potentialNextAngle - config.angleNudgeRad);
                    if (checkPathAngleConstraint(nudgedAngle2, lastAngle, outPath, config)) {
                        potentialNextAngle = nudgedAngle2; angleOk = true;
                        // debugPrintf(DebugFeature::PATH_GENERATOR, "    Angle Nudged - %.1f deg", degrees(config.angleNudgeRad));
                    } else {
                        // Nudging failed, try a more random deviation within allowed range from last angle
                        int32_t minDevDeg = std::clamp<int32_t>(static_cast<int32_t>(config.minAngleDegrees) + 1, 0, 179);
                        float randomDeviation = static_cast<float>(rng.next(minDevDeg, 180)) * DEG_TO_RAD_F * (rng.next(2) ? 1.0f : -1.0f);
                        potentialNextAngle = normalizeAngle(lastAngle + randomDeviation);
                        angleOk = checkPathAngleConstraint(potentialNextAngle, lastAngle, outPath, config); // Re-check (should pass by definition now)
                        if (!angleOk) {
                             // Should theoretically not happen with the random deviation logic above
                             // debugPrint(DebugFeature::PATH_GENERATOR, "    Angle Random Deviation Failed (This shouldn't happen!)");
                             continue; // Try again with new noise/step
                        }
                        // debugPrintf(DebugFeature::PATH_GENERATOR, "    Angle Random Deviation: %.1f deg", degrees(randomDeviation));
                    }
                }
            }
            // --- End Angle Constraint Check ---


            PathPoint nextPoint = {
                (int16_t)roundf(currentPoint.x + TrigUtils::fastCos(potentialNextAngle) * stepDistance),
                (int16_t)roundf(currentPoint.y + TrigUtils::fastSin(potentialNextAngle) * stepDistance)
            };

            // Clamp point to avoid extreme excursions (important for return bias)
            clampPointToBoundary(nextPoint, config.clampMargin, screenW, screenH);

            // Check if the clamped point is too close to the current point
            float dx_check = (float)nextPoint.x - currentPoint.x;
            float dy_check = (float)nextPoint.y - currentPoint.y;
            float distSq_check = dx_check*dx_check + dy_check*dy_check;
            float minAllowedDist = (float)config.minStepDistance * 0.8f;
            if (distSq_check < minAllowedDist * minAllowedDist) {
                 // If clamped point is too close, indicates we might be stuck near a boundary
                 // Try a more drastic angle change on next attempt
                 lastAngle = normalizeAngle(lastAngle + static_cast<float>(rng.next(90, 180) * (rng.next(2) ? 1 : -1)) * DEG_TO_RAD_F); // Random large turn
                // debugPrint(DebugFeature::PATH_GENERATOR, "    Clamped point too close, forcing large turn.");
                 continue;
            }

            // Valid point found
            outPath.push_back(nextPoint);
            totalDistance += TrigUtils::fastSqrt(dx_check*dx_check + dy_check*dy_check);
            currentPoint = nextPoint;
            lastAngle = potentialNextAngle;
            pointFound = true;
            // debugPrintf(DebugFeature::PATH_GENERATOR, "  Point %d: Added (%d, %d) after %d attempts. Angle: %.1f deg, Step: %.1f", outPath.size()-1, currentPoint.x, currentPoint.y, attempt, degrees(lastAngle), stepDistance);
            break; // Exit attempt loop
        }

        if (!pointFound) {
             debugPrintf(DebugFeature::PATH_GENERATOR, "Warning: PathGen STUCK at point %d after %d attempts.\r\n", i + 1, config.maxGenAttemptsPerPoint);
            // Could potentially try to force an exit point here, or just return false
            break; // Exit generation loop
        }
    }

    // Add a final point to ensure the path exits the screen, if it hasn't already
    if (outPath.size() > 1 &&
        (currentPoint.x >= -config.offscreenMargin && currentPoint.x <= screenW + config.offscreenMargin) &&
        (currentPoint.y >= -config.offscreenMargin && currentPoint.y <= screenH + config.offscreenMargin))
    {
        float exitAngle = lastAngle + _noise.GetNoise(currentPoint.x * config.noiseScale + 50.0f, currentPoint.y * config.noiseScale + 50.0f) * PI_F * 0.3f; // Slightly deviate exit angle
        float exitDistance = config.maxStepDistance * 1.5f; // Ensure it goes far enough
        PathPoint finalPoint = {
            (int16_t)roundf(currentPoint.x + TrigUtils::fastCos(exitAngle) * exitDistance),
            (int16_t)roundf(currentPoint.y + TrigUtils::fastSin(exitAngle) * exitDistance)
        };
         // Clamp the final point just to be safe, though it should exit
        clampPointToBoundary(finalPoint, config.offscreenMargin * 4, screenW, screenH);

        outPath.push_back(finalPoint);
        float dx = finalPoint.x - currentPoint.x;
        float dy = finalPoint.y - currentPoint.y;
        totalDistance += TrigUtils::fastSqrt(dx*dx + dy*dy);
         debugPrintf(DebugFeature::PATH_GENERATOR, "  Point %d: Exit (%d, %d)\r\n", outPath.size()-1, finalPoint.x, finalPoint.y);
    }

    // Calculate duration based on distance
    estimatedDurationMs = config.baseDurationMs + (unsigned long)(totalDistance * config.durationPerPixel);
    // Fix potential std::max/min issue by casting
    estimatedDurationMs = std::max(config.minDurationMs, std::min(config.maxDurationMs, estimatedDurationMs));


    debugPrintf(DebugFeature::PATH_GENERATOR, "PathGen: Completed with %u points. Total attempts: %d. Est Dur: %lu ms\r\n", outPath.size(), totalAttempts, estimatedDurationMs);

    return outPath.size() >= 3; // Need at least start, middle, end
}