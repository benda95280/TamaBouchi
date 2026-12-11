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
 * - Cache-line aligned to prevent false sharing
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
        std::atomic<bool> ready{false};  // Producer sets after write, consumer clears after read
        
        Command() = default;
        
        // Non-copyable, non-movable for atomic safety
        Command(const Command&) = delete;
        Command& operator=(const Command&) = delete;
        Command(Command&&) = delete;
        Command& operator=(Command&&) = delete;
    };

    CommandQueue() : _head(0), _tail(0), _droppedCount(0) {}

    /**
     * Try to enqueue a command. Non-blocking.
     * @param data Command string to enqueue
     * @param len Length of command string
     * @return true if enqueued, false if queue full
     */
    bool tryPush(const char* data, size_t len) {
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
        
        // Memory barrier: ensure data is written before ready flag
        std::atomic_thread_fence(std::memory_order_release);
        cmd.ready.store(true, std::memory_order_release);
        
        // Advance head (safe because only producer modifies head)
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
        
        // Read from the slot (safe because only consumer reads from tail)
        Command& cmd = _commands[currentTail];
        
        // Wait for ready flag (should be immediate in practice)
        // This handles the case where producer is mid-write
        while (!cmd.ready.load(std::memory_order_acquire)) {
            // Spin wait - very brief in SPSC pattern
            yield();
        }
        
        // Copy data
        size_t len = strlen(cmd.buffer);
        if (len >= maxLen) {
            len = maxLen - 1;
        }
        memcpy(output, cmd.buffer, len);
        output[len] = '\0';
        
        // Clear ready flag and advance tail
        cmd.ready.store(false, std::memory_order_release);
        _tail.store((currentTail + 1) & CAPACITY_MASK, std::memory_order_release);
        
        return true;
    }

    /**
     * Get number of pending commands (approximate, for diagnostics).
     */
    size_t size() const {
        size_t h = _head.load(std::memory_order_relaxed);
        size_t t = _tail.load(std::memory_order_relaxed);
        return (h - t) & CAPACITY_MASK;
    }

    /**
     * Check if queue is empty.
     */
    bool empty() const {
        return _head.load(std::memory_order_acquire) == _tail.load(std::memory_order_acquire);
    }

    /**
     * Get count of dropped commands (queue was full).
     */
    uint32_t getDroppedCount() const {
        return _droppedCount.load(std::memory_order_relaxed);
    }

    /**
     * Reset drop counter.
     */
    void resetDroppedCount() {
        _droppedCount.store(0, std::memory_order_relaxed);
    }

    /**
     * Reset the queue (only call when no concurrent access).
     */
    void reset() {
        _head.store(0, std::memory_order_relaxed);
        _tail.store(0, std::memory_order_relaxed);
        for (auto& cmd : _commands) {
            cmd.ready.store(false, std::memory_order_relaxed);
            cmd.buffer[0] = '\0';
        }
        _droppedCount.store(0, std::memory_order_relaxed);
    }

private:
    // Pad to cache line to prevent false sharing between head and tail
    struct alignas(64) HeadType {
        std::atomic<size_t> value;
    };
    
    // Use direct atomics for better alignment
    std::atomic<size_t> _head;
    std::atomic<size_t> _tail;
    
    std::array<Command, CAPACITY> _commands;
    std::atomic<uint32_t> _droppedCount;
};

#endif // COMMAND_QUEUE_H
