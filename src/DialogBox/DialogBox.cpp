#include "DialogBox.h"
#include <U8g2lib.h>
#include <algorithm>
#include "SerialForwarder.h"
#include "../DebugUtils.h"
#include <cstring>
#include "../GlobalMappings.h"

extern SerialForwarder *forwardedSerial_ptr;

// Constants for scroll arrow rendering
const int ARROW_HEIGHT = DIALOG_ARROW_HEIGHT;
const int ARROW_BASE_WIDTH_DIVISOR = DIALOG_ARROW_BASE_WIDTH_DIVISOR;
const int ARROW_VERTICAL_MARGIN = DIALOG_ARROW_VERTICAL_MARGIN;
const int ARROW_TOTAL_SPACE_PER_END = ARROW_HEIGHT + ARROW_VERTICAL_MARGIN;

DialogBox::DialogBox(Renderer &renderer) : _renderer(renderer)
{
    calculateLayout();
}

DialogBox::~DialogBox()
{
    // No heap cleanup needed — _lineBuffers is a static member array
}

void DialogBox::calculateLayout()
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2)
        return;

    _boxW = _renderer.getWidth();
    _boxH = _renderer.getHeight() / 2;
    _boxX = _renderer.getXOffset();
    _boxY = _renderer.getYOffset() + _renderer.getHeight() - _boxH;

    u8g2->setFont(_font);
    _lineHeight = u8g2->getMaxCharHeight() + 1;
    if (_lineHeight <= 0)
        _lineHeight = 8;

    int textContentAreaYStart = _boxY + _padding + _textStartYOffset;
    int textContentAreaYEnd = _boxY + _boxH - _padding;
    int availableTextH = textContentAreaYEnd - textContentAreaYStart;
    _visibleLines = (availableTextH > 0 && _lineHeight > 0) ? availableTextH / _lineHeight : 0;

    _scrollbarX = _boxX + _boxW - _scrollbarWidth - _padding - 2;

    _scrollbarY = _boxY + _padding + ARROW_TOTAL_SPACE_PER_END;
    _scrollbarH = _boxH - (2 * _padding) - (2 * ARROW_TOTAL_SPACE_PER_END);
    if (_scrollbarH < 5)
        _scrollbarH = 5;

    _textX = _boxX + _padding;
    _textY = textContentAreaYStart;

    updateScrollability();
}

void DialogBox::updateScrollability()
{
    if (!_active || _numActiveLines <= _visibleLines)
    {
        _canScrollUp = false;
        _canScrollDown = false;
    }
    else
    {
        _canScrollUp = (_topLineIndex > 0);
        _canScrollDown = (_topLineIndex < _numActiveLines - _visibleLines);
    }
}

void DialogBox::parseAndAppend(const char* text)
{
    if (!text)
        return;

    const char *start = text;
    const char *p = text;
    while (*p != '\0')
    {
        if (*p == '\n' || *p == '\r')
        {
            size_t len = p - start;
            if (len > 0)
            {
                // [OPTIMIZATION] Shrink to MAX_LINE_LENGTH to reduce stack risk
                char temp[MAX_LINE_LENGTH];
                size_t copyLen = (len < sizeof(temp) - 1) ? len : sizeof(temp) - 1;
                memcpy(temp, start, copyLen);
                temp[copyLen] = '\0';
                processAndAddLine(temp);
            }
            else
            {
                processAndAddLine("");
            }
            if (*p == '\r' && *(p + 1) == '\n')
                p++; // Handle CRLF
            start = p + 1;
        }
        p++;
        if (_numActiveLines >= _lineCapacity)
            break;
    }

    if (*start != '\0' && _numActiveLines < _lineCapacity)
    {
        processAndAddLine(start);
    }
}

void DialogBox::_setInitialContent(const char *text)
{
    _numActiveLines = 0;

    if (!text || text[0] == '\0')
    {
        if (_numActiveLines < _lineCapacity)
        {
            _lineBuffers[_numActiveLines][0] = '\0';
            _numActiveLines++;
        }
        updateScrollability();
        return;
    }

    parseAndAppend(text);

    _topLineIndex = 0;
    updateScrollability();
}

void DialogBox::show(const char *initialMessage)
{
    if (_active)
    {
        debugPrint(DebugFeature::DIALOG_BOX, "show called while already active. Ignoring.");
        return;
    }
    
    debugPrint(DebugFeature::DIALOG_BOX, "Showing permanent message.");
    _isTemporary = false;
    _isAutoScrolling = false;
    _active = true;
    _setInitialContent(initialMessage);
    calculateLayout();
}

