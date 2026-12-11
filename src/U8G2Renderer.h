#ifndef U8G2_RENDERER_H
#define U8G2_RENDERER_H

#include <U8g2lib.h>
#include <Renderer.h>
#include <stdarg.h>

class U8G2Renderer : public Renderer {
public:
    U8G2Renderer(U8G2* display, int xOff, int yOff, int w, int h);

    void drawText(int x, int y, const char* str) override;
    void drawTextSafe(int x, int y, const char* format, ...) override;
    void drawCircle(int x, int y, int radius) override;
    void drawFilledCircle(int x, int y, int radius) override;
    void drawRectangle(int x, int y, int width, int height) override;
    void drawFilledRectangle(int x, int y, int width, int height) override;
    void drawLine(int x1, int y1, int x2, int y2) override;

    void setContrast(uint8_t level) override;
    void setFont(const uint8_t* font) override;

    int getXOffset() const override;
    int getYOffset() const override;
    int getWidth() const override;
    int getHeight() const override;

    void* getNativeDisplay() override;

private:
    U8G2* _u8g2;
    int _xOffset;
    int _yOffset;
    int _width;
    int _height;
};

#endif
