#ifndef CLOUD_RENDERER_H
#define CLOUD_RENDERER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include "Helper/FastRNG.h"

class Renderer;
class U8G2;

class CloudRenderer {
public:
    struct CloudCircle {
        float relativeX;
        float relativeY;
        float radius;
    };

    static constexpr size_t MAX_CIRCLES_PER_CLOUD = 8;

    struct Cloud {
        float x;
        float y;
        float speed;
        std::array<CloudCircle, MAX_CIRCLES_PER_CLOUD> circles{};
        uint8_t circleCount = 0;
        bool active;
        float minRelativeX, maxRelativeX;
    };

    CloudRenderer();
    CloudRenderer(Renderer& renderer, U8G2& display, FastRNG* rng = nullptr);
    ~CloudRenderer() = default;

    void init(Renderer& renderer, U8G2& display, FastRNG* rng = nullptr);


    // Initialize clouds with given parameters
    void init(unsigned long currentTime, Cloud* clouds, int maxClouds, int numActiveClouds,
              int screenW, int cloudMinY, int cloudMaxY,
              int minCirclesPerCloud, int maxCirclesPerCloud,
              float minBaseCloudRadius, float maxBaseCloudRadius,
              float maxCircleOffsetXFactor, float maxCircleOffsetYAbove, float maxCircleOffsetYBelow,
              float minCircleRadiusVariationFactor, float maxCircleRadiusVariationFactor,
              int cloudSpeedMinTenths, int cloudSpeedMaxTenths,
              int cloudVerticalOffset, float minCircleRadius = 2.0f);

    void update(unsigned long currentTime, Cloud* clouds, int maxClouds,
                int screenW, int cloudMinY, int cloudMaxY,
                int cloudWrapBuffer, int cloudSpeedMinTenths, int cloudSpeedMaxTenths,
                float windFactor, float windInfluenceMultiplier,
                unsigned long cloudUpdateIntervalMs, unsigned long& lastCloudUpdateTime);

    void draw(Cloud* clouds, int maxClouds, int screenTopOffset, int screenHeight,
              float interiorDarkness = 0.0f);

private:
    Renderer* _renderer;
    U8G2* _display;
    FastRNG* _rng = nullptr;

    void generateCloud(Cloud& cloud, int screenW, int cloudMinY, int cloudMaxY,
                       int minCirclesPerCloud, int maxCirclesPerCloud,
                       float minBaseCloudRadius, float maxBaseCloudRadius,
                       float maxCircleOffsetXFactor, float maxCircleOffsetYAbove, float maxCircleOffsetYBelow,
                       float minCircleRadiusVariationFactor, float maxCircleRadiusVariationFactor,
                       int cloudSpeedMinTenths, int cloudSpeedMaxTenths,
                       int cloudVerticalOffset, float minCircleRadius);
};

#endif
