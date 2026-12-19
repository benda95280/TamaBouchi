#include "AssetDrawer.h"
#include <U8g2lib.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include "../DebugUtils.h"
#include "FastDraw.h"
#include "TrigUtils.h"
#include "FixedPoint.h"

uint8_t AssetDrawer::sharedDecodeBuf[AssetDrawer::MAX_DECODE_BUFFER];

void AssetDrawer::draw(Renderer& renderer, int x, int y, const GraphicAssetData& asset, int frame) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2 || !asset.isValid()) return;

    const unsigned char* bitmapPtr = asset.bitmap;
    int safeFrame = (frame < 0) ? 0 : ((asset.frameCount > 0 && frame >= asset.frameCount) ? asset.frameCount - 1 : frame);
    if (asset.isSpritesheet() && asset.bpp != RLE_2BPP && asset.bpp != RLE_VCOL8) {
        bitmapPtr += (safeFrame * asset.getBytesPerFrame());
    }

    if (asset.bpp == TWO_BPP) {
        draw2bpp(renderer, x, y, asset.width, asset.height, std::span<const uint8_t>(bitmapPtr, asset.getBytesPerFrame()));
    } else if (asset.bpp == RLE_2BPP) {
        size_t safeUpperBound = static_cast<size_t>(asset.width) * static_cast<size_t>(asset.height) * 2u; 
        drawRle2bpp(renderer, x, y, asset.width, asset.height, std::span<const uint8_t>(bitmapPtr, safeUpperBound), asset.isSpritesheet() ? safeFrame : 0);
    } else if (asset.bpp == RLE_VCOL8) {
        size_t pages = static_cast<size_t>((asset.height + 7) >> 3);
        size_t frameCountSafe = (asset.frameCount > 1) ? static_cast<size_t>(asset.frameCount) : 1u;
        size_t safeUpperBound = static_cast<size_t>(asset.width) * pages * 3u * frameCountSafe;
        drawRleVCol8(renderer, x, y, asset.width, asset.height, std::span<const uint8_t>(bitmapPtr, safeUpperBound), asset.isSpritesheet() ? safeFrame : 0);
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

    FastDraw::init(u8g2);
    const int fbW = FastDraw::getWidth();
    const int fbH = FastDraw::getHeight();
    if (!FastDraw::getBuffer() || fbW <= 0 || fbH <= 0) return;

    size_t byteIdx = 0;
    size_t maxBytes = data.size();
    const size_t rowBytes = static_cast<size_t>((width + 3) >> 2);

    for (int y = 0; y < height; ++y) {
        int drawY = rY + y;
        if (drawY < 0 || drawY >= fbH) {
            byteIdx += rowBytes;
            continue;
        }

        uint8_t mask = 0;
        uint8_t* rowPtr = FastDraw::getRowPtrAndMask(drawY, mask);
        if (!rowPtr) {
            byteIdx += rowBytes;
            continue;
        }
        const uint8_t invMask = static_cast<uint8_t>(~mask);
        const int maxDrawX = fbW - 1;

        for (int x = 0; x < width; x += 4) {
            if (byteIdx >= maxBytes) break;
            uint8_t byteVal = pgm_read_byte(&data[byteIdx++]);

            // Direct R2 framebuffer write with strict horizontal bounds checks
            const int baseX = rX + x;

            // Pixel 0 (MSB: bits 7..6)
            if (baseX >= 0 && baseX < fbW) {
                uint8_t p0 = (byteVal >> 6) & 0b11;
                if (p0 == 0b00)      rowPtr[maxDrawX - baseX] &= invMask;
                else if (p0 == 0b01) rowPtr[maxDrawX - baseX] |= mask;
            }

            // Pixel 1 (bits 5..4)
            if (x + 1 < width) {
                const int drawX = baseX + 1;
                if (drawX >= 0 && drawX < fbW) {
                    uint8_t p1 = (byteVal >> 4) & 0b11;
                    if (p1 == 0b00)      rowPtr[maxDrawX - drawX] &= invMask;
                    else if (p1 == 0b01) rowPtr[maxDrawX - drawX] |= mask;
                }
            }

            // Pixel 2 (bits 3..2)
            if (x + 2 < width) {
                const int drawX = baseX + 2;
                if (drawX >= 0 && drawX < fbW) {
                    uint8_t p2 = (byteVal >> 2) & 0b11;
                    if (p2 == 0b00)      rowPtr[maxDrawX - drawX] &= invMask;
                    else if (p2 == 0b01) rowPtr[maxDrawX - drawX] |= mask;
                }
            }

            // Pixel 3 (LSB: bits 1..0)
            if (x + 3 < width) {
                const int drawX = baseX + 3;
                if (drawX >= 0 && drawX < fbW) {
                    uint8_t p3 = byteVal & 0b11;
                    if (p3 == 0b00)      rowPtr[maxDrawX - drawX] &= invMask;
                    else if (p3 == 0b01) rowPtr[maxDrawX - drawX] |= mask;
                }
            }
        }
    }
}

