#ifndef FASTDRAW_H
#define FASTDRAW_H

#include <stdint.h>
#include <cmath>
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

    static inline uint8_t* getBuffer() { return _buffer; }
    static inline int getWidth() { return _width; }
    static inline int getHeight() { return _height; }

    static inline uint8_t* getRowPtrAndMask(int y, uint8_t& outMask) {
        const int physY = (_height - 1) - y;
        outMask = static_cast<uint8_t>(1u << (physY & 7));
        return _buffer + (physY >> 3) * _width;
    }
    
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
    
    static void fillRowSpanW32(uint8_t* p, int w, uint8_t mask, DrawMode mode);

    static inline void fillRowSpan(uint8_t* rowPtr, int x, int w, uint8_t mask, DrawMode mode) {
        if (!rowPtr || w <= 0) return;
        if (x < 0) { w += x; x = 0; }
        if (x + w > _width) w = _width - x;
        if (w <= 0) return;

        uint8_t* p = rowPtr + (_width - x - w);
        if (w >= 8) {
            fillRowSpanW32(p, w, mask, mode);
            return;
        }
        if (mode == DrawMode::Solid) {
            while (w-- > 0) *p++ |= mask;
        } else if (mode == DrawMode::Clear) {
            const uint8_t invMask = static_cast<uint8_t>(~mask);
            while (w-- > 0) *p++ &= invMask;
        } else {
            while (w-- > 0) *p++ ^= mask;
        }
    }

    static inline void drawHLine(int x, int y, int w, DrawMode mode) {
        if (y < 0 || y >= _height || !_buffer || w <= 0) return;
        uint8_t mask = 0;
        uint8_t* rowPtr = getRowPtrAndMask(y, mask);
        fillRowSpan(rowPtr, x, w, mask, mode);
    }

    // Fast 2x2 clear for aligned even logical coordinates on standard 128x64 R2 buffer
    static inline void clearAligned2x2(int logX, int logY) {
        if (!_buffer || _height != SCREEN_HEIGHT || logX < 0 || logX + 1 >= _width || logY < 0 || logY + 1 >= _height) return;
        int physX = _width - 1 - logX;
        int physYNext = _height - 1 - (logY + 1);
        int idx = physX + (physYNext >> 3) * _width;
        uint8_t clearPair = static_cast<uint8_t>(~(0x03u << (physYNext & 7)));
        _buffer[idx] &= clearPair;
        _buffer[idx - 1] &= clearPair;
    }

    // Deterministic 32-bit bitwise spatial hash in [0, 1023]
    static inline uint16_t spatialHash1024(int x, int y) {
        uint32_t seed = (static_cast<uint32_t>(x) * 73856093u) ^ (static_cast<uint32_t>(y) * 19349663u);
        seed = (seed ^ (seed >> 16)) * 0x85ebca6bu;
        return static_cast<uint16_t>(seed & 0x3FFu);
    }

    static inline uint16_t densityToThreshold1024(float density) {
        if (density <= 0.0f) return 0;
        if (density >= 1.0f) return 1024;
        const float scaled = ceilf(density * 1024.0f);
        return (scaled >= 1024.0f) ? 1024u : static_cast<uint16_t>(scaled);
    }

    // Deterministic 32-bit bitwise spatial hash in [0.0f, 1.0f) for banding-free dithering
    static inline float spatialDither01(int x, int y) {
        return static_cast<float>(spatialHash1024(x, y)) * (1.0f / 1024.0f);
    }

    static inline bool spatialDither(int x, int y, float density) {
        return spatialDither01(x, y) < density;
    }

    static inline bool spatialDither1024(int x, int y, uint16_t threshold1024) {
        return spatialHash1024(x, y) < threshold1024;
    }

    // --- 3D Page Flip Transition ---
    static void applyPageFlip3D(std::span<uint8_t> liveBuffer, std::span<const uint8_t> srcBuffer, int w_disp, int h_disp, float angle);

private:
    static uint8_t* _buffer;
    static int _width;
    static int _height;
};

#endif
