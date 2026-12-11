#ifndef GRAPHIC_ASSET_TYPES_H
#define GRAPHIC_ASSET_TYPES_H

#include <cstdint>
#include <cstddef>   // For size_t

const uint8_t TWO_BPP = 2;
const uint8_t ONE_BPP = 1;
const uint8_t RLE_2BPP = 3; // Represents 2-bit RLE compressed format

// This struct is now general and can be used by any system needing bitmap/spritesheet data.
struct GraphicAssetData {
    const unsigned char* bitmap = nullptr;
    int width = 0;
    int height = 0;
    uint8_t bpp = ONE_BPP; // Bits per pixel, default to 1 for standard XBMP
    int frameCount = 0;        // For spritesheets
    unsigned long frameDurationMs = 0; // For spritesheets

    // Default constructor
    GraphicAssetData() = default;

    // Constructor for static bitmaps (1bpp)
    GraphicAssetData(const unsigned char* bmp, int w, int h)
        : bitmap(bmp), width(w), height(h), bpp(ONE_BPP), frameCount(0), frameDurationMs(0) {}

    // Constructor for static 2bpp bitmaps
    GraphicAssetData(const unsigned char* bmp, int w, int h, uint8_t bitsPerPixel)
        : bitmap(bmp), width(w), height(h), bpp(bitsPerPixel), frameCount(0), frameDurationMs(0) {}

    // Constructor for spritesheets
    GraphicAssetData(const unsigned char* sheet, int frameW, int frameH, uint8_t bitsPerPixel, int fCount, unsigned long frameDuration)
        : bitmap(sheet), width(frameW), height(frameH), bpp(bitsPerPixel), frameCount(fCount), frameDurationMs(frameDuration) {}

    // Calculates the number of bytes for a single frame.
    [[nodiscard]] size_t getBytesPerFrame() const {
        if (width <= 0 || height <= 0) return 0;

        if (bpp == 1) {
            // For 1bpp, U8G2's XBMP format is column-major, but the data is typically
            // stored row by row, where each row is byte-aligned.
            return ((width + 7) / 8) * height;
        } else if (bpp == 2) {
            // For our 2bpp, it's row-major, 4 pixels per byte.
            return (size_t)((width * height * 2) / 8);
        } else if (bpp == 3) {
            // For RLE_2BPP, we can't know the exact compressed size from dimensions alone.
            // This value is only used for spritesheet frame offset calculation in 2bpp.
            // For RLE, frame offsets are computed internally by the decoder.
            // Return an estimate; the actual drawing bypasses this for RLE.
            return (size_t)((width * height * 2) / 8);
        }
        return 0; // Unsupported bpp
    }

    [[nodiscard]] bool isSpritesheet() const { return bitmap != nullptr && frameCount > 1 && getBytesPerFrame() > 0 && frameDurationMs > 0; }
    [[nodiscard]] bool isValid() const { return bitmap != nullptr && width > 0 && height > 0; }
};

#endif // GRAPHIC_ASSET_TYPES_H