void DialogBox::showTemporary(const char *message, unsigned long durationMs)
{
    if (_active)
    {
        debugPrint(DebugFeature::DIALOG_BOX, "showTemporary called while already active. Ignoring.");
        return;
    }

    debugPrintf(DebugFeature::DIALOG_BOX, "Showing temporary message for %lu ms\r\n", durationMs);
    _isTemporary = true;
    _active = true;
    _setInitialContent(message);
    _tempMessageEndTime = millis() + durationMs;
    _dotAnimationState = 0;
    _lastDotUpdateTime = millis();
    calculateLayout();

    if (_numActiveLines > _visibleLines && _canScrollDown)
    {
        _isAutoScrolling = true;
        _lastAutoScrollTime = millis();
        int linesToScroll = _numActiveLines - _visibleLines;
        if (linesToScroll > 0 && durationMs > 0)
        {
            unsigned long remainingDurationForScrolling = durationMs > MIN_AUTO_SCROLL_INTERVAL_MS ? durationMs - MIN_AUTO_SCROLL_INTERVAL_MS : 0;
            if (remainingDurationForScrolling > 0)
            {
                _dynamicScrollIntervalMs = remainingDurationForScrolling / linesToScroll;
            }
            else
            {
                _dynamicScrollIntervalMs = durationMs;
            }
            _dynamicScrollIntervalMs = std::max(MIN_AUTO_SCROLL_INTERVAL_MS, _dynamicScrollIntervalMs);
            _dynamicScrollIntervalMs = std::min(MAX_AUTO_SCROLL_INTERVAL_MS, _dynamicScrollIntervalMs);

            // NEW: Extend the total display time if scrolling requires more time than provided
            unsigned long requiredScrollTime = linesToScroll * _dynamicScrollIntervalMs;
            if (requiredScrollTime + MIN_AUTO_SCROLL_INTERVAL_MS > durationMs) {
                _tempMessageEndTime = millis() + requiredScrollTime + (MIN_AUTO_SCROLL_INTERVAL_MS * 2);
            }
        }
        else
        {
            _dynamicScrollIntervalMs = 1500;
        }
    }
    else
    {
        _isAutoScrolling = false;
        _dynamicScrollIntervalMs = 1500;
    }
}

int DialogBox::getFormattedStrWidth(const char* str)
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2 || !str) return 0;
    
    char cleanBuf[MAX_LINE_LENGTH];
    int cleanLen = 0;
    
    for (int i = 0; str[i] != '\0' && cleanLen < MAX_LINE_LENGTH - 1; ++i)
    {
        if (str[i] == '<')
        {
            if (strncmp(str + i, "<b>", 3) == 0 || strncmp(str + i, "<u>", 3) == 0)
            {
                i += 2;
                continue;
            }
            else if (strncmp(str + i, "</b>", 4) == 0 || strncmp(str + i, "</u>", 4) == 0)
            {
                i += 3;
                continue;
            }
        }
        cleanBuf[cleanLen++] = str[i];
    }
    cleanBuf[cleanLen] = '\0';
    return u8g2->getStrWidth(cleanBuf);
}

