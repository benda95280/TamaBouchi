#include "BenchPage22_SerialBurst.h"
#include "../../../SerialForwarder.h"
#include "../../../DebugUtils.h"
#include <Arduino.h>
#include <esp_timer.h>
#include <esp_cpu.h>
#include <cstring>
#include <cstdio>
#include <algorithm>

namespace {
    // 64-byte compact line template (padded cleanly with CRLF at 64 chars)
    void initBurstTemplate(uint8_t* buf, size_t len) {
        if (len < 16) return;
        memcpy(buf, "[BURST #000] ", 13);
        for (size_t i = 13; i + 2 < len; ++i) {
            buf[i] = static_cast<uint8_t>('A' + (i % 26));
        }
        buf[len - 2] = '\r';
        buf[len - 1] = '\n';
    }

    inline void stampBurstSeq(uint8_t* buf, int seq) {
        buf[8]  = static_cast<uint8_t>('0' + ((seq / 100) % 10));
        buf[9]  = static_cast<uint8_t>('0' + ((seq / 10) % 10));
        buf[10] = static_cast<uint8_t>('0' + (seq % 10));
    }

    uint32_t waitForStreamDrain(SerialForwarder* sf, uint32_t maxWaitMs, size_t& peakOrEndUsed) {
        if (!sf || !sf->isStreamBufferAllocated()) {
            peakOrEndUsed = 0;
            return 0;
        }
        int64_t startUs = esp_timer_get_time();
        unsigned long startMs = millis();
        while (sf->getStreamBufferBytesUsed() > 0 && (millis() - startMs) < maxWaitMs) {
            delay(10);
        }
        peakOrEndUsed = sf->getStreamBufferBytesUsed();
        return static_cast<uint32_t>(esp_timer_get_time() - startUs);
    }
}

