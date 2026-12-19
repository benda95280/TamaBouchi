#ifndef ASSET_DRAWER_H
#define ASSET_DRAWER_H

#include "Renderer.h"
#include "GraphicAssetTypes.h"
#include <span>

class AssetDrawer {
public:
    // Shared buffer for RLE decoding (1.5KB) to prevent heap fragmentation.
    // Covers maximum transformable sprite size (32x38 = 1216 pixels with margin).
    static constexpr size_t MAX_DECODE_BUFFER = 1536;
    static uint8_t sharedDecodeBuf[MAX_DECODE_BUFFER];

    // Main drawing function that handles different asset types
    static void draw(Renderer& renderer, int x, int y, const GraphicAssetData& asset, int frame = 0);

    // NEW HELPER: Gets the state of a single pixel from an asset
    // Returns: -1 for transparent/off, 0 for black, 1 for white
    [[nodiscard]] static int getPixelState(const GraphicAssetData& asset, int x, int y);
    static void decodeRleFrame(const GraphicAssetData& asset, std::span<uint8_t> outBuffer, int frame);
    static uint8_t* prepareRleDecodeBuf(const GraphicAssetData& asset, int frame);
    static void drawTransformed(Renderer& renderer, int centerX, int centerY, const GraphicAssetData& asset,
                                int frame, float scale, float angleDeg = 0.0f,
                                bool useCustomPivot = false, float pivotX = 0.0f, float pivotY = 0.0f);

private:
    static size_t skipRlePixels(const uint8_t* data, size_t maxBytes, int pixelsToSkip);
    static size_t skipVCol8Frames(const uint8_t* data, size_t maxBytes, int frameW, int frameH, int framesToSkip);
    // Specific drawing implementation for our 2bpp format
    static void draw2bpp(Renderer& renderer, int x, int y, int width, int height, std::span<const uint8_t> data);
    // Specific drawing implementation for RLE 2bpp format
    static void drawRle2bpp(Renderer& renderer, int x, int y, int frameW, int frameH, std::span<const uint8_t> data, int frame);
    // Specific drawing implementation for vertical-page column RLE (R2 bit order)
    static void drawRleVCol8(Renderer& renderer, int x, int y, int frameW, int frameH, std::span<const uint8_t> data, int frame);
};

#endif // ASSET_DRAWER_H