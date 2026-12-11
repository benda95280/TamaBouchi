#include "AssetDrawer.h"
#include <U8g2lib.h>
#include <cstring>
#include <span>
#include "../DebugUtils.h"
#include "FastDraw.h"

uint8_t AssetDrawer::sharedDecodeBuf[AssetDrawer::MAX_DECODE_BUFFER];

void AssetDrawer::draw(Renderer& renderer, int x, int y, const GraphicAssetData& asset, int frame) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2 || !asset.isValid()) return;

    const unsigned char* bitmapPtr = asset.bitmap;
    if (asset.isSpritesheet() && frame < asset.frameCount && asset.bpp != RLE_2BPP) {
        bitmapPtr += (frame * asset.getBytesPerFrame());
    }

    if (asset.bpp == TWO_BPP) {
        draw2bpp(renderer, x, y, asset.width, asset.height, std::span<const uint8_t>(bitmapPtr, asset.getBytesPerFrame()));
    } else if (asset.bpp == RLE_2BPP) {
        size_t safeUpperBound = asset.width * asset.height * 2; 
        drawRle2bpp(renderer, x, y, asset.width, asset.height, std::span<const uint8_t>(bitmapPtr, safeUpperBound), asset.isSpritesheet() ? frame : 0);
    } else {
        u8g2->setBitmapMode(1);
        u8g2->drawXBMP(renderer.getXOffset() + x, renderer.getYOffset() + y, asset.width, asset.height, bitmapPtr);
        u8g2->setBitmapMode(0);
    }
}

void AssetDrawer::draw2bpp(Renderer& renderer, int screenX, int screenY, int width, int height, std::span<const uint8_t> data) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2 || data.empty()) return;

    int rX = renderer.getXOffset() + screenX;
    int rY = renderer.getYOffset() + screenY;
    uint8_t originalColor = u8g2->getDrawColor();

    FastDraw::init(u8g2);

    size_t byteIdx = 0;
    size_t maxBytes = data.size();

    for (int y = 0; y < height; ++y) {
        int drawY = rY + y;
        if (drawY < 0 || drawY >= SCREEN_HEIGHT) {
            byteIdx += (width + 3) >> 2;
            continue;
        }

        for (int x = 0; x < width; x += 4) {
            if (byteIdx >= maxBytes) break;
            uint8_t byteVal = pgm_read_byte(&data[byteIdx++]);

            // Pixel 0 (MSB: bits 7..6)
            uint8_t p0 = (byteVal >> 6) & 0b11;
            if (p0 == 0b00) FastDraw::drawPixel(rX + x, drawY, DrawMode::Clear);
            else if (p0 == 0b01) FastDraw::drawPixel(rX + x, drawY, DrawMode::Solid);

            // Pixel 1 (bits 5..4)
            if (x + 1 < width) {
                uint8_t p1 = (byteVal >> 4) & 0b11;
                if (p1 == 0b00) FastDraw::drawPixel(rX + x + 1, drawY, DrawMode::Clear);
                else if (p1 == 0b01) FastDraw::drawPixel(rX + x + 1, drawY, DrawMode::Solid);
            }

            // Pixel 2 (bits 3..2)
            if (x + 2 < width) {
                uint8_t p2 = (byteVal >> 2) & 0b11;
                if (p2 == 0b00) FastDraw::drawPixel(rX + x + 2, drawY, DrawMode::Clear);
                else if (p2 == 0b01) FastDraw::drawPixel(rX + x + 2, drawY, DrawMode::Solid);
            }

            // Pixel 3 (LSB: bits 1..0)
            if (x + 3 < width) {
                uint8_t p3 = byteVal & 0b11;
                if (p3 == 0b00) FastDraw::drawPixel(rX + x + 3, drawY, DrawMode::Clear);
                else if (p3 == 0b01) FastDraw::drawPixel(rX + x + 3, drawY, DrawMode::Solid);
            }
        }
    }
    
    u8g2->setDrawColor(originalColor);
}

