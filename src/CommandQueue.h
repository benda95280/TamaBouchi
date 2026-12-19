#ifndef COMMAND_QUEUE_H
#define COMMAND_QUEUE_H

#include <Arduino.h>
#include <atomic>
#include <array>
#include <cstring>
#include <string_view>

/**
 * Lock-free single-producer single-consumer (SPSC) ring buffer for WebSerial commands.
 * 
 * Optimizations over previous implementation:
 * - Fixed-size command buffers (no heap allocation per command)
 * - Atomic head/tail indices (no mutex needed for SPSC)
 * - Drop counter for diagnostics
 * 
 * Thread safety: Safe for one producer (WebSerial callback on async task)
 * and one consumer (main loop) without locks.
 */
class CommandQueue {
public:
    // Command buffer size - large enough for any WebSerial command
    static constexpr size_t CMD_BUFFER_SIZE = 128;
    
    // Queue capacity - must be power of 2 for efficient modulo
    static constexpr size_t CAPACITY = 8;
    static constexpr size_t CAPACITY_MASK = CAPACITY - 1;

    struct Command {
        char buffer[CMD_BUFFER_SIZE];
    };

    CommandQueue() : _head(0), _tail(0), _droppedCount(0) {}

    /**
     * Try to enqueue a command. Non-blocking.
     * @param data Command string to enqueue
     * @param len Length of command string
     * @return true if enqueued, false if queue full
     */
    bool tryPush(const char* data, size_t len) {
        if (!data) {
            return false;
        }
        if (len >= CMD_BUFFER_SIZE) {
            len = CMD_BUFFER_SIZE - 1;
        }
        
        size_t currentHead = _head.load(std::memory_order_relaxed);
        size_t nextHead = (currentHead + 1) & CAPACITY_MASK;
        
        // Check if queue is full (next head would equal tail)
        if (nextHead == _tail.load(std::memory_order_acquire)) {
            _droppedCount.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        
        // Write to the slot (safe because only producer writes to head)
        Command& cmd = _commands[currentHead];
        memcpy(cmd.buffer, data, len);
        cmd.buffer[len] = '\0';
        
        // Release store on _head publishes the completed buffer to the consumer
        _head.store(nextHead, std::memory_order_release);
        
        return true;
    }

    /**
     * Try to dequeue a command. Non-blocking.
     * @param output Buffer to copy command into
     * @param maxLen Size of output buffer
     * @return true if a command was dequeued, false if queue empty
     */
    bool tryPop(char* output, size_t maxLen) {
        size_t currentTail = _tail.load(std::memory_order_relaxed);
        
        // Check if queue is empty (tail equals head)
        if (currentTail == _head.load(std::memory_order_acquire)) {
            return false;
        }
        
        // Read from the slot (safe because acquire on _head synchronized with producer's release)
        Command& cmd = _commands[currentTail];
        
        // Copy data
        size_t len = strlen(cmd.buffer);
        if (len >= maxLen) {
            len = maxLen - 1;
        }
        memcpy(output, cmd.buffer, len);
        output[len] = '\0';
        
        // Advance tail
        _tail.store((currentTail + 1) & CAPACITY_MASK, std::memory_order_release);
        
        return true;
    }

    uint32_t getDroppedCount() const {
        return _droppedCount.load(std::memory_order_relaxed);
    }

    /**
     * Reset drop counter.
     */
    void resetDroppedCount() {
        _droppedCount.store(0, std::memory_order_relaxed);
    }

private:
    std::atomic<size_t> _head;
    std::atomic<size_t> _tail;
    
    std::array<Command, CAPACITY> _commands;
    std::atomic<uint32_t> _droppedCount;
};

#endif // COMMAND_QUEUE_H
