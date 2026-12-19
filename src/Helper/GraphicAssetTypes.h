#ifndef GRAPHIC_ASSET_TYPES_H
#define GRAPHIC_ASSET_TYPES_H

#include <cstdint>
#include <cstddef>   // For size_t

const uint8_t TWO_BPP = 2;
const uint8_t ONE_BPP = 1;
const uint8_t RLE_2BPP = 3;   // Represents 2-bit horizontal RLE compressed format
const uint8_t RLE_VCOL8 = 4;  // Represents 8px-tall vertical-page column RLE (R2 bit order: bit 7=top, bit 0=bottom)

// Packed bitmap / spritesheet descriptor (16 bytes on 32-bit ESP32).
struct GraphicAssetData {
    const unsigned char* bitmap = nullptr;
    uint32_t frameDurationMs = 0; // For spritesheets
    uint16_t width = 0;
    uint16_t height = 0;
    uint16_t frameCount = 0;      // For spritesheets
    uint8_t bpp = ONE_BPP;        // Bits per pixel, default to 1 for standard XBMP

    // Default constructor
    constexpr GraphicAssetData() = default;

    // Constructor for static bitmaps (1bpp)
    constexpr GraphicAssetData(const unsigned char* bmp, int w, int h)
        : bitmap(bmp), frameDurationMs(0), width(static_cast<uint16_t>(w)), height(static_cast<uint16_t>(h)), frameCount(0), bpp(ONE_BPP) {}

    // Constructor for static 2bpp bitmaps
    constexpr GraphicAssetData(const unsigned char* bmp, int w, int h, uint8_t bitsPerPixel)
        : bitmap(bmp), frameDurationMs(0), width(static_cast<uint16_t>(w)), height(static_cast<uint16_t>(h)), frameCount(0), bpp(bitsPerPixel) {}

    // Constructor for spritesheets
    constexpr GraphicAssetData(const unsigned char* sheet, int frameW, int frameH, uint8_t bitsPerPixel, int fCount, unsigned long frameDuration)
        : bitmap(sheet), frameDurationMs(static_cast<uint32_t>(frameDuration)), width(static_cast<uint16_t>(frameW)), height(static_cast<uint16_t>(frameH)), frameCount(static_cast<uint16_t>(fCount)), bpp(bitsPerPixel) {}

    // Calculates the number of bytes for a single frame.
    [[nodiscard]] constexpr size_t getBytesPerFrame() const {
        if (width == 0 || height == 0) return 0;

        if (bpp == 1) {
            // For 1bpp, U8G2's XBMP format is row-major, LSB-first, with byte-aligned rows.
            return static_cast<size_t>((width + 7) / 8) * height;
        } else if (bpp == 2) {
            // For our 2bpp, it's row-major, 4 pixels per byte.
            return static_cast<size_t>((width * height * 2) / 8);
        } else if (bpp == RLE_2BPP || bpp == RLE_VCOL8) {
            // For compressed formats, exact byte size isn't known from dimensions alone.
            // Frame offsets are computed internally by the decoder.
            // Return an estimate; actual drawing bypasses this for RLE formats.
            return static_cast<size_t>((width * height * 2) / 8);
        }
        return 0; // Unsupported bpp
    }

    [[nodiscard]] constexpr bool isSpritesheet() const { return bitmap != nullptr && frameCount > 1 && getBytesPerFrame() > 0 && frameDurationMs > 0; }
    [[nodiscard]] constexpr bool isValid() const { return bitmap != nullptr && width > 0 && height > 0; }
};

#endif // GRAPHIC_ASSET_TYPES_H