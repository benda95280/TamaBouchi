#ifndef GEOMETRY_H
#define GEOMETRY_H

#include <Arduino.h>
#include <cmath> // <<< NEW INCLUDE for round()

namespace Geometry {

// Cohen-Sutherland clipping algorithm helper function.
// Takes line endpoints and clipping rectangle boundaries.
// Modifies the endpoint coordinates in place to the clipped values.
// Returns true if any part of the line is visible, false otherwise.
inline bool clipLine(int& x1, int& y1, int& x2, int& y2, int x_min, int y_min, int x_max, int y_max) {
    const int INSIDE = 0; // 0000
    const int LEFT = 1;   // 0001
    const int RIGHT = 2;  // 0010
    const int BOTTOM = 4; // 0100
    const int TOP = 8;    // 1000

    auto computeOutCode = [&](int x, int y) {
        int code = INSIDE;
        if (x < x_min) code |= LEFT;
        else if (x > x_max) code |= RIGHT;
        if (y < y_min) code |= BOTTOM;
        else if (y > y_max) code |= TOP;
        return code;
    };

    int outcode1 = computeOutCode(x1, y1);
    int outcode2 = computeOutCode(x2, y2);
    bool accept = false;

    while (true) {
        if (!(outcode1 | outcode2)) { // Both endpoints inside rectangle
            accept = true;
            break;
        } else if (outcode1 & outcode2) { // Both endpoints outside on the same side
            break;
        } else {
            int x = 0, y = 0;
            int outcodeOut = outcode1 ? outcode1 : outcode2;

            if (outcodeOut & TOP) {
                // FIX: Implemented ternary protection to prevent Division by Zero on horizontal lines
                x = x1 + (y2 == y1 ? 0 : ((x2 - x1) * (y_max - y1)) / (y2 - y1));
                y = y_max;
            } else if (outcodeOut & BOTTOM) {
                // FIX: Implemented ternary protection to prevent Division by Zero on horizontal lines
                x = x1 + (y2 == y1 ? 0 : ((x2 - x1) * (y_min - y1)) / (y2 - y1));
                y = y_min;
            } else if (outcodeOut & RIGHT) {
                // FIX: Implemented ternary protection to prevent Division by Zero on vertical lines
                y = y1 + (x2 == x1 ? 0 : ((y2 - y1) * (x_max - x1)) / (x2 - x1));
                x = x_max;
            } else if (outcodeOut & LEFT) {
                // FIX: Implemented ternary protection to prevent Division by Zero on vertical lines
                y = y1 + (x2 == x1 ? 0 : ((y2 - y1) * (x_min - x1)) / (x2 - x1));
                x = x_min;
            }

            if (outcodeOut == outcode1) {
                x1 = x;
                y1 = y;
                outcode1 = computeOutCode(x1, y1);
            } else {
                x2 = x;
                y2 = y;
                outcode2 = computeOutCode(x2, y2);
            }
        }
    }
    return accept;
}

/**
 * Axis-Aligned Bounding Box (AABB) overlap check.
 * Checks if rectangle A (ax, ay, aw, ah) overlaps with rectangle B (bx, by, bw, bh).
 */
inline bool checkAABB(float ax, float ay, float aw, float ah, 
                      float bx, float by, float bw, float bh) {
    return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

struct Rect {
    float x, y, w, h;
    
    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    bool intersects(const Rect& other) const {
        return (x < other.x + other.w && x + w > other.x && y < other.y + other.h && y + h > other.y);
    }
};

struct Circle {
    float x, y, r;

    Rect getBoundingBox() const {
        return { x - r, y - r, r * 2.0f, r * 2.0f };
    }
};

} // namespace Geometry

#endif // GEOMETRY_H