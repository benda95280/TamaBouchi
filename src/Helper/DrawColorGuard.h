#ifndef DRAW_COLOR_GUARD_H
#define DRAW_COLOR_GUARD_H

#include <U8g2lib.h>

class DrawColorGuard {
public:
    DrawColorGuard(U8G2* display, uint8_t newColor)
        : _display(display), _originalColor(display->getDrawColor()) {
        _display->setDrawColor(newColor);
    }
    ~DrawColorGuard() {
        _display->setDrawColor(_originalColor);
    }
private:
    U8G2* _display;
    uint8_t _originalColor;
};

#endif