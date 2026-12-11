#include "SerialForwarder.h"
#include <HardwareSerial.h> 
#include <MycilaWebSerial.h>

SerialForwarder::SerialForwarder(WebSerial* webSerial, HardwareSerial* hwSerial) 
    : _hwSerial(hwSerial), 
      _webSerial(webSerial), 
      _isValid(true), 
      _webSerialEnabled(true),
      _activeClients(0),
      _streamBuffer(nullptr),
      _flushTaskHandle(nullptr)
{
    _mutex = xSemaphoreCreateMutex();

    if (!_webSerial) {
        if (_hwSerial) _hwSerial->println("CRITICAL: WebSerial is null!");
        _isValid = false;
        _webSerialEnabled = false;
        return;
    }

    // Allocate resources ONCE to prevent heap fragmentation and lifecycle race conditions
    _streamBuffer = xStreamBufferCreate(BUFFER_CAPACITY, 16);
    if (_streamBuffer != NULL) {
        xTaskCreatePinnedToCore(SerialForwarder::flushTask, "LogFlush", 3072, this, 1, &_flushTaskHandle, 0);
    } else {
        if (_hwSerial) _hwSerial->println("[WEB_SERIAL] OOM during buffer allocation!");
    }
}

SerialForwarder::~SerialForwarder() {
    // Only cleanup the Mutex. The task and stream buffer are meant to run indefinitely.
    if (_mutex) {
        vSemaphoreDelete(_mutex);
        _mutex = nullptr;
    }
}

size_t SerialForwarder::write(uint8_t character) {
    return write(&character, 1);
}

size_t SerialForwarder::write(const uint8_t *buffer, size_t size) {
    // [FIX] Detect if we are inside a hardware interrupt/panic
    // If we are in an ISR, we MUST NOT attempt to take the FreeRTOS Mutex.
    // We also skip WebSerial buffering to minimize overhead and prevent further crashes.
    if (xPortInIsrContext()) {
        if (_hwSerial && _hwSerial->availableForWrite() >= size) {
            _hwSerial->write(buffer, size);
        }
        return size; 
    }

    // <--- LOCK THE MUTEX --->
    // This protects the HardwareSerial and the StreamBuffer from concurrent core crashes
    if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);

    if (_hwSerial) _hwSerial->write(buffer, size);

    if (!_isValid || !_webSerialEnabled || _activeClients == 0 || !_streamBuffer) {
        if (_mutex) xSemaphoreGive(_mutex);
        return size;
    }

    size_t bytesSent = xStreamBufferSend(_streamBuffer, buffer, size, pdMS_TO_TICKS(2));
    if (bytesSent < size) {
        _droppedBytes += (size - bytesSent);
        if (_hwSerial) _hwSerial->print("!"); 
    }

    if (_flushTaskHandle) {
        xTaskNotifyGive(_flushTaskHandle);
    }

    // <--- UNLOCK THE MUTEX --->
    if (_mutex) xSemaphoreGive(_mutex);
    return size;
}

void SerialForwarder::updateClientCount(int count) {
    _activeClients = count;
}

void SerialForwarder::flushWebSerial() {
    if (_flushTaskHandle) xTaskNotifyGive(_flushTaskHandle);
}

void SerialForwarder::enableWebSerial(bool enable) {
    _webSerialEnabled = enable;
    if (!enable && _streamBuffer) xStreamBufferReset(_streamBuffer);
}

// --- Background Task ---
void SerialForwarder::flushTask(void* parameter) {
    SerialForwarder* self = static_cast<SerialForwarder*>(parameter);
    uint8_t batchBuffer[MAX_PACKET_SIZE];

    while (true) {
        // [FIX] Prevent pulling data out of the stream and losing it if we can't allocate memory to send it
        if (ESP.getFreeHeap() < 15000) {
             vTaskDelay(pdMS_TO_TICKS(100));
             continue;
        }

        size_t totalBytes = xStreamBufferReceive(self->_streamBuffer, batchBuffer, MAX_PACKET_SIZE, portMAX_DELAY);

        if (totalBytes > 0 && self->_webSerial && self->_webSerialEnabled) {
            AsyncWebSocketMessageBuffer* wsBuffer = self->_webSerial->makeBuffer(totalBytes);
            if (wsBuffer) {
                memcpy(wsBuffer->get(), batchBuffer, totalBytes);
                self->_webSerial->send(wsBuffer);
                vTaskDelay(pdMS_TO_TICKS(totalBytes > 256 ? 60 : 20));
            } else {
                self->_allocFailures += 1;
                vTaskDelay(pdMS_TO_TICKS(100));
            }
        }
    }
}
