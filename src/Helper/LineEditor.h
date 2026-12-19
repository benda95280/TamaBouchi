#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <algorithm>

/**
 * @brief Lightweight, zero-heap interactive console line editor.
 *
 * Shared by SerialCommandHandler (UART) and TcpShellServer (Telnet/Raw TCP).
 * Callers are responsible for locking when accessed across cores/tasks.
 */
template <size_t Capacity>
class LineEditor {
public:
    static_assert(Capacity >= 2, "LineEditor capacity must be at least 2 bytes");

    enum class Event : uint8_t {
        IGNORED = 0,
        APPENDED,
        BACKSPACE,
        SUBMIT,
        TAB
    };

    LineEditor() { reset(); }

    void reset() {
        _len = 0;
        _buf[0] = '\0';
        _lastCharWasCR = false;
    }

    Event feedChar(char c, bool absorbCrNul = false) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (_lastCharWasCR && (c == '\n' || (absorbCrNul && c == '\0'))) {
            _lastCharWasCR = false;
            return Event::IGNORED;
        }
        _lastCharWasCR = (c == '\r');

        if (c == '\r' || c == '\n') {
            return Event::SUBMIT;
        }
        if (c == '\t') {
            return Event::TAB;
        }
        if (uc == '\b' || uc == 127) {
            if (_len > 0) {
                _len--;
                _buf[_len] = '\0';
                return Event::BACKSPACE;
            }
            return Event::IGNORED;
        }
        if (uc >= 0x20 && uc < 0x7F) {
            if (_len < Capacity - 1) {
                _buf[_len++] = c;
                _buf[_len] = '\0';
                return Event::APPENDED;
            }
        }
        return Event::IGNORED;
    }

    size_t copySnapshot(char* out, size_t outCap) const {
        if (!out || outCap == 0) return 0;
        const size_t n = std::min(_len, outCap - 1);
        if (n > 0) memcpy(out, _buf, n);
        out[n] = '\0';
        return n;
    }

    size_t takeLine(char* out, size_t outCap) {
        const size_t n = copySnapshot(out, outCap);
        _len = 0;
        _buf[0] = '\0';
        return n;
    }

    void clearLine() {
        _len = 0;
        _buf[0] = '\0';
    }

    void replaceLine(const char* text, size_t len) {
        if (!text || len == 0) {
            clearLine();
            return;
        }
        const size_t n = std::min(len, Capacity - 1);
        memcpy(_buf, text, n);
        _buf[n] = '\0';
        _len = n;
    }

    [[nodiscard]] size_t length() const { return _len; }
    [[nodiscard]] bool empty() const { return _len == 0; }
    [[nodiscard]] const char* data() const { return _buf; }

private:
    char _buf[Capacity];
    size_t _len = 0;
    bool _lastCharWasCR = false;
};
