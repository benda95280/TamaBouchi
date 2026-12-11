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

    // --- WebSerial Buffering Control ---
    void flushWebSerial(); // Now just notifies the task

    // --- WebSerial Control ---
    void enableWebSerial(bool enable); 

private:
    HardwareSerial* _hwSerial;
    WebSerial* _webSerial;
    bool _isValid;
    bool _webSerialEnabled;
    
    // [NEW] Track active clients to skip processing when 0
    volatile int _activeClients = 0; 
    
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