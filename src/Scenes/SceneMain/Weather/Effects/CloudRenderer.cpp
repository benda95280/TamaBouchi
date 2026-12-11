#include "CloudRenderer.h"
#include <Arduino.h>
#include <U8g2lib.h>
#include <cmath>
#include <algorithm>
#include "Renderer.h"
#include "Helper/FastDraw.h"

namespace { 
    // C++20 consteval structure to precalculate all circle widths at compile time.
    // Supports radii up to 16. Array sizes: [MaxRadius + 1][MaxDiameter + 1]
    struct CircleLUT {
        uint8_t widths[17][33]; 

        consteval CircleLUT() : widths{} {
            for (int r = 1; r <= 16; ++r) {
                int x_w = 0;
                int y_w = r;
                int d_w = 3 - 2 * r;
                
                while (x_w <= y_w) {
                    widths[r][r + x_w] = y_w;
                    widths[r][r - x_w] = y_w;
                    widths[r][r + y_w] = x_w;
                    widths[r][r - y_w] = x_w;
                    
                    if (d_w < 0) {
                        d_w += 4 * x_w + 6;
                    } else { 
                        d_w += 4 * (x_w - y_w) + 10; 
                        y_w--; 
                    }
                    x_w++;
                }
                
                // Fill any inner gaps left by the algorithm boundary
                uint8_t current_width = widths[r][r];
                for (int y = r; y >= 0; --y) {
                    if (widths[r][r + y] == 0 && y != r) {
                        widths[r][r + y] = current_width;
                        widths[r][r - y] = current_width;
                    } else {
                        current_width = widths[r][r + y];
                    }
                }
            }
        }
    };

