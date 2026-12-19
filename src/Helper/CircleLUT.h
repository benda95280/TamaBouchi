#ifndef CIRCLE_LUT_H
#define CIRCLE_LUT_H

#include <cstdint>

// Compile-time lookup table for half-widths of filled circles with radius 1..16.
struct CircleLUT {
    uint8_t widths[17][33];

    consteval CircleLUT() : widths{} {
        for (int r = 1; r <= 16; ++r) {
            int x_w = 0;
            int y_w = r;
            int d_w = 3 - 2 * r;

            while (x_w <= y_w) {
                widths[r][r + x_w] = static_cast<uint8_t>(y_w);
                widths[r][r - x_w] = static_cast<uint8_t>(y_w);
                widths[r][r + y_w] = static_cast<uint8_t>(x_w);
                widths[r][r - y_w] = static_cast<uint8_t>(x_w);

                if (d_w < 0) {
                    d_w += 4 * x_w + 6;
                } else {
                    d_w += 4 * (x_w - y_w) + 10;
                    y_w--;
                }
                x_w++;
            }

            uint8_t current_width = widths[r][r];
            for (int y = r; y >= 0; --y) {
                if (widths[r][r + y] == 0 && y != r) {
                    widths[r][r + y] = current_width;
                    widths[r][r - y] = current_width;
                } else {
                    current_width = widths[r][r + y];
                }
            }
        }
    }
};

inline constexpr CircleLUT CIRCLE_WIDTHS;

#endif // CIRCLE_LUT_H
