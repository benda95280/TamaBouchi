#ifndef FASTDRAW_H
#define FASTDRAW_H

#include <stdint.h>
#include <U8g2lib.h>
#include <span>
#include "../GlobalMappings.h"

enum class DrawMode : uint8_t {
    Clear = 0,  // Erase pixel (Black)
    Solid = 1,  // Draw pixel (White)
    XOR   = 2   // Invert pixel (XOR)
};

class FastDraw {
public:
    static void init(U8G2* u8g2);
    
    // Draw a single pixel directly to buffer (Handles R2 rotation: x = w-1-x, y = h-1-y)
    static inline void drawPixel(int x, int y, DrawMode mode) {
        if (x < 0 || x >= _width || y < 0 || y >= _height || !_buffer) return;

        // Apply R2 Rotation Mapping
        int physX = _width - 1 - x;
        int physY = _height - 1 - y;

        // SSD1306 Vertical Page Structure
        // Index = X + (Y / 8) * Width
        // Bit   = Y % 8
        int idx = physX + (physY >> 3) * _width;
        uint8_t mask = 1 << (physY & 7);

        if (mode == DrawMode::Solid)       _buffer[idx] |= mask;  // Set
        else if (mode == DrawMode::Clear)  _buffer[idx] &= ~mask; // Clear
        else                               _buffer[idx] ^= mask;  // XOR
    }
    
    // Optimized vertical line for Rain
    static void drawVLine(int x, int y, int h, DrawMode mode);
    
    // Optimized 2x2 block for Snow/Heavy particles
    static void drawBox2x2(int x, int y, DrawMode mode);
    
    static inline void drawHLine(int x, int y, int w, DrawMode mode) {
        if (y < 0 || y >= _height || !_buffer || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > _width) w = _width - x;
        if (w <= 0) return;
        
        int physY = _height - 1 - y;
        uint8_t mask = 1 << (physY & 7);
        int baseIdx = (physY >> 3) * _width;
        
        // Apply R2 Rotation mapping (Draw from right to left)
        for (int i = 0; i < w; ++i) {
            int physX = _width - 1 - (x + i);
            int idx = physX + baseIdx;
            if (mode == DrawMode::Solid)       _buffer[idx] |= mask;
            else if (mode == DrawMode::Clear)  _buffer[idx] &= ~mask;
            else                               _buffer[idx] ^= mask;
        }
    }

    // --- 3D Page Flip Transition ---
    static void applyPageFlip3D(std::span<uint8_t> liveBuffer, std::span<const uint8_t> srcBuffer, int w_disp, int h_disp, float angle);

private:
    static uint8_t* _buffer;
    static int _width;
    static int _height;
};

#endif
