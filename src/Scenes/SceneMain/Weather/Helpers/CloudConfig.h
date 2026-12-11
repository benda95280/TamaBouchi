#ifndef CLOUD_CONFIG_H
#define CLOUD_CONFIG_H

struct CloudConfig {
    int minCirclesPerCloud;
    int maxCirclesPerCloud;
    float minBaseRadius;
    float maxBaseRadius;
    float maxOffsetXFactor;
    float maxOffsetYFactorAbove;
    float maxOffsetYFactorBelow;
    float minRadiusVariation;
    float maxRadiusVariation;
    int speedMinTenths;
    int speedMaxTenths;
    unsigned long updateIntervalMs;
    int wrapBuffer;
    int verticalOffset;
    int minY;
    int maxY;
    float windInfluenceMultiplier;

    static CloudConfig cloudyDefaults() {
        return {
            .minCirclesPerCloud = 4,
            .maxCirclesPerCloud = 8,
            .minBaseRadius = 2.5f,
            .maxBaseRadius = 5.5f,
            .maxOffsetXFactor = 1.5f,
            .maxOffsetYFactorAbove = 2.0f,
            .maxOffsetYFactorBelow = 0.2f,
            .minRadiusVariation = 0.7f,
            .maxRadiusVariation = 1.3f,
            .speedMinTenths = 1,
            .speedMaxTenths = 4,
            .updateIntervalMs = 100,
            .wrapBuffer = 10,
            .verticalOffset = -2,
            .minY = -2,
            .maxY = 0,
            .windInfluenceMultiplier = 0.3f
        };
    }

    static CloudConfig rainbowDefaults() {
        return {
            .minCirclesPerCloud = 3,
            .maxCirclesPerCloud = 5,
            .minBaseRadius = 2.0f,
            .maxBaseRadius = 4.0f,
            .maxOffsetXFactor = 1.2f,
            .maxOffsetYFactorAbove = 1.5f,
            .maxOffsetYFactorBelow = 0.15f,
            .minRadiusVariation = 0.6f,
            .maxRadiusVariation = 1.2f,
            .speedMinTenths = 1,
            .speedMaxTenths = 3,
            .updateIntervalMs = 100,
            .wrapBuffer = 10,
            .verticalOffset = -2,
            .minY = 0,
            .maxY = 25,
            .windInfluenceMultiplier = 0.1f
        };
    }
};

#endif