void BenchPage22_SerialBurst::run(const BenchmarkTestData& /*data*/) {
    if (!_serial) {
        for (size_t i = 0; i < _results.size(); ++i) {
            _results[i] = { "No SerialPtr", 0u, 0.0f, 0.0f };
        }
        debugPrint(DebugFeature::SYSTEM, "  [Verify] SerialForwarder pointer is null; skipping burst test.");
        return;
    }

    // Drain any previous benchmark page logs so the 8KB StreamBuffer starts clean
    size_t preDrainRem = 0;
    if (_serial->isStreamBufferAllocated()) {
        waitForStreamDrain(_serial, 400, preDrainRem);
    }

    const int clients = _serial->getActiveClientCount();
    const bool hasClient = (clients > 0);
    const bool bufAllocated = _serial->isStreamBufferAllocated();
    const size_t cap = _serial->getStreamBufferCapacity();
    const size_t usedStart = _serial->getStreamBufferBytesUsed();
    const uint32_t heapStart = ESP.getFreeHeap();

    // Small payload chunk (128 B): 16 chunks = 2,048 B (within 8KB), 72 chunks = 9,216 B (exceeds 8KB!)
    constexpr size_t CHUNK_LEN = 128;
    constexpr int SMALL_CHUNKS = 16;   // 2,048 B
    constexpr int OVER_CHUNKS  = 72;   // 9,216 B (> 8,192 B WebSerial StreamBuffer capacity)
    constexpr size_t SMALL_TOTAL = CHUNK_LEN * SMALL_CHUNKS;
    constexpr size_t OVER_TOTAL  = CHUNK_LEN * OVER_CHUNKS;

    uint8_t lineBuf[CHUNK_LEN];
    initBurstTemplate(lineBuf, CHUNK_LEN);

    // 1. 2 KB Burst Write (fits inside 4KB HW UART FIFO + 8KB WebSerial StreamBuffer)
    uint32_t dropBefore1 = _serial->getDroppedBytes();
    uint32_t allocBefore1 = _serial->getAllocFailures();
    uint32_t writeUs1 = 0, writeCyc1 = 0;
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < SMALL_CHUNKS; ++i) {
            stampBurstSeq(lineBuf, i);
            _serial->write(lineBuf, CHUNK_LEN);
        }
        writeCyc1 = esp_cpu_get_cycle_count() - startCycles;
        writeUs1 = static_cast<uint32_t>(esp_timer_get_time() - startUs);
    }
    size_t usedPeak1 = _serial->getStreamBufferBytesUsed();
    uint32_t dropDelta1 = _serial->getDroppedBytes() - dropBefore1;
    uint32_t allocDelta1 = _serial->getAllocFailures() - allocBefore1;

    size_t endUsed1 = 0;
    uint32_t drainUs1 = waitForStreamDrain(_serial, 600, endUsed1);

    // 2. 9 KB Overflow Burst Write (> 8,192 B lazy StreamBuffer & > 4KB HW UART FIFO)
    uint32_t dropBefore2 = _serial->getDroppedBytes();
    uint32_t allocBefore2 = _serial->getAllocFailures();
    uint32_t minHeapDuring = ESP.getFreeHeap();
    uint32_t writeUs2 = 0, writeCyc2 = 0;
    {
        int64_t startUs = esp_timer_get_time();
        uint32_t startCycles = esp_cpu_get_cycle_count();
        for (int i = 0; i < OVER_CHUNKS; ++i) {
            stampBurstSeq(lineBuf, 100 + i);
            _serial->write(lineBuf, CHUNK_LEN);
            if ((i & 7) == 7) {
                uint32_t h = ESP.getFreeHeap();
                if (h < minHeapDuring) minHeapDuring = h;
            }
        }
        writeCyc2 = esp_cpu_get_cycle_count() - startCycles;
        writeUs2 = static_cast<uint32_t>(esp_timer_get_time() - startUs);
    }
    size_t usedPeak2 = _serial->getStreamBufferBytesUsed();
    uint32_t dropDelta2 = _serial->getDroppedBytes() - dropBefore2;
    uint32_t allocDelta2 = _serial->getAllocFailures() - allocBefore2;

    size_t endUsed2 = 0;
    uint32_t drainUs2 = waitForStreamDrain(_serial, 1500, endUsed2);
    const uint32_t heapAfter = ESP.getFreeHeap();

    const float cpuMhz = static_cast<float>(getCpuFrequencyMhz());
    float cycPerByte1 = static_cast<float>(writeCyc1) / static_cast<float>(SMALL_TOTAL);
    float cycPerByte2 = static_cast<float>(writeCyc2) / static_cast<float>(OVER_TOTAL);
    float cycDrain1   = static_cast<float>(drainUs1) * cpuMhz / static_cast<float>(SMALL_TOTAL);
    float cycDrain2   = static_cast<float>(drainUs2) * cpuMhz / static_cast<float>(OVER_TOTAL);

    constexpr float BYTES_TO_KIB = 1000000.0f / 1024.0f;
    const float kbps1 = (writeUs1 > 0) ? (static_cast<float>(SMALL_TOTAL) * BYTES_TO_KIB / static_cast<float>(writeUs1)) : 0.0f;
    const float kbps2 = (writeUs2 > 0) ? (static_cast<float>(OVER_TOTAL)  * BYTES_TO_KIB / static_cast<float>(writeUs2)) : 0.0f;
    const float drainKbps2 = (drainUs2 > 0 && hasClient)
        ? (static_cast<float>(OVER_TOTAL - dropDelta2 - endUsed2) * BYTES_TO_KIB / static_cast<float>(drainUs2))
        : 0.0f;

    _results[0] = { hasClient ? "WS 2KB Burst"  : "NoWS 2KB Wr", writeUs1, cycPerByte1, 1.0f };
    _results[1] = { hasClient ? "WS 9KB Burst"  : "NoWS 9KB Wr", writeUs2, cycPerByte2, (cycPerByte2 > 0.0f) ? (cycPerByte1 / cycPerByte2) : 0.0f };
    _results[2] = { hasClient ? "WS 2KB Drain"  : "NoWS Drain2K", drainUs1, cycDrain1,  (drainUs1 > 0) ? (static_cast<float>(writeUs1) / static_cast<float>(drainUs1)) : 0.0f };
    _results[3] = { hasClient ? "WS 9KB Drain"  : "NoWS Drain9K", drainUs2, cycDrain2,  (drainUs2 > 0) ? (static_cast<float>(writeUs2) / static_cast<float>(drainUs2)) : 0.0f };

    if (!hasClient) {
        debugPrintf(DebugFeature::SYSTEM,
                    "  [Verify] WebSerial=NO_CLIENT (clients=%d, lazyBuf=%s cap=%lu usedStart=%lu preRem=%lu)",
                    clients, bufAllocated ? "ON" : "OFF", static_cast<unsigned long>(cap),
                    static_cast<unsigned long>(usedStart), static_cast<unsigned long>(preDrainRem));
        debugPrintf(DebugFeature::SYSTEM,
                    "  [Verify] HW-only -> 2KB: %lu us (%.1f KB/s) | 9KB: %lu us (%.1f KB/s) | drop=%lu/%lu heap=%lu->%lu B",
                    static_cast<unsigned long>(writeUs1), static_cast<double>(kbps1),
                    static_cast<unsigned long>(writeUs2), static_cast<double>(kbps2),
                    static_cast<unsigned long>(dropDelta1), static_cast<unsigned long>(dropDelta2),
                    static_cast<unsigned long>(heapStart), static_cast<unsigned long>(heapAfter));
    } else {
        debugPrintf(DebugFeature::SYSTEM,
                    "  [Verify] WebSerial=ACTIVE (clients=%d, lazyBuf=%s cap=%lu usedStart=%lu preRem=%lu)",
                    clients, bufAllocated ? "ON" : "OFF", static_cast<unsigned long>(cap),
                    static_cast<unsigned long>(usedStart), static_cast<unsigned long>(preDrainRem));
        debugPrintf(DebugFeature::SYSTEM,
                    "  [Verify] 2KB: wr=%lu us (%.1f KB/s) peak=%lu B drain=%lu us rem=%lu drop=%lu fail=%lu",
                    static_cast<unsigned long>(writeUs1), static_cast<double>(kbps1),
                    static_cast<unsigned long>(usedPeak1), static_cast<unsigned long>(drainUs1),
                    static_cast<unsigned long>(endUsed1),
                    static_cast<unsigned long>(dropDelta1), static_cast<unsigned long>(allocDelta1));
        debugPrintf(DebugFeature::SYSTEM,
                    "  [Verify] 9KB: wr=%lu us (%.1f KB/s) peak=%lu B drain=%lu us (%.1f KB/s) rem=%lu drop=%lu fail=%lu heap=%lu/%lu/%lu",
                    static_cast<unsigned long>(writeUs2), static_cast<double>(kbps2),
                    static_cast<unsigned long>(usedPeak2), static_cast<unsigned long>(drainUs2),
                    static_cast<double>(drainKbps2), static_cast<unsigned long>(endUsed2),
                    static_cast<unsigned long>(dropDelta2), static_cast<unsigned long>(allocDelta2),
                    static_cast<unsigned long>(heapStart), static_cast<unsigned long>(minHeapDuring),
                    static_cast<unsigned long>(heapAfter));
    }
}
