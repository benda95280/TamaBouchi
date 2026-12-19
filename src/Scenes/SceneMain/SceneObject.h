#ifndef SCENEOBJECT_H
#define SCENEOBJECT_H

#include "Renderer.h"
#include <U8g2lib.h>
#include <cmath>
#include "FastNoiseLite.h"
#include "../../Helper/Geometry.h"
#include "../../Helper/TrigUtils.h"
#include "../../GlobalMappings.h"


// --- Constants for Tree Sway Animation ---
constexpr float BASE_SWAY_ANGLE = 2.5f;  // Max sway in degrees at wind factor 1.0
constexpr float BASE_SWAY_SPEED = 0.002f; // Sway speed at wind factor 1.0

// --- Base Class for all procedural objects ---
class SceneObject {
public:
    virtual ~SceneObject() = default;

    // All objects must be able to update and draw themselves
    virtual void update(unsigned long currentTime, float windFactor = 0.0f) = 0;
    // The draw function now takes the final on-screen coordinates
    virtual void draw(Renderer& renderer, int screen_x, int screen_y) const = 0;
    
    // Public members for sorting and placement
    float x = 0.0f;
    float y = 0.0f; // Represents the base Y position on the ground plane
    float depth = 0.0f; // 0.0 (far) to 1.0 (near)
    float scale = 1.0f;

    // A virtual method to get the object's bounding box for culling/collision
    virtual void getBoundingBox(int screen_x, int screen_y, int& out_x, int& out_y, int& out_w, int& out_h) const = 0;
};

// --- Tree Object ---
class TreeObject : public SceneObject {
public:
    // Constants specific to Trees
    static constexpr int   BASE_HEIGHT = 15; 
    static constexpr int   RECURSION_DEPTH = 3;

    TreeObject() = default;

    TreeObject(float x_pos, float y_pos, float depth_factor, float obj_scale) {
        init(x_pos, y_pos, depth_factor, obj_scale);
    }

    void init(float x_pos, float y_pos, float depth_factor, float obj_scale) {
        x = x_pos;
        y = y_pos;
        depth = depth_factor;
        scale = obj_scale;
        
        FastNoiseLite noise;
        noise.SetNoiseType(FastNoiseLite::NoiseType_Value);
        noise.SetSeed(static_cast<int>(x * 100)); 
        _branchAngleVariation = (noise.GetNoise(x, y) * 15.0f) * DEG_TO_RAD_F;
        _branchLengthVariation = 1.0f + noise.GetNoise(x+100, y) * 0.2f;

        _swayTimeOffset = (float)(static_cast<int>(noise.GetNoise(x, 200.0f) * 500.0f) + 500) / 100.0f;
        _currentSwayAngle = 0.0f;

        // Pre-calculate rotation matrices for branches
        float angle1 = -(30.0f * DEG_TO_RAD_F) + _branchAngleVariation;
        float angle2 = (30.0f * DEG_TO_RAD_F) - _branchAngleVariation;
        _cos1 = TrigUtils::fastCos(angle1);
        _sin1 = TrigUtils::fastSin(angle1);
        _cos2 = TrigUtils::fastCos(angle2);
        _sin2 = TrigUtils::fastSin(angle2);
    }

    void update(unsigned long currentTime, float windFactor) override {
        if (fabsf(windFactor) >= 1.0f) {
            float maxSway = (BASE_SWAY_ANGLE * fabsf(windFactor) * scale) * DEG_TO_RAD_F; 
            float swaySpeed = BASE_SWAY_SPEED * fabsf(windFactor);
            _currentSwayAngle = TrigUtils::fastSin(currentTime * swaySpeed + _swayTimeOffset) * maxSway;
        } else {
            _currentSwayAngle *= 0.95f; 
            if (fabsf(_currentSwayAngle) < 0.001f) {
                _currentSwayAngle = 0.0f;
            }
        }
    }