    // Instantiate the LUT at compile time
    static constexpr CircleLUT CIRCLE_WIDTHS;
}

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
    cloud.circles.clear();

    int numCircles = _rng ? _rng->next(minCirclesPerCloud, maxCirclesPerCloud + 1) : random(minCirclesPerCloud, maxCirclesPerCloud + 1);
    float baseRadius = minBaseCloudRadius + (_rng ? _rng->nextFloat() : (float)random(0, 101) / 100.0f) * (maxBaseCloudRadius - minBaseCloudRadius);

    float cloudMinRelX = 0.0f, cloudMaxRelX = 0.0f, cloudMinRelY = 0.0f, cloudMaxRelY = 0.0f;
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
        
        cloud.circles.push_back(circle);

        float c_left = circle.relativeX - circle.radius;
        float c_right = circle.relativeX + circle.radius;
        float c_top_relative_to_flat_bottom = circle.relativeY - circle.radius;
        float c_bottom_relative_to_flat_bottom = circle.relativeY + circle.radius;

        if (firstCircle) {
            cloudMinRelX = c_left; cloudMaxRelX = c_right; cloudMinRelY = c_top_relative_to_flat_bottom; cloudMaxRelY = c_bottom_relative_to_flat_bottom; firstCircle = false;
        } else {
            if (c_left < cloudMinRelX) cloudMinRelX = c_left;
            if (c_right > cloudMaxRelX) cloudMaxRelX = c_right;
            if (c_top_relative_to_flat_bottom < cloudMinRelY) cloudMinRelY = c_top_relative_to_flat_bottom;
            if (c_bottom_relative_to_flat_bottom > cloudMaxRelY) cloudMaxRelY = c_bottom_relative_to_flat_bottom;
        }
    }
    cloud.minRelativeX = cloudMinRelX;
    cloud.maxRelativeX = cloudMaxRelX;
    cloud.minRelativeY = cloudMinRelY;
    cloud.maxRelativeY = cloudMaxRelY;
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
                          float cloudVerticalOffset, bool checkOverlap,
                          std::function<bool(int, int)> overlapCallback,
                          float interiorDarkness) {
    if (!_renderer || !_display) return;
    uint8_t originalColor = _display->getDrawColor();
    
    // PASS 1: Draw the full cloud shapes (Outer Border in White)
    _display->setDrawColor(1);
    for (int i = 0; i < maxClouds; ++i) {
        if (!clouds[i].active) continue;
        int cloudBaseLineY_abs = screenTopOffset + static_cast<int>(roundf(clouds[i].y));
        
        for (const auto& circle : clouds[i].circles) {
            float r = circle.radius; if (r < 1.0f) r = 1.0f;
            int absCircleCenterX = _renderer->getXOffset() + static_cast<int>(roundf(clouds[i].x + circle.relativeX));
            int absCircleCenterY = cloudBaseLineY_abs + static_cast<int>(roundf(circle.relativeY));

            if (checkOverlap && overlapCallback) {
                _display->setDrawColor(overlapCallback(absCircleCenterX, absCircleCenterY) ? 2 : 1);
            } else {
                _display->setDrawColor(1); // Force white for the base shape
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
                        _display->drawHLine(absCircleCenterX - x_span_int, current_y_scan_abs, x_span_int * 2 + 1);
                    } else {
                        _display->drawPixel(absCircleCenterX, current_y_scan_abs);
                    }
                }
            }
        }
    }

    // PASS 2: Draw the inner cloud shapes (Interior filling/dithering in Black)
    if (interiorDarkness > 0.0f) {
        _display->setDrawColor(0); // Black for interior
        FastDraw::init(_display); // Ensure buffer pointer is active ONCE
        for (int i = 0; i < maxClouds; ++i) {
            if (!clouds[i].active) continue;
            int cloudBaseLineY_abs = screenTopOffset + static_cast<int>(roundf(clouds[i].y));

            for (const auto& circle : clouds[i].circles) {
                int R_int = static_cast<int>(roundf(circle.radius)) - 1; // Radius - 1 to leave a 1px border!
                if (R_int < 1) continue; // Skip if too small to have an interior

                int absCircleCenterX = _renderer->getXOffset() + static_cast<int>(roundf(clouds[i].x + circle.relativeX));
                int absCircleCenterY = cloudBaseLineY_abs + static_cast<int>(roundf(circle.relativeY));
                int r_clamped = std::min(R_int, 16);

                for (int y_scan_offset = -r_clamped; y_scan_offset <= r_clamped; ++y_scan_offset) {
                    int current_y_scan_abs = absCircleCenterY + y_scan_offset;

                    if (current_y_scan_abs >= cloudBaseLineY_abs + R_int) continue;
                    if (current_y_scan_abs < screenTopOffset) continue;
                    if (current_y_scan_abs >= screenTopOffset + screenHeight) continue;

                    int x_span_int = CIRCLE_WIDTHS.widths[r_clamped][y_scan_offset + r_clamped];
                    if (x_span_int > 0) {
                        int startX = absCircleCenterX - x_span_int;
                        int endX = absCircleCenterX + x_span_int;
                        
                        if (interiorDarkness >= 1.0f) {
                            // Full night: solid black interior
                            _display->drawHLine(startX, current_y_scan_abs, x_span_int * 2 + 1);
                        } else {
                            // Transition: dither the interior deterministically
                            for (int px = startX; px <= endX; ++px) {
                                uint32_t seed = (px * 73856093) ^ (current_y_scan_abs * 19349663);
                                seed = (seed ^ (seed >> 16)) * 0x85ebca6b;
                                float pixelHash = (float)(seed & 0x3FF) * (1.0f / 1024.0f);
                                if (pixelHash < interiorDarkness) {
                                    // FastDraw expects coordinates relative to the physical screen (0-127, 0-63)
                                    FastDraw::drawPixel(px, current_y_scan_abs, DrawMode::Clear);
                                }
                            }
                        }
                    } else if (interiorDarkness >= 1.0f) {
                        _display->drawPixel(absCircleCenterX, current_y_scan_abs);
                    }
                }
            }
        }
    }

    _display->setDrawColor(originalColor);
}