int AssetDrawer::getPixelState(const GraphicAssetData& asset, int x, int y) {
    if (!asset.isValid() || x < 0 || x >= asset.width || y < 0 || y >= asset.height) {
        return -1;
    }

    if (asset.bpp == ONE_BPP) {
        // Matches U8G2 drawXBMP: row-major, (width + 7) / 8 bytes per row, LSB-first within each byte
        int bytesPerRow = (asset.width + 7) >> 3;
        const unsigned char* bytePtr = asset.bitmap + y * bytesPerRow + (x >> 3);
        uint8_t bitMask = 1 << (x & 7);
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
    } else if (asset.bpp == RLE_2BPP || asset.bpp == RLE_VCOL8) {
        debugPrint(DebugFeature::SYSTEM, "CRITICAL: getPixelState called on RLE image! Operation aborted.");
        return -1;
    }

    return -1;
}

size_t AssetDrawer::skipRlePixels(const uint8_t* data, size_t maxBytes, int pixelsToSkip) {
    size_t i = 0;
    while (pixelsToSkip > 0 && i < maxBytes) {
        uint8_t rleByte = pgm_read_byte(&data[i++]);
        uint8_t len = (rleByte >> 2) + 1;
        pixelsToSkip -= len;
    }
    return i;
}

size_t AssetDrawer::skipVCol8Frames(const uint8_t* data, size_t maxBytes, int frameW, int frameH, int framesToSkip) {
    if (!data || frameW <= 0 || frameH <= 0 || framesToSkip <= 0) return 0;
    const int numPages = (frameH + 7) >> 3;
    size_t i = 0;
    for (int f = 0; f < framesToSkip; ++f) {
        for (int pg = 0; pg < numPages; ++pg) {
            int col = 0;
            while (col < frameW && i + 2 < maxBytes) {
                uint8_t count = pgm_read_byte(&data[i]);
                i += 3;
                if (count == 0) break;
                col += count;
            }
        }
    }
    return i;
}

uint8_t* AssetDrawer::prepareRleDecodeBuf(const GraphicAssetData& asset, int frame) {
    if (!asset.isValid() || (asset.bpp != RLE_2BPP && asset.bpp != RLE_VCOL8)) return nullptr;
    int totalPixels = asset.width * asset.height;
    if (totalPixels <= 0 || totalPixels > static_cast<int>(MAX_DECODE_BUFFER)) return nullptr;
    decodeRleFrame(asset, std::span<uint8_t>(sharedDecodeBuf, static_cast<size_t>(totalPixels)), frame);
    return sharedDecodeBuf;
}