    void draw(Renderer& renderer, int screen_x, int screen_y) const override {
        float finalScale = scale * depth;
        int height = static_cast<int>(BASE_HEIGHT * finalScale);
        if (height < 2) return;
        
        float angle = -HALF_PI_F + _currentSwayAngle;
        float dirX = TrigUtils::fastCos(angle);
        float dirY = TrigUtils::fastSin(angle);
        drawRecursive(renderer, screen_x, screen_y, height, dirX, dirY, RECURSION_DEPTH, finalScale);
    }

    void getBoundingBox(int screen_x, int screen_y, int& out_x, int& out_y, int& out_w, int& out_h) const override {
        float finalScale = scale * depth;
        out_h = static_cast<int>(BASE_HEIGHT * finalScale);
        out_w = static_cast<int>(out_h * 0.8f);
        out_x = screen_x - out_w / 2;
        out_y = screen_y - out_h;
    }


private:
    float _branchAngleVariation;
    float _branchLengthVariation;
    float _swayTimeOffset;
    float _currentSwayAngle;
    float _cos1, _sin1, _cos2, _sin2;

    void drawRecursive(Renderer& renderer, float x_base, float y_base, int height, float dirX, float dirY, int recurDepth, float finalScale) const {
        if (recurDepth <= 0 || height < 2) return;

        U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
        if (!u8g2) return;

        float x_tip = x_base + dirX * height;
        float y_tip = y_base + dirY * height;
        
        int x1 = static_cast<int>(roundf(x_base));
        int y1 = static_cast<int>(roundf(y_base));
        int x2 = static_cast<int>(roundf(x_tip));
        int y2 = static_cast<int>(roundf(y_tip));
        
        int cx1 = x1, cy1 = y1, cx2 = x2, cy2 = y2;
        if (Geometry::clipLine(cx1, cy1, cx2, cy2, 0, 0, renderer.getWidth() - 1, renderer.getHeight() - 1)) {
            u8g2->drawLine(renderer.getXOffset() + cx1, renderer.getYOffset() + cy1, renderer.getXOffset() + cx2, renderer.getYOffset() + cy2);
        }

        if (recurDepth == RECURSION_DEPTH && finalScale > 0.8f) { // Thicker trunk for closer trees
            int ctx1 = x1 + 1, cty1 = y1, ctx2 = x2 + 1, cty2 = y2;
            if (Geometry::clipLine(ctx1, cty1, ctx2, cty2, 0, 0, renderer.getWidth() - 1, renderer.getHeight() - 1)) {
                u8g2->drawLine(renderer.getXOffset() + ctx1, renderer.getYOffset() + cty1, renderer.getXOffset() + ctx2, renderer.getYOffset() + cty2);
            }
        }

        // Branch 1 rotation matrix
        float dir1X = dirX * _cos1 - dirY * _sin1;
        float dir1Y = dirX * _sin1 + dirY * _cos1;

        // Branch 2 rotation matrix
        float dir2X = dirX * _cos2 - dirY * _sin2;
        float dir2Y = dirX * _sin2 + dirY * _cos2;

        drawRecursive(renderer, x_tip, y_tip, static_cast<int>(height * 0.65f * _branchLengthVariation), dir1X, dir1Y, recurDepth - 1, finalScale);
        drawRecursive(renderer, x_tip, y_tip, static_cast<int>(height * 0.75f * _branchLengthVariation), dir2X, dir2Y, recurDepth - 1, finalScale);
    }
};

// --- Herb Object ---
class HerbObject : public SceneObject {
public:
    static constexpr int BASE_HEIGHT = 5;

    HerbObject() = default;

    HerbObject(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        init(x_pos, y_pos, obj_scale, depth_factor);
    }

    void init(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        x = x_pos;
        y = y_pos;
        scale = obj_scale;
        depth = depth_factor;
    }

    void update(unsigned long currentTime, float windFactor) override {}

    void draw(Renderer& renderer, int screen_x, int screen_y) const override {
        U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
        if (!u8g2) return;
        
        float finalScale = scale * depth;
        int baseHeight = static_cast<int>(BASE_HEIGHT * finalScale);
        if (baseHeight < 1) return;

        int rX = renderer.getXOffset() + screen_x;
        int rY = renderer.getYOffset() + screen_y; // Base of the herb
        
        // Draw the herb growing upwards from its base
        u8g2->drawLine(rX, rY, rX - 1, rY - static_cast<int>(baseHeight * 0.6f));
        u8g2->drawLine(rX, rY, rX, rY - baseHeight);
        u8g2->drawLine(rX, rY, rX + 1, rY - static_cast<int>(baseHeight * 0.8f));
    }

