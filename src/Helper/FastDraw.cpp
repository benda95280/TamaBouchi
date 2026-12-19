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
    if (!_buffer || x <= -2 || x >= _width || y <= -2 || y >= _height) return;

    if (x >= 0 && x + 1 < _width && y >= 0 && y + 1 < _height) {
        const int physX0 = (_width - 1) - x;
        const int physY0 = (_height - 1) - y;
        const int page0 = physY0 >> 3;
        const int bit0 = physY0 & 7;
        uint8_t* dst = &_buffer[page0 * _width + physX0];

        if (bit0 > 0) {
            const uint8_t mask = static_cast<uint8_t>(3u << (bit0 - 1));
            if (mode == DrawMode::Solid) {
                dst[0] |= mask;
                dst[-1] |= mask;
            } else if (mode == DrawMode::Clear) {
                const uint8_t inv = static_cast<uint8_t>(~mask);
                dst[0] &= inv;
                dst[-1] &= inv;
            } else {
                dst[0] ^= mask;
                dst[-1] ^= mask;
            }
        } else {
            uint8_t* dstTop = dst - _width;
            if (mode == DrawMode::Solid) {
                dst[0] |= 0x01u;
                dst[-1] |= 0x01u;
                dstTop[0] |= 0x80u;
                dstTop[-1] |= 0x80u;
            } else if (mode == DrawMode::Clear) {
                dst[0] &= 0xFEu;
                dst[-1] &= 0xFEu;
                dstTop[0] &= 0x7Fu;
                dstTop[-1] &= 0x7Fu;
            } else {
                dst[0] ^= 0x01u;
                dst[-1] ^= 0x01u;
                dstTop[0] ^= 0x80u;
                dstTop[-1] ^= 0x80u;
            }
        }
        return;
    }

    drawPixel(x, y, mode);
    drawPixel(x + 1, y, mode);
    drawPixel(x, y + 1, mode);
    drawPixel(x + 1, y + 1, mode);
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
            last_w = widths_map[yp];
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
        const int dPhysY = (SCREEN_HEIGHT - 1) - yp;
        uint8_t* dstRow = livePtr + ((dPhysY >> 3) * SCREEN_WIDTH);
        const uint8_t dMask = static_cast<uint8_t>(1u << (dPhysY & 7));

        if (yp == 0 || yp == maxY) {
            uint8_t* dp = dstRow + (SCREEN_WIDTH - 1 - start_xp);
            for (int xp = start_xp; xp < end_xp; ++xp) {
                *dp-- |= dMask;
            }
            continue;
        }

        int innerStart = start_xp;
        int innerEnd = end_xp;
        if (x_off >= start_xp && x_off < end_xp) {
            dstRow[SCREEN_WIDTH - 1 - x_off] |= dMask;
            innerStart = x_off + 1;
            sx_fp += step_fp;
        }
        const int rightX = x_off + w - 1;
        if (rightX >= innerStart && rightX < end_xp) {
            dstRow[SCREEN_WIDTH - 1 - rightX] |= dMask;
            innerEnd = rightX;
        }

        // Source physical coordinates
        const int sPhysY = (SCREEN_HEIGHT - 1) - sy;
        const uint8_t sMask = static_cast<uint8_t>(1u << (sPhysY & 7));
        const uint8_t* srcRow = srcPtr + ((sPhysY >> 3) * SCREEN_WIDTH) + (SCREEN_WIDTH - 1);
        uint8_t* dp = dstRow + (SCREEN_WIDTH - 1 - innerStart);

        for (int xp = innerStart; xp < innerEnd; ++xp) {
            int sx = sx_fp >> 16;
            if (sx >= SCREEN_WIDTH) sx = SCREEN_WIDTH - 1;

            if (srcRow[-sx] & sMask) {
                *dp |= dMask;
            }
            --dp;
            sx_fp += step_fp;
        }
    }
}

void FastDraw::fillRowSpanW32(uint8_t* p, int w, uint8_t mask, DrawMode mode) {
    using u32_alias = uint32_t __attribute__((__may_alias__));

    auto applySpan = [&](uint8_t m8, auto op) {
        while (w > 0 && (reinterpret_cast<uintptr_t>(p) & 3u)) { op(*p++, m8); --w; }
        const uint32_t m32 = static_cast<uint32_t>(m8) * 0x01010101u;
        auto* p32 = reinterpret_cast<u32_alias*>(p);
        while (w >= 4) { op(*p32++, m32); w -= 4; }
        p = reinterpret_cast<uint8_t*>(p32);
        while (w-- > 0) op(*p++, m8);
    };

    if (mode == DrawMode::Solid) {
        applySpan(mask, [](auto& dst, auto m) { dst |= m; });
    } else if (mode == DrawMode::Clear) {
        applySpan(static_cast<uint8_t>(~mask), [](auto& dst, auto m) { dst &= m; });
    } else {
        applySpan(mask, [](auto& dst, auto m) { dst ^= m; });
    }
}