void AssetDrawer::decodeRleFrame(const GraphicAssetData& asset, std::span<uint8_t> outBuffer, int frame) {
    if (!asset.isValid() || (asset.bpp != RLE_2BPP && asset.bpp != RLE_VCOL8) || outBuffer.empty()) return;
    
    if (frame < 0) frame = 0;
    if (frame >= asset.frameCount && asset.frameCount > 0) frame = asset.frameCount - 1;

    if (asset.bpp == RLE_VCOL8) {
        const int w = asset.width;
        const int h = asset.height;
        const int numPages = (h + 7) >> 3;
        const size_t frameCountSafe = (asset.frameCount > 1) ? static_cast<size_t>(asset.frameCount) : 1u;
        const size_t maxSafeBytes = static_cast<size_t>(w) * static_cast<size_t>(numPages) * 3u * frameCountSafe;
        size_t i = skipVCol8Frames(asset.bitmap, maxSafeBytes, w, h, frame);

        const size_t totalPixels = std::min(static_cast<size_t>(w) * static_cast<size_t>(h), outBuffer.size());
        memset(outBuffer.data(), 0xFF, totalPixels);

        for (int pg = 0; pg < numPages; ++pg) {
            int col = 0;
            while (col < w && i + 2 < maxSafeBytes) {
                uint8_t count = pgm_read_byte(&asset.bitmap[i]);
                uint8_t mask  = pgm_read_byte(&asset.bitmap[i + 1]);
                uint8_t px    = pgm_read_byte(&asset.bitmap[i + 2]);
                i += 3;
                if (count == 0) break;

                int endCol = std::min(w, col + static_cast<int>(count));
                if (mask != 0) {
                    const int baseY = pg << 3;
                    for (int k = 0; k < 8; ++k) {
                        int y = baseY + k;
                        if (y >= h) break;
                        const uint8_t bit = static_cast<uint8_t>(1u << (7 - k));
                        if (mask & bit) {
                            uint8_t val = (px & bit) ? 1u : 0u;
                            size_t rowOff = static_cast<size_t>(y) * static_cast<size_t>(w);
                            for (int x = col; x < endCol; ++x) {
                                size_t idx = rowOff + static_cast<size_t>(x);
                                if (idx < outBuffer.size()) outBuffer[idx] = val;
                            }
                        }
                    }
                }
                col = endCol;
            }
        }
        return;
    }

    int targetPixels = asset.width * asset.height;
    size_t maxSafeBytes = 8192u * 2u;
    size_t i = skipRlePixels(asset.bitmap, maxSafeBytes, frame * targetPixels);

    int drawnPixels = 0;
    while (drawnPixels < targetPixels && i < maxSafeBytes) {
        uint8_t rleByte = pgm_read_byte(&asset.bitmap[i++]);
        uint8_t color = rleByte & 0b11;
        uint8_t len = (rleByte >> 2) + 1;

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
    if (!u8g2) return;
    int rX = renderer.getXOffset() + screenX;
    int rY = renderer.getYOffset() + screenY;

    int safeFrame = (frame < 0) ? 0 : frame;
    int targetPixels = frameW * frameH;
    size_t maxSafeBytes = data.size();
    size_t i = skipRlePixels(data.data(), maxSafeBytes, safeFrame * targetPixels);

    int drawnPixels = 0;
    int curX = 0;
    int curY = 0;

    FastDraw::init(u8g2);
    const int fbH = FastDraw::getHeight();
    if (!FastDraw::getBuffer()) return;

    int cachedY = -1;
    bool yVisible = false;
    uint8_t mask = 0;
    uint8_t* rowPtr = nullptr;

    while (drawnPixels < targetPixels && i < maxSafeBytes) {
        uint8_t rleByte = pgm_read_byte(&data[i++]);
        uint8_t color = rleByte & 0b11;
        uint8_t len = (rleByte >> 2) + 1;

        if (drawnPixels + len > targetPixels) {
            len = targetPixels - drawnPixels;
        }

        if (color != 2 && color != 3) {
            if (curY != cachedY) {
                cachedY = curY;
                const int drawY = rY + curY;
                yVisible = (drawY >= 0 && drawY < fbH);
                if (yVisible) {
                    rowPtr = FastDraw::getRowPtrAndMask(drawY, mask);
                }
            }
            if (yVisible) {
                FastDraw::fillRowSpan(rowPtr, rX + curX, len, mask, (color == 0) ? DrawMode::Clear : DrawMode::Solid);
            }
        }

        drawnPixels += len;
        curX += len;
        while (curX >= frameW) {
            curX -= frameW;
            curY++;
        }
    }
}

void AssetDrawer::drawRleVCol8(Renderer& renderer, int screenX, int screenY, int frameW, int frameH, std::span<const uint8_t> data, int frame) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2 || data.empty() || frameW <= 0 || frameH <= 0) return;

    FastDraw::init(u8g2);
    uint8_t* fb = FastDraw::getBuffer();
    const int fbW = FastDraw::getWidth();
    const int fbH = FastDraw::getHeight();
    if (!fb || fbW <= 0 || fbH <= 0) return;
    const int fbPages = fbH >> 3;

    const int rX = renderer.getXOffset() + screenX;
    const int rY = renderer.getYOffset() + screenY;
    const int safeFrame = (frame < 0) ? 0 : frame;
    const size_t maxBytes = data.size();
    size_t i = skipVCol8Frames(data.data(), maxBytes, frameW, frameH, safeFrame);

    const int numPages = (frameH + 7) >> 3;
    const int maxDrawX = fbW - 1;

    for (int pg = 0; pg < numPages; ++pg) {
        const int ly0 = rY + (pg << 3);
        // Logical band covers [ly0 .. ly0 + 7]
        const bool bandVisible = (ly0 + 7 >= 0 && ly0 < fbH);

        // R2 vertical mapping: stored bit 7 = ly0, stored bit 0 = ly0 + 7
        const int physYTop = (fbH - 1) - ly0;
        const int p0 = (physYTop >= 0) ? (physYTop / 8) : ((physYTop - 7) / 8);
        const int s  = physYTop - (p0 * 8); // 0..7
        const int rshift = 7 - s;           // 0..7 (0 == exact page alignment!)
        const int p1 = p0 - 1;              // Upper physical page for overflow bits (when rshift > 0)

        const bool p0Valid = bandVisible && (p0 >= 0 && p0 < fbPages);
        const bool p1Valid = bandVisible && (rshift > 0) && (p1 >= 0 && p1 < fbPages);
        uint8_t* dst0 = p0Valid ? (fb + p0 * fbW) : nullptr;
        uint8_t* dst1 = p1Valid ? (fb + p1 * fbW) : nullptr;

        int col = 0;
        while (col < frameW && i + 2 < maxBytes) {
            const uint8_t count = pgm_read_byte(&data[i]);
            const uint8_t mask  = pgm_read_byte(&data[i + 1]);
            const uint8_t px    = pgm_read_byte(&data[i + 2]);
            i += 3;
            if (count == 0) break;

            if (mask != 0 && (dst0 || dst1)) {
                int xStart = rX + col;
                int xEnd = xStart + static_cast<int>(count);
                if (xStart < 0) xStart = 0;
                if (xEnd > fbW) xEnd = fbW;

                if (xStart < xEnd) {
                    if (rshift == 0) {
                        // Fast path: 8px-aligned on a single physical page
                        if (dst0) {
                            if (mask == 0xFFu) {
                                memset(dst0 + (fbW - xEnd), px, static_cast<size_t>(xEnd - xStart));
                            } else {
                                const uint8_t invMask = static_cast<uint8_t>(~mask);
                                uint8_t* p = dst0 + (maxDrawX - xStart);
                                for (int x = xStart; x < xEnd; ++x) {
                                    *p = static_cast<uint8_t>((*p & invMask) | px);
                                    --p;
                                }
                            }
                        }
                    } else {
                        // Shifted path: spans 2 adjacent physical pages safely
                        const uint8_t m0 = static_cast<uint8_t>(mask >> rshift);
                        const uint8_t v0 = static_cast<uint8_t>(px >> rshift);
                        const uint8_t inv0 = static_cast<uint8_t>(~m0);
                        const uint8_t m1 = static_cast<uint8_t>(mask << (s + 1));
                        const uint8_t v1 = static_cast<uint8_t>(px << (s + 1));
                        const uint8_t inv1 = static_cast<uint8_t>(~m1);

                        if (dst0 && m0 != 0) {
                            uint8_t* p = dst0 + (maxDrawX - xStart);
                            for (int x = xStart; x < xEnd; ++x) {
                                *p = static_cast<uint8_t>((*p & inv0) | v0);
                                --p;
                            }
                        }
                        if (dst1 && m1 != 0) {
                            uint8_t* p = dst1 + (maxDrawX - xStart);
                            for (int x = xStart; x < xEnd; ++x) {
                                *p = static_cast<uint8_t>((*p & inv1) | v1);
                                --p;
                            }
                        }
                    }
                }
            }
            col += static_cast<int>(count);
        }
    }
}