    void getBoundingBox(int screen_x, int screen_y, int& out_x, int& out_y, int& out_w, int& out_h) const override {
        float finalScale = scale * depth;
        out_h = static_cast<int>(BASE_HEIGHT * finalScale);
        out_w = 3;
        out_x = screen_x - 1;
        out_y = screen_y - out_h;
    }
};

// --- Rock Object ---
class RockObject : public SceneObject {
public:
    static constexpr float BASE_RADIUS = 4.0f;
    static constexpr int NUM_CIRCLES = 3;

    RockObject() = default;

    RockObject(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        init(x_pos, y_pos, obj_scale, depth_factor);
    }

    void init(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        x = x_pos;
        y = y_pos;
        scale = obj_scale;
        depth = depth_factor;

        // Use noise to give each rock a unique shape
        FastNoiseLite noise;
        noise.SetSeed(static_cast<int>(x * 123 + y * 456));
        noise.SetNoiseType(FastNoiseLite::NoiseType_Value);

        for(int i = 0; i < NUM_CIRCLES; ++i) {
            _offsets[i].x = static_cast<int>(noise.GetNoise((float)i * 10.0f, 20.0f) * 4.0f);
            _offsets[i].y = static_cast<int>(noise.GetNoise((float)i * 10.0f, 30.0f) * 2.0f);
            _radii[i] = 1.0f + (noise.GetNoise((float)i * 10.0f, 40.0f) + 1.0f) * 0.25f; // 1.0 to 1.5
        }
    }

    void update(unsigned long currentTime, float windFactor) override {}

    void draw(Renderer& renderer, int screen_x, int screen_y) const override {
        float finalScale = scale * depth;
        if (finalScale < 0.2f) return;

        // Draw a cluster of filled circles to form a bumpy rock shape
        for (int i = 0; i < NUM_CIRCLES; ++i) {
            int radius = static_cast<int>(BASE_RADIUS * _radii[i] * finalScale);
            if (radius < 1) radius = 1;
            
            int cX = screen_x + static_cast<int>(_offsets[i].x * finalScale);
            int cY = screen_y - radius + static_cast<int>(_offsets[i].y * finalScale);
            
            renderer.drawFilledCircle(cX, cY, radius);
        }
    }
    
    void getBoundingBox(int screen_x, int screen_y, int& out_x, int& out_y, int& out_w, int& out_h) const override {
        float finalScale = scale * depth;
        out_w = static_cast<int>(BASE_RADIUS * 2 * 1.5f * finalScale) + 4;
        out_h = static_cast<int>(BASE_RADIUS * 1.5f * finalScale) + 2;
        out_x = screen_x - out_w/2;
        out_y = screen_y - out_h;
    }

private:
    struct Point { int x; int y; };
    Point _offsets[NUM_CIRCLES];
    float _radii[NUM_CIRCLES];
};

// --- Flower Object (NEW) ---
class FlowerObject : public SceneObject {
public:
    static constexpr int BASE_HEIGHT = 6;
    enum FlowerType { SINGLE, DOUBLE };

    FlowerObject() = default;

    FlowerObject(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        init(x_pos, y_pos, obj_scale, depth_factor);
    }

    void init(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        x = x_pos;
        y = y_pos;
        scale = obj_scale;
        depth = depth_factor;

        FastNoiseLite noise;
        noise.SetSeed(static_cast<int>(x_pos * 333 + y_pos));
        _type = (noise.GetNoise(x_pos, y_pos) > 0) ? DOUBLE : SINGLE;
    }
    
    void update(unsigned long currentTime, float windFactor) override {}

