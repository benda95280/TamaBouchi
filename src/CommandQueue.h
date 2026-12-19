#ifndef COMMAND_QUEUE_H
#define COMMAND_QUEUE_H

#include <Arduino.h>
#include <atomic>
#include <cstring>
#include <string_view>
#include "Helper/SpscRingBuffer.h"

/**
 * Lock-free single-producer single-consumer (SPSC) ring buffer for WebSerial commands.
 */
class CommandQueue {
public:
    static constexpr size_t CMD_BUFFER_SIZE = 128;
    static constexpr size_t CAPACITY = 8;

    struct Command {
        char buffer[CMD_BUFFER_SIZE];
    };

    CommandQueue() : _droppedCount(0) {}

    bool tryPush(const char* data, size_t len) {
        if (!data) {
            return false;
        }
        if (len >= CMD_BUFFER_SIZE) {
            len = CMD_BUFFER_SIZE - 1;
        }

        size_t nextHead = 0;
        Command* cmd = _ring.acquireWriteSlot(nextHead);
        if (!cmd) {
            _droppedCount.fetch_add(1, std::memory_order_relaxed);
            return false;
        }

        memcpy(cmd->buffer, data, len);
        cmd->buffer[len] = '\0';
        _ring.commitWriteSlot(nextHead);
        return true;
    }

    bool tryPop(char* output, size_t maxLen) {
        if (!output || maxLen == 0) {
            return false;
        }

        size_t nextTail = 0;
        const Command* cmd = _ring.acquireReadSlot(nextTail);
        if (!cmd) {
            return false;
        }

        size_t len = strlen(cmd->buffer);
        if (len >= maxLen) {
            len = maxLen - 1;
        }
        memcpy(output, cmd->buffer, len);
        output[len] = '\0';
        _ring.commitReadSlot(nextTail);
        return true;
    }

    uint32_t getDroppedCount() const {
        return _droppedCount.load(std::memory_order_relaxed);
    }

    void resetDroppedCount() {
        _droppedCount.store(0, std::memory_order_relaxed);
    }

private:
    SpscRingBuffer<Command, CAPACITY, size_t> _ring;
    std::atomic<uint32_t> _droppedCount;
};

#endif // COMMAND_QUEUE_H
