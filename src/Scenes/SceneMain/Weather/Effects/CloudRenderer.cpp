#include "CloudRenderer.h"
#include <Arduino.h>
#include <U8g2lib.h>
#include <cmath>
#include <algorithm>
#include "Renderer.h"
#include "Helper/FastDraw.h"
#include "Helper/DrawColorGuard.h"
#include "Helper/CircleLUT.h"

CloudRenderer::CloudRenderer() : _renderer(nullptr), _display(nullptr), _rng(nullptr) {}

CloudRenderer::CloudRenderer(Renderer& renderer, U8G2& display, FastRNG* rng)
    : _renderer(&renderer), _display(&display), _rng(rng) {
}

void CloudRenderer::init(Renderer& renderer, U8G2& display, FastRNG* rng) {
    _renderer = &renderer;
    _display = &display;
    _rng = rng;
}

void CloudRenderer::init(unsigned long currentTime, Cloud* clouds, int maxClouds, int numActiveClouds,
                         int screenW, int cloudMinY, int cloudMaxY,
                         int minCirclesPerCloud, int maxCirclesPerCloud,
                         float minBaseCloudRadius, float maxBaseCloudRadius,
                         float maxCircleOffsetXFactor, float maxCircleOffsetYAbove, float maxCircleOffsetYBelow,
                         float minCircleRadiusVariationFactor, float maxCircleRadiusVariationFactor,
                         int cloudSpeedMinTenths, int cloudSpeedMaxTenths,
                         int cloudVerticalOffset, float minCircleRadius) {
    for (int i = 0; i < maxClouds; ++i) {
        if (i < numActiveClouds) {
            generateCloud(clouds[i], screenW, cloudMinY, cloudMaxY,
                          minCirclesPerCloud, maxCirclesPerCloud,
                          minBaseCloudRadius, maxBaseCloudRadius,
                          maxCircleOffsetXFactor, maxCircleOffsetYAbove, maxCircleOffsetYBelow,
                          minCircleRadiusVariationFactor, maxCircleRadiusVariationFactor,
                          cloudSpeedMinTenths, cloudSpeedMaxTenths,
                          cloudVerticalOffset, minCircleRadius);
            clouds[i].active = true;
        } else {
            clouds[i].active = false;
        }
    }
    (void)currentTime;
}

void CloudRenderer::generateCloud(Cloud& cloud, int screenW, int cloudMinY, int cloudMaxY,
                                   int minCirclesPerCloud, int maxCirclesPerCloud,
                                   float minBaseCloudRadius, float maxBaseCloudRadius,
                                   float maxCircleOffsetXFactor, float maxCircleOffsetYAbove, float maxCircleOffsetYBelow,
                                   float minCircleRadiusVariationFactor, float maxCircleRadiusVariationFactor,
                                   int cloudSpeedMinTenths, int cloudSpeedMaxTenths,
                                   int cloudVerticalOffset, float minCircleRadius) {
    if (_rng) {
        cloud.x = (float)_rng->next(0, screenW);
        cloud.y = (float)_rng->next(cloudMinY, cloudMaxY + 1);
        cloud.speed = (float)_rng->next(cloudSpeedMinTenths, cloudSpeedMaxTenths + 1) / 10.0f;
    } else {
        cloud.x = (float)random(0, screenW);
        cloud.y = (float)random(cloudMinY, cloudMaxY + 1);
        cloud.speed = (float)random(cloudSpeedMinTenths, cloudSpeedMaxTenths + 1) / 10.0f;
    }
    cloud.circleCount = 0;

    int numCircles = _rng ? _rng->next(minCirclesPerCloud, maxCirclesPerCloud + 1) : random(minCirclesPerCloud, maxCirclesPerCloud + 1);
    numCircles = std::min(numCircles, static_cast<int>(MAX_CIRCLES_PER_CLOUD));
    float baseRadius = minBaseCloudRadius + (_rng ? _rng->nextFloat() : (float)random(0, 101) / 100.0f) * (maxBaseCloudRadius - minBaseCloudRadius);

    float cloudMinRelX = 0.0f, cloudMaxRelX = 0.0f;
    bool firstCircle = true;

    for (int j = 0; j < numCircles; ++j) {
        CloudCircle circle;
        float offsetX = baseRadius * maxCircleOffsetXFactor;
        float offsetYAbove = baseRadius * maxCircleOffsetYAbove;
        float offsetYBelow = baseRadius * maxCircleOffsetYBelow;

        if (_rng) {
            circle.relativeX = _rng->nextFloat(-offsetX, offsetX);
            circle.relativeY = _rng->nextFloat(-offsetYAbove, offsetYBelow);
            float radiusVariation = _rng->nextFloat(minCircleRadiusVariationFactor, maxCircleRadiusVariationFactor);
            circle.radius = std::max(minCircleRadius, baseRadius * radiusVariation);
        } else {
            circle.relativeX = (float)random(-(int)offsetX, (int)offsetX + 1);
            circle.relativeY = (float)random(-(int)offsetYAbove, (int)offsetYBelow + 1);
            float radiusVariation = minCircleRadiusVariationFactor + (float)random(0, (int)((maxCircleRadiusVariationFactor - minCircleRadiusVariationFactor) * 100) + 1) / 100.0f;
            circle.radius = std::max(minCircleRadius, baseRadius * radiusVariation);
        }
        
        if (cloud.circleCount < MAX_CIRCLES_PER_CLOUD) {
            cloud.circles[cloud.circleCount++] = circle;
        }

        float c_left = circle.relativeX - circle.radius;
        float c_right = circle.relativeX + circle.radius;

        if (firstCircle) {
            cloudMinRelX = c_left; cloudMaxRelX = c_right; firstCircle = false;
        } else {
            if (c_left < cloudMinRelX) cloudMinRelX = c_left;
            if (c_right > cloudMaxRelX) cloudMaxRelX = c_right;
        }
    }
    cloud.minRelativeX = cloudMinRelX;
    cloud.maxRelativeX = cloudMaxRelX;
}

