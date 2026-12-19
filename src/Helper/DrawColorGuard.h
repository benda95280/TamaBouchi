#ifndef DRAW_COLOR_GUARD_H
#define DRAW_COLOR_GUARD_H

#include <U8g2lib.h>

class DrawColorGuard {
public:
    explicit DrawColorGuard(U8G2* display)
        : _display(display), _originalColor(display ? display->getDrawColor() : 1) {}
    DrawColorGuard(U8G2* display, uint8_t newColor)
        : _display(display), _originalColor(display ? display->getDrawColor() : 1) {
        if (_display) _display->setDrawColor(newColor);
    }
    ~DrawColorGuard() {
        if (_display) _display->setDrawColor(_originalColor);
    }
private:
    U8G2* _display;
    uint8_t _originalColor;
};

#endif