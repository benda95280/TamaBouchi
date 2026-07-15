#ifndef DRAW_COLOR_GUARD_H
#define DRAW_COLOR_GUARD_H

#include <U8g2lib.h>

// RAII guard for U8G2 draw color.
// Saves the current draw color on construction and restores it on destruction.
// Usage:
//   {
//       DrawColorGuard guard(*u8g2, 2); // Set to XOR mode, restore on exit
//       // ... draw operations ...
//   } // Original color restored automatically
//
//   {
//       DrawColorGuard guard(*u8g2);    // Just save/restore, no color change
//       u8g2->setDrawColor(2);          // Change color manually
//       // ... draw operations ...
//   } // Original color restored automatically
class DrawColorGuard {
public:
    // Save current draw color and set to newColor
    DrawColorGuard(U8G2& u8g2, uint8_t newColor)
        : _u8g2(u8g2)
        , _savedColor(u8g2.getDrawColor())
    {
        _u8g2.setDrawColor(newColor);
    }

    // Save current draw color without changing it (restore-only guard)
    explicit DrawColorGuard(U8G2& u8g2)
        : _u8g2(u8g2)
        , _savedColor(u8g2.getDrawColor())
    {
    }

    // Restore original draw color
    ~DrawColorGuard() {
        _u8g2.setDrawColor(_savedColor);
    }

    // Non-copyable, non-movable (prevents accidental early destruction)
    DrawColorGuard(const DrawColorGuard&) = delete;
    DrawColorGuard& operator=(const DrawColorGuard&) = delete;
    DrawColorGuard(DrawColorGuard&&) = delete;
    DrawColorGuard& operator=(DrawColorGuard&&) = delete;

private:
    U8G2& _u8g2;
    uint8_t _savedColor;
};

#endif // DRAW_COLOR_GUARD_H