void CloudRenderer::update(unsigned long currentTime, Cloud* clouds, int maxClouds,
                            int screenW, int cloudMinY, int cloudMaxY,
                            int cloudWrapBuffer, int cloudSpeedMinTenths, int cloudSpeedMaxTenths,
                            float windFactor, float windInfluenceMultiplier,
                            unsigned long cloudUpdateIntervalMs, unsigned long& lastCloudUpdateTime) {
    if (currentTime - lastCloudUpdateTime < cloudUpdateIntervalMs) {
        return;
    }
    lastCloudUpdateTime = currentTime;

    for (int i = 0; i < maxClouds; ++i) {
        if (clouds[i].active) {
            clouds[i].x += clouds[i].speed + windFactor * windInfluenceMultiplier;

            float cloudActualLeftEdge = clouds[i].x + clouds[i].minRelativeX;

            if (cloudActualLeftEdge > screenW + cloudWrapBuffer) {
                if (_rng) {
                    clouds[i].x = -(clouds[i].maxRelativeX + (float)_rng->next(5, cloudWrapBuffer * 2));
                    clouds[i].y = (float)_rng->next(cloudMinY, cloudMaxY + 1);
                    clouds[i].speed = (float)_rng->next(cloudSpeedMinTenths, cloudSpeedMaxTenths + 1) / 10.0f;
                } else {
                    clouds[i].x = -(clouds[i].maxRelativeX + random(5, cloudWrapBuffer * 2));
                    clouds[i].y = (float)random(cloudMinY, cloudMaxY + 1);
                    clouds[i].speed = (float)random(cloudSpeedMinTenths, cloudSpeedMaxTenths + 1) / 10.0f;
                }
            } else if (clouds[i].x + clouds[i].maxRelativeX < -cloudWrapBuffer) {
                if (_rng) {
                    clouds[i].x = screenW - clouds[i].minRelativeX + (float)_rng->next(5, cloudWrapBuffer * 2);
                    clouds[i].y = (float)_rng->next(cloudMinY, cloudMaxY + 1);
                    clouds[i].speed = (float)_rng->next(cloudSpeedMinTenths, cloudSpeedMaxTenths + 1) / 10.0f;
                } else {
                    clouds[i].x = screenW - clouds[i].minRelativeX + random(5, cloudWrapBuffer * 2);
                    clouds[i].y = (float)random(cloudMinY, cloudMaxY + 1);
                    clouds[i].speed = (float)random(cloudSpeedMinTenths, cloudSpeedMaxTenths + 1) / 10.0f;
                }
            }
        }
    }
}