void DialogBox::processAndAddLine(const char* textLine)
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2)
    {
        if (_numActiveLines < _lineCapacity)
        {
            strncpy(_lineBuffers[_numActiveLines], textLine ? textLine : "", MAX_LINE_LENGTH - 1);
            _lineBuffers[_numActiveLines][MAX_LINE_LENGTH - 1] = '\0';
            _numActiveLines++;
        }
        return;
    }

    u8g2->setFont(_font);
    int maxTextWidth = _boxW - (3 * _padding) - _scrollbarWidth - 2;
    if (maxTextWidth <= 0)
    {
        if (_numActiveLines < _lineCapacity)
        {
            strncpy(_lineBuffers[_numActiveLines], textLine ? textLine : "", MAX_LINE_LENGTH - 1);
            _lineBuffers[_numActiveLines][MAX_LINE_LENGTH - 1] = '\0';
            _numActiveLines++;
        }
        return;
    }

    if (!textLine || textLine[0] == '\0')
    {
        if (_numActiveLines < _lineCapacity)
        {
            _lineBuffers[_numActiveLines][0] = '\0';
            _numActiveLines++;
        }
        return;
    }

    // [FIX] Perform chunking across long un-split text sequences
    int lineStart = 0;
    int len = (int)strlen(textLine);

    while (len - lineStart > 0)
    {
        if (_numActiveLines >= _lineCapacity)
            break;

        char testBuf[MAX_LINE_LENGTH + 1];
        int maxPossibleLen = std::min((int)MAX_LINE_LENGTH - 1, len - lineStart);
        
        memcpy(testBuf, textLine + lineStart, maxPossibleLen);
        testBuf[maxPossibleLen] = '\0';

        if (getFormattedStrWidth(testBuf) <= maxTextWidth)
        {
            strncpy(_lineBuffers[_numActiveLines], testBuf, MAX_LINE_LENGTH - 1);
            _lineBuffers[_numActiveLines][MAX_LINE_LENGTH - 1] = '\0';
            _numActiveLines++;
            lineStart += maxPossibleLen;
        }
        else
        {
            int fitLen = 1;
            int low = 1, high = maxPossibleLen;
            
            while (low <= high) {
                int mid = (low + high) / 2;
                char saved = testBuf[mid];
                testBuf[mid] = '\0';
                if (getFormattedStrWidth(testBuf) <= maxTextWidth) {
                    fitLen = mid;
                    low = mid + 1;
                } else {
                    high = mid - 1;
                }
                testBuf[mid] = saved;
            }

            int bestEnd = fitLen;
            int copyEnd = fitLen;
            for (int i = fitLen; i >= 1; --i) {
                if (testBuf[i - 1] == ' ') {
                    bestEnd = i;
                    copyEnd = i - 1; // Exclude the trailing space from the drawn line
                    break;
                }
            }

            if (bestEnd <= 0) { bestEnd = 1; copyEnd = 1; }

            memcpy(_lineBuffers[_numActiveLines], textLine + lineStart, copyEnd);
            _lineBuffers[_numActiveLines][copyEnd] = '\0';
            _numActiveLines++;

            lineStart += bestEnd;
            while (lineStart < len && textLine[lineStart] == ' ') lineStart++;
        }
    }
}

DialogBox &DialogBox::addText(const char *text)
{
    if (!text)
        return *this;
    if (_isTemporary)
    {
        _isTemporary = false;
        _isAutoScrolling = false;
    }

    parseAndAppend(text);

    _topLineIndex = std::max(0, std::min(_topLineIndex, _numActiveLines - _visibleLines));
    updateScrollability();
    if (!_isTemporary)
    {
        _isAutoScrolling = false;
    }
    return *this;
}

void DialogBox::update(unsigned long currentTime)
{
    if (!_active)
        return;

    if (_isTemporary)
    {
        bool autoScrollJustFinishedReading = false;
        if (_isAutoScrolling == false && _canScrollDown == false && _lastAutoScrollTime != 0)
        {
            if (currentTime < _tempMessageEndTime && currentTime < _lastAutoScrollTime + _dynamicScrollIntervalMs)
            {
                autoScrollJustFinishedReading = true;
            }
        }

        if (!autoScrollJustFinishedReading && currentTime >= _tempMessageEndTime)
        {
            close();
            return;
        }

        if (currentTime - _lastDotUpdateTime >= DOT_ANIMATION_INTERVAL_MS)
        {
            _lastDotUpdateTime = currentTime;
            _dotAnimationState = (_dotAnimationState + 1) % 3;
        }

        if (_isAutoScrolling && _canScrollDown)
        {
            if (currentTime - _lastAutoScrollTime >= _dynamicScrollIntervalMs)
            {
                _topLineIndex++;
                int maxTopIndex = (_numActiveLines > _visibleLines) ? (_numActiveLines - _visibleLines) : 0;
                _topLineIndex = std::min(std::max(0, maxTopIndex), _topLineIndex);
                updateScrollability();

                _lastAutoScrollTime = currentTime;

                if (!_canScrollDown)
                {
                    _isAutoScrolling = false;
                    _tempMessageEndTime = std::max(_tempMessageEndTime, currentTime + _dynamicScrollIntervalMs);
                }
            }
        }
        else if (_isAutoScrolling && !_canScrollDown)
        {
            _isAutoScrolling = false;
            if (_lastAutoScrollTime != 0)
            {
                _tempMessageEndTime = std::max(_tempMessageEndTime, currentTime + _dynamicScrollIntervalMs);
                _lastAutoScrollTime = 0;
            }
        }
    }
}