    void draw(Renderer& renderer, int screen_x, int screen_y) const override {
        U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
        if (!u8g2) return;

        float finalScale = scale * depth;
        if (finalScale < 0.3f) return;

        int height = static_cast<int>(BASE_HEIGHT * finalScale);
        int rX = renderer.getXOffset() + screen_x;
        int rY = renderer.getYOffset() + screen_y;

        u8g2->drawLine(rX, rY, rX, rY - height); // Stem
        u8g2->drawPixel(rX, rY - height -1); // Bloom

        if (_type == DOUBLE) {
            int rX2 = rX + 2;
            int height2 = static_cast<int>(height * 0.7f);
            u8g2->drawLine(rX2, rY, rX2, rY - height2); // Stem 2
            u8g2->drawPixel(rX2, rY - height2 - 1); // Bloom 2
        }
    }

    void getBoundingBox(int screen_x, int screen_y, int& out_x, int& out_y, int& out_w, int& out_h) const override {
        float finalScale = scale * depth;
        out_h = static_cast<int>(BASE_HEIGHT * finalScale) + 1;
        out_w = (_type == DOUBLE) ? 3 : 1;
        out_x = screen_x;
        out_y = screen_y - out_h;
    }

private:
    FlowerType _type;
};


// --- Lake Object (NEW) ---
class LakeObject : public SceneObject {
public:
    static constexpr float BASE_RADIUS_X = 15.0f;
    static constexpr float BASE_RADIUS_Y = 6.0f;
    static constexpr int NUM_CIRCLES = 5;

    LakeObject() = default;

    LakeObject(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        init(x_pos, y_pos, obj_scale, depth_factor);
    }

    void init(float x_pos, float y_pos, float obj_scale, float depth_factor) {
        x = x_pos;
        y = y_pos;
        scale = obj_scale;
        depth = depth_factor; // Lakes are usually far away

        FastNoiseLite noise;
        noise.SetSeed(static_cast<int>(x * 789 + y * 123));
        noise.SetNoiseType(FastNoiseLite::NoiseType_Value);

        for(int i = 0; i < NUM_CIRCLES; ++i) {
            _offsets[i].x = static_cast<int>(noise.GetNoise((float)i * 15.0f, 10.0f) * BASE_RADIUS_X * 0.6f);
            _offsets[i].y = static_cast<int>(noise.GetNoise((float)i * 15.0f, 20.0f) * BASE_RADIUS_Y * 0.4f);
            _radii[i].x = (1.0f + noise.GetNoise((float)i * 15.0f, 30.0f)) * 0.5f; // 0.5 to 1.5 multiplier
            _radii[i].y = (1.0f + noise.GetNoise((float)i * 15.0f, 40.0f)) * 0.5f;
        }
    }

    void update(unsigned long currentTime, float windFactor) override {}

    void draw(Renderer& renderer, int screen_x, int screen_y) const override {
        float finalScale = scale * depth;
        if (finalScale < 0.1f) return;

        for (int i = 0; i < NUM_CIRCLES; ++i) {
            int rx = static_cast<int>(BASE_RADIUS_X * _radii[i].x * finalScale);
            int ry = static_cast<int>(BASE_RADIUS_Y * _radii[i].y * finalScale);
            if (rx < 1 || ry < 1) continue;
            
            // CORRECTED: Draw downwards from the shoreline (screen_y)
            int cX = screen_x + static_cast<int>(_offsets[i].x * finalScale);
            int cY = screen_y + static_cast<int>(_offsets[i].y * finalScale) + ry;
            
            U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
            if (u8g2) {
                u8g2->drawFilledEllipse(renderer.getXOffset() + cX, renderer.getYOffset() + cY, rx, ry);
            }
        }
    }
    
    void getBoundingBox(int screen_x, int screen_y, int& out_x, int& out_y, int& out_w, int& out_h) const override {
        float finalScale = scale * depth;
        out_w = static_cast<int>(BASE_RADIUS_X * 2.2f * finalScale);
        out_h = static_cast<int>(BASE_RADIUS_Y * 1.5f * finalScale);
        out_x = screen_x - out_w/2;
        out_y = screen_y; // Bbox starts at the shoreline
    }

private:
    struct Point { int x; int y; };
    struct Radii { float x; float y; };
    Point _offsets[NUM_CIRCLES];
    Radii _radii[NUM_CIRCLES];
};


#endif // SCENEOBJECT_H