int AssetDrawer::getPixelState(const GraphicAssetData& asset, int x, int y) {
    if (!asset.isValid() || x < 0 || x >= asset.width || y < 0 || y >= asset.height) {
        return -1;
    }

    if (asset.bpp == ONE_BPP) {
        const unsigned char* bytePtr = asset.bitmap + (y / 8) * asset.width + x;
        uint8_t bitMask = 1 << (y % 8);
        return (pgm_read_byte(bytePtr) & bitMask) ? 1 : -1;
    } else if (asset.bpp == TWO_BPP) {
        int pixel_index = y * asset.width + x;
        int byte_index = pixel_index >> 2;
        int bit_shift = 6 - ((pixel_index & 3) << 1);
        uint8_t packed_byte = pgm_read_byte(asset.bitmap + byte_index);
        uint8_t pixel_value = (packed_byte >> bit_shift) & 0b11;

        switch (pixel_value) {
            case 0b00: return 0;  // Black
            case 0b01: return 1;  // White
            case 0b10: return -1; // Transparent
            case 0b11: return -1; // Reserved
        }
    } else if (asset.bpp == RLE_2BPP) {
        debugPrint(DebugFeature::SYSTEM, "CRITICAL: getPixelState called on RLE image! Operation aborted.");
        return -1;
    }

    return -1;
}

void AssetDrawer::decodeRleFrame(const GraphicAssetData& asset, std::span<uint8_t> outBuffer, int frame) {
    if (!asset.isValid() || asset.bpp != RLE_2BPP || outBuffer.empty()) return;
    
    if (frame >= asset.frameCount && asset.frameCount > 0) frame = asset.frameCount - 1;

    int targetPixels = asset.width * asset.height;
    int pixelsToSkip = frame * targetPixels;
    int i = 0;
    int maxSafeBytes = 8192 * 2;

    while (pixelsToSkip > 0 && i < maxSafeBytes) {
        uint8_t byte = pgm_read_byte(&asset.bitmap[i++]);
        uint8_t len = (byte >> 2) + 1;
        pixelsToSkip -= len;
    }

    int drawnPixels = 0;
    while (drawnPixels < targetPixels && i < maxSafeBytes) {
        uint8_t byte = pgm_read_byte(&asset.bitmap[i++]);
        uint8_t color = byte & 0b11;
        uint8_t len = (byte >> 2) + 1;

        if (drawnPixels + len > targetPixels) { len = targetPixels - drawnPixels; }

        if (drawnPixels + len <= (int)outBuffer.size()) {
            uint8_t fillVal = (color == 0) ? 0 : (color == 1 ? 1 : 0xFF);
            memset(&outBuffer[drawnPixels], fillVal, len);
        }
        drawnPixels += len;
    }
}

void AssetDrawer::drawRle2bpp(Renderer& renderer, int screenX, int screenY, int frameW, int frameH, std::span<const uint8_t> data, int frame) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    int rX = renderer.getXOffset() + screenX;
    int rY = renderer.getYOffset() + screenY;
    uint8_t originalColor = u8g2->getDrawColor();

    int targetPixels = frameW * frameH;
    int pixelsToSkip = frame * targetPixels;
    size_t i = 0;
    size_t maxSafeBytes = data.size();

    while (pixelsToSkip > 0 && i < maxSafeBytes) {
        uint8_t byte = pgm_read_byte(&data[i++]);
        uint8_t len = (byte >> 2) + 1;
        pixelsToSkip -= len;
    }

    int drawnPixels = 0;
    int curX = 0;
    int curY = 0;

    FastDraw::init(u8g2);

    while (drawnPixels < targetPixels && i < maxSafeBytes) {
        uint8_t byte = pgm_read_byte(&data[i++]);
        uint8_t color = byte & 0b11;
        uint8_t len = (byte >> 2) + 1;

        if (drawnPixels + len > targetPixels) {
            len = targetPixels - drawnPixels;
        }

        if (color != 2 && color != 3) {
            FastDraw::drawHLine(rX + curX, rY + curY, len, color == 0 ? DrawMode::Clear : DrawMode::Solid);
        }

        drawnPixels += len;
        curX += len;
        while (curX >= frameW) {
            curX -= frameW;
            curY++;
        }
    }
    u8g2->setDrawColor(originalColor);
}