void DialogBox::drawScrollbar()
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2)
        return;

    u8g2->setDrawColor(0);
    u8g2->drawBox(_scrollbarX - 1, _scrollbarY - 1, _scrollbarWidth + 2, _scrollbarH + 2);
    u8g2->setDrawColor(1);
    u8g2->drawBox(_scrollbarX, _scrollbarY, _scrollbarWidth, _scrollbarH);

    if (_canScrollUp || _canScrollDown)
    {
        int totalLines = _numActiveLines;
        int scrollRange = totalLines - _visibleLines;
        if (scrollRange <= 0)
            return;

        int minHandleHeight = 5;
        int handleHeight = std::max(minHandleHeight, (_scrollbarH * _visibleLines) / totalLines);
        handleHeight = std::min(handleHeight, _scrollbarH);

        int handleY = _scrollbarY + ((_scrollbarH - handleHeight) * _topLineIndex) / scrollRange;
        handleY = std::min(_scrollbarY + _scrollbarH - handleHeight, handleY);
        handleY = std::max(_scrollbarY, handleY);

        u8g2->setDrawColor(0);
        u8g2->drawBox(_scrollbarX, handleY, _scrollbarWidth, handleHeight);
    }
}

void DialogBox::drawScrollArrows()
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2)
        return;

    int arrowCenterX = _scrollbarX + _scrollbarWidth / 2;
    int arrowHalfBase = ARROW_HEIGHT / ARROW_BASE_WIDTH_DIVISOR;

    // Up Arrow
    int upArrowTipY = _boxY + _padding + ARROW_VERTICAL_MARGIN;
    int upArrowBaseY = upArrowTipY + ARROW_HEIGHT;
    if (_canScrollUp)
    {
        u8g2->setDrawColor(0);
        u8g2->drawTriangle(arrowCenterX - arrowHalfBase, upArrowBaseY,
                           arrowCenterX + arrowHalfBase, upArrowBaseY,
                           arrowCenterX, upArrowTipY);
    }
    else
    {
        u8g2->setDrawColor(1);
        u8g2->drawTriangle(arrowCenterX - arrowHalfBase, upArrowBaseY,
                           arrowCenterX + arrowHalfBase, upArrowBaseY,
                           arrowCenterX, upArrowTipY);
        u8g2->setDrawColor(0);
        u8g2->drawTriangle(arrowCenterX - arrowHalfBase, upArrowBaseY,
                           arrowCenterX + arrowHalfBase, upArrowBaseY,
                           arrowCenterX, upArrowTipY);
    }

    // Down Arrow
    int downArrowBaseY = _boxY + _boxH - _padding - ARROW_VERTICAL_MARGIN;
    int downArrowTipY = downArrowBaseY - ARROW_HEIGHT;
    if (_canScrollDown)
    {
        u8g2->setDrawColor(0);
        u8g2->drawTriangle(arrowCenterX - arrowHalfBase, downArrowTipY,
                           arrowCenterX + arrowHalfBase, downArrowTipY,
                           arrowCenterX, downArrowBaseY);
    }
    else
    {
        u8g2->setDrawColor(1);
        u8g2->drawTriangle(arrowCenterX - arrowHalfBase, downArrowTipY,
                           arrowCenterX + arrowHalfBase, downArrowTipY,
                           arrowCenterX, downArrowBaseY);
        u8g2->setDrawColor(0);
        u8g2->drawTriangle(arrowCenterX - arrowHalfBase, downArrowTipY,
                           arrowCenterX + arrowHalfBase, downArrowTipY,
                           arrowCenterX, downArrowBaseY);
    }
}

void DialogBox::drawTemporaryDots()
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2)
        return;

    const char *dots;
    switch (_dotAnimationState)
    {
    case 0: dots = "."; break;
    case 1: dots = ".."; break;
    case 2: default: dots = "..."; break;
    }

    u8g2->setFont(_font);
    int dotsWidth = u8g2->getStrWidth(dots);
    int dotsX = _scrollbarX - _padding - dotsWidth - 1;
    int dotsY = _boxY + _boxH - _padding - _lineHeight + _textStartYOffset + 1 - 2;

    u8g2->setDrawColor(0);
    u8g2->setFontPosTop();
    u8g2->drawStr(dotsX, dotsY, dots);
}

