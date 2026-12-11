#ifndef PHYSICS_UTILS_H
#define PHYSICS_UTILS_H

#include "Geometry.h"

namespace PhysicsUtils {

enum EdgeHit : uint8_t {
    NONE = 0,
    LEFT = 1 << 0,
    RIGHT = 1 << 1,
    TOP = 1 << 2,
    BOTTOM = 1 << 3,
    HORIZONTAL = LEFT | RIGHT,
    VERTICAL = TOP | BOTTOM,
    ANY = HORIZONTAL | VERTICAL
};

/**
 * Applies velocity to position and bounces off the edges of a bounding box.
 * @param x Current x position (modified)
 * @param y Current y position (modified)
 * @param vx Current x velocity (modified on bounce)
 * @param vy Current y velocity (modified on bounce)
 * @param bounds The bounding box to bounce within
 * @param bounciness How much velocity is preserved after a bounce (0.0 to 1.0)
 * @param dt_factor Optional delta time factor (default 1.0)
 * @return A bitmask of EdgeHit indicating which edges were hit.
 */
inline uint8_t applyVelocityAndBounce(float& x, float& y, float& vx, float& vy, 
                                   const Geometry::Rect& bounds, 
                                   float bounciness = 0.7f, 
                                   float dt_factor = 1.0f) {
    uint8_t hitMask = NONE;
    x += vx * dt_factor;
    y += vy * dt_factor;

    if (x < bounds.x) {
        x = bounds.x;
        vx *= -bounciness;
        hitMask |= LEFT;
    } else if (x >= bounds.x + bounds.w) {
        x = bounds.x + bounds.w - 1;
        vx *= -bounciness;
        hitMask |= RIGHT;
    }

    if (y < bounds.y) {
        y = bounds.y;
        vy *= -bounciness;
        hitMask |= TOP;
    } else if (y >= bounds.y + bounds.h) {
        y = bounds.y + bounds.h - 1;
        vy *= -bounciness;
        hitMask |= BOTTOM;
    }
    
    return hitMask;
}

} // namespace PhysicsUtils

#endif // PHYSICS_UTILS_H
