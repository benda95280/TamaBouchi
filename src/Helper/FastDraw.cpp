#include "FastDraw.h"
#include <string.h>
#include <math.h>
#include "GlobalMappings.h"
#include "TrigUtils.h"

uint8_t* FastDraw::_buffer = nullptr;
int FastDraw::_width = SCREEN_WIDTH;
int FastDraw::_height = SCREEN_HEIGHT;

void FastDraw::init(U8G2* u8g2) {
    if (u8g2) {
        _buffer = u8g2->getBufferPtr();
        _width = u8g2->getDisplayWidth();
        _height = u8g2->getDisplayHeight();
    }
}

void FastDraw::drawVLine(int x, int y, int h, DrawMode mode) {
    if (!_buffer || x < 0 || x >= _width || h <= 0) return;
    
    // 1. Clip logical Y bounds
    if (y < 0) { h += y; y = 0; }
    if (y + h > _height) { h = _height - y; }
    if (h <= 0) return;

    // 2. Map to Physical Coordinates (180 degree rotation)
    int physX = _width - 1 - x;
    int physY_bottom = _height - 1 - y;              // Lowest physical pixel
    int physY_top = _height - 1 - (y + h - 1);       // Highest physical pixel

    int page_top = physY_top >> 3;                   // physY_top / 8
    int page_bottom = physY_bottom >> 3;             // physY_bottom / 8

    // 3. Stride direct writing across pages
    uint8_t* ptr = &_buffer[physX + page_top * _width];
    for (int page = page_top; page <= page_bottom; ++page) {
        uint8_t mask = 0xFF;
        if (page == page_top) {
            mask &= (0xFF << (physY_top & 7));
        }
        if (page == page_bottom) {
            mask &= (0xFF >> (7 - (physY_bottom & 7)));
        }

        if (mode == DrawMode::Solid)       *ptr |= mask;
        else if (mode == DrawMode::Clear)  *ptr &= ~mask;
        else                               *ptr ^= mask;

        ptr += _width;
    }
}

void FastDraw::drawBox2x2(int x, int y, DrawMode mode) {
    drawPixel(x, y, mode);
    drawPixel(x+1, y, mode);
    drawPixel(x, y+1, mode);
    drawPixel(x+1, y+1, mode);
}

void FastDraw::applyPageFlip3D(std::span<uint8_t> liveBuffer, std::span<const uint8_t> srcBuffer, int w_disp, int h_disp, float angle) {
    if (liveBuffer.empty() || srcBuffer.empty() || w_disp != SCREEN_WIDTH || h_disp != SCREEN_HEIGHT) return;

    // Clear target buffer in one call
    memset(liveBuffer.data(), 0, liveBuffer.size());
    
    int srcY_map[SCREEN_HEIGHT];
    int widths_map[SCREEN_HEIGHT];
    for(int i = 0; i < SCREEN_HEIGHT; i++) { srcY_map[i] = -1; widths_map[i] = 0; }
    
    float cosTheta = TrigUtils::fastCos(angle);
    float sinTheta = TrigUtils::fastSin(angle);
    int maxY = 0;
    
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        float y_rot = y * cosTheta;
        float z_rot = y * sinTheta;
        float scale = PAGE_FLIP_PERSPECTIVE_Z / (PAGE_FLIP_PERSPECTIVE_Z + z_rot);
        int yp = (int)(y_rot * scale);
        if (yp >= 0 && yp < SCREEN_HEIGHT) {
            srcY_map[yp] = y;
            widths_map[yp] = (int)(SCREEN_WIDTH * scale);
            if (yp > maxY) maxY = yp;
        }
    }
    
    // Fill projection gaps
    int last_src = 0;
    int last_w = SCREEN_WIDTH;
    for (int yp = 0; yp <= maxY; yp++) {
        if (srcY_map[yp] == -1) {
            srcY_map[yp] = last_src;
            widths_map[yp] = last_w;
        } else {
            last_src = srcY_map[yp];
            widths_map[yp] = last_w;
        }
    }

    uint8_t* livePtr = liveBuffer.data();
    const uint8_t* srcPtr = srcBuffer.data();

    // Scanline-constant direct page blit
    for (int yp = 0; yp <= maxY; yp++) {
        int sy = srcY_map[yp];
        int w = widths_map[yp];
        if (w <= 0) continue; 

        int x_off = (SCREEN_WIDTH / 2) - (w / 2);
        
        int step_fp = (SCREEN_WIDTH << 16) / w;
        int sx_fp = 0;

        int start_xp = std::max(0, x_off);
        int end_xp = std::min((int)SCREEN_WIDTH, x_off + w);

        if (x_off < 0) { 
            sx_fp += step_fp * (-x_off); 
        }

        // Destination physical coordinates (R2 mapping)
        int dPhysY = 63 - yp;
        int dBase = (dPhysY >> 3) * SCREEN_WIDTH;
        uint8_t dMask = (1 << (dPhysY & 7));

        // Source physical coordinates
        int sPhysY = 63 - sy;
        int sBase = (sPhysY >> 3) * SCREEN_WIDTH;
        uint8_t sMask = (1 << (sPhysY & 7));

        for (int xp = start_xp; xp < end_xp; xp++) {
            int sx = sx_fp >> 16;
            if (sx >= SCREEN_WIDTH) sx = SCREEN_WIDTH - 1;

            int sPhysX = 127 - sx;
            int dPhysX = 127 - xp;

            bool isBorder = (yp == 0 || yp == maxY || xp == x_off || xp == x_off + w - 1);
            bool srcPixelOn = (srcPtr[sBase + sPhysX] & sMask) != 0;

            if (isBorder || srcPixelOn) {
                livePtr[dBase + dPhysX] |= dMask;
            }
            sx_fp += step_fp;
        }
    }
}   