void CloudRenderer::draw(Cloud* clouds, int maxClouds, int screenTopOffset, int screenHeight,
                          float interiorDarkness) {
    if (!_renderer || !_display) return;
    FastDraw::init(_display);
    uint8_t* const fb = FastDraw::getBuffer();
    const int fbW = FastDraw::getWidth();
    const int fbH = FastDraw::getHeight();
    if (!fb) return;

    const int renderOffX = _renderer->getXOffset();

    // PASS 1: Draw the full cloud shapes (Outer Border in White)
    for (int i = 0; i < maxClouds; ++i) {
        if (!clouds[i].active) continue;
        int cloudBaseLineY_abs = screenTopOffset + static_cast<int>(roundf(clouds[i].y));

        for (uint8_t ci = 0; ci < clouds[i].circleCount; ++ci) {
            const auto& circle = clouds[i].circles[ci];
            int absCircleCenterX = renderOffX + static_cast<int>(roundf(clouds[i].x + circle.relativeX));
            int absCircleCenterY = cloudBaseLineY_abs + static_cast<int>(roundf(circle.relativeY));

            int R_int = static_cast<int>(roundf(circle.radius));
            if (R_int < 1) R_int = 1;
            int r_clamped = std::min(R_int, 16);

            for (int y_scan_offset = -r_clamped; y_scan_offset <= r_clamped; ++y_scan_offset) {
                int current_y_scan_abs = absCircleCenterY + y_scan_offset;

                if (current_y_scan_abs >= cloudBaseLineY_abs + R_int) continue;
                if (current_y_scan_abs < screenTopOffset) continue;
                if (current_y_scan_abs >= screenTopOffset + screenHeight) continue;

                int x_span_int = CIRCLE_WIDTHS.widths[r_clamped][y_scan_offset + r_clamped];
                if (x_span_int > 0) {
                    FastDraw::drawHLine(absCircleCenterX - x_span_int, current_y_scan_abs, x_span_int * 2 + 1, DrawMode::Solid);
                } else {
                    FastDraw::drawPixel(absCircleCenterX, current_y_scan_abs, DrawMode::Solid);
                }
            }
        }
    }

    // PASS 2: Draw the inner cloud shapes (Interior filling/dithering in Black)
    if (interiorDarkness > 0.0f) {
        const uint16_t thresh1024 = (interiorDarkness < 1.0f) ? FastDraw::densityToThreshold1024(interiorDarkness) : 1024u;
        for (int i = 0; i < maxClouds; ++i) {
            if (!clouds[i].active) continue;
            int cloudBaseLineY_abs = screenTopOffset + static_cast<int>(roundf(clouds[i].y));

            for (uint8_t ci = 0; ci < clouds[i].circleCount; ++ci) {
                const auto& circle = clouds[i].circles[ci];
                int R_int = static_cast<int>(roundf(circle.radius)) - 1; // Radius - 1 to leave a 1px border!
                if (R_int < 1) continue; // Skip if too small to have an interior

                int absCircleCenterX = renderOffX + static_cast<int>(roundf(clouds[i].x + circle.relativeX));
                int absCircleCenterY = cloudBaseLineY_abs + static_cast<int>(roundf(circle.relativeY));
                int r_clamped = std::min(R_int, 16);

                for (int y_scan_offset = -r_clamped; y_scan_offset <= r_clamped; ++y_scan_offset) {
                    int current_y_scan_abs = absCircleCenterY + y_scan_offset;

                    if (current_y_scan_abs >= cloudBaseLineY_abs + R_int) continue;
                    if (current_y_scan_abs < screenTopOffset) continue;
                    if (current_y_scan_abs >= screenTopOffset + screenHeight) continue;

                    int x_span_int = CIRCLE_WIDTHS.widths[r_clamped][y_scan_offset + r_clamped];
                    if (x_span_int > 0) {
                        if (interiorDarkness >= 1.0f) {
                            // Full night: solid black interior via Word32-backed span
                            FastDraw::drawHLine(absCircleCenterX - x_span_int, current_y_scan_abs, x_span_int * 2 + 1, DrawMode::Clear);
                        } else if (current_y_scan_abs >= 0 && current_y_scan_abs < fbH) {
                            // Transition: dither the interior deterministically with hoisted row ptr & integer hash
                            const int pxStart = std::max(0, absCircleCenterX - x_span_int);
                            const int pxEnd   = std::min(fbW - 1, absCircleCenterX + x_span_int);
                            if (pxStart <= pxEnd) {
                                uint8_t mask = 0;
                                uint8_t* dp = FastDraw::getRowPtrAndMask(current_y_scan_abs, mask) + ((fbW - 1) - pxStart);
                                const uint8_t invMask = static_cast<uint8_t>(~mask);
                                for (int px = pxStart; px <= pxEnd; ++px) {
                                    if (FastDraw::spatialDither1024(px, current_y_scan_abs, thresh1024)) {
                                        *dp &= invMask;
                                    }
                                    --dp;
                                }
                            }
                        }
                    } else if (interiorDarkness >= 1.0f) {
                        FastDraw::drawPixel(absCircleCenterX, current_y_scan_abs, DrawMode::Clear);
                    }
                }
            }
        }
    }
}
