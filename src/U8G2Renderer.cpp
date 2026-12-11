#include "U8G2Renderer.h"
#include <stdio.h>

U8G2Renderer::U8G2Renderer(U8G2* display, int xOff, int yOff, int w, int h)
    : _u8g2(display), _xOffset(xOff), _yOffset(yOff), _width(w), _height(h) {}

void U8G2Renderer::drawText(int x, int y, const char* str) { _u8g2->drawStr(_xOffset + x, _yOffset + y, str); }
void U8G2Renderer::drawTextSafe(int x, int y, const char* format, ...) {
    char buffer[64];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    _u8g2->drawStr(_xOffset + x, _yOffset + y, buffer);
}
void U8G2Renderer::drawCircle(int x, int y, int radius) { _u8g2->drawCircle(_xOffset + x, _yOffset + y, radius); }
void U8G2Renderer::drawFilledCircle(int x, int y, int radius) { _u8g2->drawDisc(_xOffset + x, _yOffset + y, radius); }
void U8G2Renderer::drawRectangle(int x, int y, int width, int height) { _u8g2->drawFrame(_xOffset + x, _yOffset + y, width, height); }
void U8G2Renderer::drawFilledRectangle(int x, int y, int width, int height) { _u8g2->drawBox(_xOffset + x, _yOffset + y, width, height); }
void U8G2Renderer::drawLine(int x1, int y1, int x2, int y2) { _u8g2->drawLine(_xOffset + x1, _yOffset + y1, _xOffset + x2, _yOffset + y2); }
void U8G2Renderer::setContrast(uint8_t level) { _u8g2->setContrast(level); }
void U8G2Renderer::setFont(const uint8_t* font) { _u8g2->setFont(font); }
int U8G2Renderer::getXOffset() const { return _xOffset; }
int U8G2Renderer::getYOffset() const { return _yOffset; }
int U8G2Renderer::getWidth() const { return _width; }
int U8G2Renderer::getHeight() const { return _height; }
void* U8G2Renderer::getNativeDisplay() { return _u8g2; }