void AssetDrawer::drawTransformed(Renderer& renderer, int centerX, int centerY, const GraphicAssetData& asset,
                                  int frame, float scale, float angleDeg,
                                  bool useCustomPivot, float pivotX, float pivotY) {
    U8G2* u8g2 = static_cast<U8G2*>(renderer.getNativeDisplay());
    if (!u8g2 || !asset.isValid() || scale <= 0.0f) return;

    FastDraw::init(u8g2);

    const bool isUnrotated = (fabsf(angleDeg) < 0.01f);
    float rads = isUnrotated ? 0.0f : (angleDeg * DEG_TO_RAD_F);
    float cosA = isUnrotated ? 1.0f : TrigUtils::fastCos(rads);
    float sinA = isUnrotated ? 0.0f : TrigUtils::fastSin(rads);
    float invScale = 1.0f / scale;

    float dSrcX_dDstX = cosA * invScale;
    float dSrcY_dDstX = -sinA * invScale;
    float dSrcX_dDstY = sinA * invScale;
    float dSrcY_dDstY = cosA * invScale;

    int32_t stepXx = FLOAT_TO_FP(dSrcX_dDstX);
    int32_t stepYx = FLOAT_TO_FP(dSrcY_dDstX);

    float cx = useCustomPivot ? pivotX : asset.width * 0.5f;
    float cy = useCustomPivot ? pivotY : asset.height * 0.5f;

    static constexpr float ROTATED_BBOX_SCALE = 1.5f; // >= sqrt(2) margin for rotated rounding
    int scaledW = 0;
    int scaledH = 0;
    if (useCustomPivot) {
        float halfExtentX = std::max(cx, static_cast<float>(asset.width) - cx);
        float halfExtentY = std::max(cy, static_cast<float>(asset.height) - cy);
        float absCos = fabsf(cosA);
        float absSin = fabsf(sinA);
        float halfW = halfExtentX * absCos + halfExtentY * absSin;
        float halfH = halfExtentX * absSin + halfExtentY * absCos;
        int pad = isUnrotated ? 0 : 2;
        scaledW = static_cast<int>(ceilf(halfW * scale * 2.0f)) + pad;
        scaledH = static_cast<int>(ceilf(halfH * scale * 2.0f)) + pad;
    } else {
        float bboxScale = isUnrotated ? 1.0f : ROTATED_BBOX_SCALE;
        scaledW = static_cast<int>(roundf(asset.width * scale * bboxScale));
        scaledH = static_cast<int>(roundf(asset.height * scale * bboxScale));
    }
    if (scaledW <= 0 || scaledH <= 0) return;

    const int fbW = FastDraw::getWidth();
    const int fbH = FastDraw::getHeight();
    if (!FastDraw::getBuffer()) return;

    int destStartX = renderer.getXOffset() + centerX - scaledW / 2;
    int destStartY = renderer.getYOffset() + centerY - scaledH / 2;

    int clipMinX = std::max(0, renderer.getXOffset());
    int clipMaxX = std::min(fbW, renderer.getXOffset() + renderer.getWidth());
    int clipMinY = std::max(0, renderer.getYOffset());
    int clipMaxY = std::min(fbH, renderer.getYOffset() + renderer.getHeight());

    int dyBegin = std::max(0, clipMinY - destStartY);
    int dyEnd   = std::min(scaledH, clipMaxY - destStartY);
    int dxBegin = std::max(0, clipMinX - destStartX);
    int dxEnd   = std::min(scaledW, clipMaxX - destStartX);
    if (dyBegin >= dyEnd || dxBegin >= dxEnd) return;

    uint8_t* rleDecodeBuf = prepareRleDecodeBuf(asset, frame);
    const int srcW = asset.width;
    const int srcH = asset.height;
    const int oneBppRowBytes = (srcW + 7) >> 3;
    const unsigned char* srcBitmap = asset.bitmap;
    const uint8_t assetBpp = asset.bpp;

    float startRelX = static_cast<float>(dxBegin) - (scaledW * 0.5f);
    for (int dy = dyBegin; dy < dyEnd; ++dy) {
        int screenY = destStartY + dy;
        if (screenY < 0 || screenY >= fbH) continue;
        uint8_t mask = 0;
        uint8_t* rowPtr = FastDraw::getRowPtrAndMask(screenY, mask);
        if (!rowPtr) continue;
        uint8_t* dp = rowPtr + ((fbW - 1) - (destStartX + dxBegin));
        const uint8_t invMask = static_cast<uint8_t>(~mask);

        float relY = static_cast<float>(dy) - (scaledH * 0.5f);
        int32_t srcX_fp = FLOAT_TO_FP(startRelX * dSrcX_dDstX + relY * dSrcX_dDstY + cx);
        int32_t srcY_fp = FLOAT_TO_FP(startRelX * dSrcY_dDstX + relY * dSrcY_dDstY + cy);

        for (int dx = dxBegin; dx < dxEnd; ++dx) {
            int px = FP_TO_INT(srcX_fp);
            int py = FP_TO_INT(srcY_fp);

            if (px >= 0 && px < srcW && py >= 0 && py < srcH) {
                int pixelState = -1;
                if (rleDecodeBuf) {
                    uint8_t val = rleDecodeBuf[py * srcW + px];
                    pixelState = (val == 0xFF) ? -1 : val;
                } else if (assetBpp == ONE_BPP) {
                    uint8_t b = pgm_read_byte(srcBitmap + py * oneBppRowBytes + (px >> 3));
                    if (b & (1u << (px & 7))) pixelState = 1;
                } else if (assetBpp == TWO_BPP) {
                    int pixelIdx = py * srcW + px;
                    uint8_t packed = pgm_read_byte(srcBitmap + (pixelIdx >> 2));
                    uint8_t val = (packed >> (6 - ((pixelIdx & 3) << 1))) & 0b11;
                    if (val == 0b00) pixelState = 0;
                    else if (val == 0b01) pixelState = 1;
                }

                if (pixelState != -1) {
                    if (pixelState != 0) *dp |= mask;
                    else                 *dp &= invMask;
                }
            }
            --dp;
            srcX_fp += stepXx;
            srcY_fp += stepYx;
        }
    }
}