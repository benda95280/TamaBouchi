#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

/**
 * @brief Lock-free single-producer single-consumer (SPSC) ring buffer.
 * Capacity must be a power of two >= 2. One slot is reserved to distinguish full from empty.
 */
template <typename T, size_t Capacity, typename IndexT = size_t>
class SpscRingBuffer {
public:
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0,
                  "SpscRingBuffer Capacity must be a power of two >= 2");

    static constexpr IndexT CAPACITY_MASK = static_cast<IndexT>(Capacity - 1);

    SpscRingBuffer() = default;

    // Producer-only: reserves a writable slot if space is available.
    T* acquireWriteSlot(IndexT& outNextHead) {
        const IndexT h = _head.load(std::memory_order_relaxed);
        const IndexT next = static_cast<IndexT>((h + 1) & CAPACITY_MASK);
        if (next == _tail.load(std::memory_order_acquire)) {
            return nullptr;
        }
        outNextHead = next;
        return &_items[h];
    }

    void commitWriteSlot(IndexT nextHead) {
        _head.store(nextHead, std::memory_order_release);
    }

    bool tryPush(const T& item) {
        IndexT nextHead = 0;
        T* slot = acquireWriteSlot(nextHead);
        if (!slot) return false;
        *slot = item;
        commitWriteSlot(nextHead);
        return true;
    }

    // Consumer-only: returns a readable slot if non-empty.
    const T* acquireReadSlot(IndexT& outNextTail) const {
        const IndexT t = _tail.load(std::memory_order_relaxed);
        if (t == _head.load(std::memory_order_acquire)) {
            return nullptr;
        }
        outNextTail = static_cast<IndexT>((t + 1) & CAPACITY_MASK);
        return &_items[t];
    }

    void commitReadSlot(IndexT nextTail) {
        _tail.store(nextTail, std::memory_order_release);
    }

    bool tryPop(T& out) {
        IndexT nextTail = 0;
        const T* slot = acquireReadSlot(nextTail);
        if (!slot) return false;
        out = *slot;
        commitReadSlot(nextTail);
        return true;
    }

private:
    std::atomic<IndexT> _head{0};
    std::atomic<IndexT> _tail{0};
    std::array<T, Capacity> _items{};
};