void DialogBox::drawFormattedLine(const char *lineStr, int yPos, int clipRightX)
{
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2 || !lineStr)
        return;

    int currentX = _textX;
    bool isBold = false;
    bool isUnderline = false;

    char segmentBuffer[MAX_LINE_LENGTH];
    int segmentLen = 0;

    u8g2->setClipWindow(_textX, yPos, clipRightX, yPos + _lineHeight);

    for (unsigned int i = 0; lineStr[i] != '\0'; ++i)
    {
        bool tagFound = false;
        if (lineStr[i] == '<')
        {
            if (strncmp(lineStr + i, "<b>", 3) == 0)
            {
                tagFound = true;
                isBold = true;
                i += 2;
            }
            else if (strncmp(lineStr + i, "</b>", 4) == 0)
            {
                tagFound = true;
                isBold = false;
                i += 3;
            }
            else if (strncmp(lineStr + i, "<u>", 3) == 0)
            {
                tagFound = true;
                isUnderline = true;
                i += 2;
            }
            else if (strncmp(lineStr + i, "</u>", 4) == 0)
            {
                tagFound = true;
                isUnderline = false;
                i += 3;
            }
        }

        if (tagFound)
        {
            if (segmentLen > 0)
            {
                segmentBuffer[segmentLen] = '\0';
                u8g2->drawStr(currentX, yPos, segmentBuffer);
                int segmentWidth = u8g2->getStrWidth(segmentBuffer);
                if (isBold && !tagFound)
                    u8g2->drawStr(currentX + 1, yPos, segmentBuffer);
                if (isUnderline && !tagFound)
                    u8g2->drawHLine(currentX, yPos + _lineHeight - 2, segmentWidth);
                currentX += segmentWidth;
                segmentLen = 0;
            }
        }
        else
        {
            if (segmentLen < MAX_LINE_LENGTH - 1)
            {
                segmentBuffer[segmentLen++] = lineStr[i];
            }
        }
    }

    if (segmentLen > 0)
    {
        segmentBuffer[segmentLen] = '\0';
        u8g2->drawStr(currentX, yPos, segmentBuffer);
        int segmentWidth = u8g2->getStrWidth(segmentBuffer);
        if (isBold)
            u8g2->drawStr(currentX + 1, yPos, segmentBuffer);
        if (isUnderline)
            u8g2->drawHLine(currentX, yPos + _lineHeight - 2, segmentWidth);
    }
    u8g2->setMaxClipWindow();
}

void DialogBox::draw()
{
    if (!_active)
        return;
    U8G2 *u8g2 = static_cast<U8G2*>(_renderer.getNativeDisplay());
    if (!u8g2)
        return;

    uint8_t originalColor = u8g2->getDrawColor();

    u8g2->setDrawColor(1);
    u8g2->drawRBox(_boxX, _boxY, _boxW, _boxH, _cornerRadius);
    u8g2->setDrawColor(0);
    u8g2->drawRFrame(_boxX, _boxY, _boxW, _boxH, _cornerRadius);
    u8g2->drawRFrame(_boxX + 2, _boxY + 2, _boxW - 4, _boxH - 4, _cornerRadius);

    u8g2->setDrawColor(0);
    u8g2->setFont(_font);
    u8g2->setFontPosTop();

    int currentY = _textY;
    int linesToDraw = std::min(_numActiveLines - _topLineIndex, _visibleLines);
    int textClipRight = _scrollbarX - _padding;

    for (int i = 0; i < linesToDraw; ++i)
    {
        int lineIndex = _topLineIndex + i;
        if (lineIndex >= 0 && lineIndex < _numActiveLines)
        {
            drawFormattedLine(_lineBuffers[lineIndex], currentY, textClipRight);
            currentY += _lineHeight;
        }
    }

    drawScrollbar();
    drawScrollArrows();

    if (_isTemporary)
    {
        drawTemporaryDots();
    }

    u8g2->setDrawColor(originalColor);
}

bool DialogBox::isActive() const { return _active; }
bool DialogBox::isTemporary() const { return _active && _isTemporary; }

void DialogBox::close()
{
    _active = false;
    _isTemporary = false;
    _isAutoScrolling = false;
    _topLineIndex = 0;
    _numActiveLines = 0;
    updateScrollability();
    _lastAutoScrollTime = 0;
}

void DialogBox::scrollUp(int lines)
{
    if (!_active || !_canScrollUp)
        return;
    _topLineIndex -= lines;
    _topLineIndex = std::max(0, _topLineIndex);
    updateScrollability();
    if (_isTemporary && _isAutoScrolling)
    {
        _isAutoScrolling = false;
    }
}

void DialogBox::scrollDown(int lines)
{
    if (!_active || !_canScrollDown)
        return;
    _topLineIndex += lines;
    int maxTopIndex = (_numActiveLines > _visibleLines) ? (_numActiveLines - _visibleLines) : 0;
    _topLineIndex = std::min(std::max(0, maxTopIndex), _topLineIndex);
    updateScrollability();
    if (_isTemporary && _isAutoScrolling)
    {
        _isAutoScrolling = false;
    }
}

bool DialogBox::isAtBottom() const { return !_canScrollDown; }
bool DialogBox::isAtTop() const { return !_canScrollUp; }
