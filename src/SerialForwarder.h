#ifndef SERIAL_FORWARDER_H
#define SERIAL_FORWARDER_H

#include <Arduino.h>
#include <pgmspace.h>
#include <Print.h>
#include <stddef.h>          
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/stream_buffer.h>
#include <freertos/semphr.h>
#include <atomic>

class HardwareSerial;
class WebSerial;

class SerialForwarder : public Print { 
public:
    // Increased buffer size to handle bursts of logs without blocking
    SerialForwarder(WebSerial* webSerial, HardwareSerial* hwSerial = nullptr);
    ~SerialForwarder();
    
    // --- Print implementation ---
    virtual size_t write(uint8_t character) override;
    virtual size_t write(const uint8_t *buffer, size_t size) override;

    // [NEW] Update the internal client count to enable/disable buffering
    void updateClientCount(int count);

    // --- WebSerial Control ---
    void enableWebSerial(bool enable);

    // --- Optional secondary sink (e.g. TcpShellServer) ---
    using SecondarySinkFn = void (*)(void* ctx, const uint8_t* buffer, size_t size);
    void setSecondarySink(SecondarySinkFn fn, void* ctx);

    // --- Interactive UART prompt coordination (PuTTY / serial console only) ---
    using PromptRedrawFn = void (*)(void* ctx, HardwareSerial& out);
    void setPromptRedraw(PromptRedrawFn fn, void* ctx);
    void setPromptActive(bool active);
    void writeInteractive(const uint8_t* buffer, size_t size);
    void writeInteractive(const char* str);

    // --- Diagnostics for benchmarking & monitoring ---
    [[nodiscard]] int getActiveClientCount() const { return _activeClients.load(std::memory_order_acquire); }
    [[nodiscard]] bool isStreamBufferAllocated() const { return _streamBuffer != nullptr; }
    [[nodiscard]] uint32_t getDroppedBytes() const { return _droppedBytes.load(std::memory_order_relaxed); }
    [[nodiscard]] uint32_t getAllocFailures() const { return _allocFailures.load(std::memory_order_relaxed); }
    [[nodiscard]] size_t getStreamBufferCapacity() const { return BUFFER_CAPACITY; }
    [[nodiscard]] size_t getStreamBufferBytesUsed() const;

private:
    HardwareSerial* _hwSerial;
    WebSerial* _webSerial;
    bool _isValid;
    std::atomic<bool> _webSerialEnabled{true};
    std::atomic<bool> _resetStreamPending{false};
    std::atomic<bool> _stopping{false};
    std::atomic<bool> _promptActive{false};
    PromptRedrawFn _promptRedrawFn = nullptr;
    void* _promptRedrawCtx = nullptr;
    bool _hwAtLineStart = true;
    bool _logLineOpen = false;
    SecondarySinkFn _secondarySinkFn = nullptr;
    void* _secondarySinkCtx = nullptr;
    
    // [NEW] Track active clients to skip processing when 0
    std::atomic<int> _activeClients{0}; 
    
    // Diagnostics for silent failures
    std::atomic<uint32_t> _droppedBytes{0};
    std::atomic<uint32_t> _allocFailures{0};

    // FreeRTOS Stream Buffer replaces manual char arrays and mutexes
    StreamBufferHandle_t _streamBuffer;
    
    // Background task handle
    TaskHandle_t _flushTaskHandle = nullptr;
    SemaphoreHandle_t _mutex = nullptr;

    // Internal task function
    static void flushTask(void* parameter);

    // Configuration
    static const size_t BUFFER_CAPACITY = 8192; // Increased capacity
    static const size_t MAX_PACKET_SIZE = 512; // Reduced to prevent AsyncTCP window exhaustion

};

#endif // SERIAL_FORWARDER_H