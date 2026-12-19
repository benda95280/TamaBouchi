#include "SerialForwarder.h"
#include <HardwareSerial.h> 
#include <MycilaWebSerial.h>

SerialForwarder::SerialForwarder(WebSerial* webSerial, HardwareSerial* hwSerial) 
    : _hwSerial(hwSerial), 
      _webSerial(webSerial), 
      _isValid(true), 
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

    // StreamBuffer (8KB) is allocated lazily when a WebSerial client connects
    xTaskCreatePinnedToCore(SerialForwarder::flushTask, "LogFlush", 3072, this, 1, &_flushTaskHandle, 0);
}

SerialForwarder::~SerialForwarder() {
    if (_flushTaskHandle) {
        _stopping.store(true, std::memory_order_release);
        xTaskNotifyGiveIndexed(_flushTaskHandle, 1);
        // Give flushTask a brief window to exit cleanly before freeing resources
        for (int i = 0; i < 25 && _flushTaskHandle != nullptr; ++i) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (_flushTaskHandle) {
            vTaskDelete(_flushTaskHandle);
            _flushTaskHandle = nullptr;
        }
    }
    if (_streamBuffer) {
        vStreamBufferDelete(_streamBuffer);
        _streamBuffer = nullptr;
    }
    if (_mutex) {
        vSemaphoreDelete(_mutex);
        _mutex = nullptr;
    }
}

size_t SerialForwarder::write(uint8_t character) {
    return write(&character, 1);
}

size_t SerialForwarder::write(const uint8_t *buffer, size_t size) {
    // HardwareSerial is not guaranteed ISR-safe; drop safely instead of blocking/panicking in ISR context.
    if (xPortInIsrContext()) {
        _droppedBytes.fetch_add(size, std::memory_order_relaxed);
        return size;
    }

    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        _droppedBytes.fetch_add(size, std::memory_order_relaxed);
        return size;
    }

    if (_hwSerial) {
        bool promptOn = _promptActive.load(std::memory_order_acquire) && (_promptRedrawFn != nullptr);
        if (promptOn && !_hwAtLineStart && !_logLineOpen) {
            _hwSerial->write("\r\x1b[2K", 5);
            _logLineOpen = true;
        }
        _hwSerial->write(buffer, size);
        if (size > 0) {
            bool endedWithNewline = (buffer[size - 1] == '\n');
            _hwAtLineStart = endedWithNewline;
            if (endedWithNewline) {
                _logLineOpen = false;
                if (promptOn) {
                    _promptRedrawFn(_promptRedrawCtx, *_hwSerial);
                    _hwAtLineStart = false;
                }
            }
        }
    }

    if (_secondarySinkFn) {
        _secondarySinkFn(_secondarySinkCtx, buffer, size);
    }

    if (!_isValid || !_webSerialEnabled.load(std::memory_order_acquire) || _activeClients.load(std::memory_order_acquire) <= 0 || !_streamBuffer) {
        if (_mutex) xSemaphoreGive(_mutex);
        return size;
    }

    size_t bytesSent = xStreamBufferSend(_streamBuffer, buffer, size, 0);
    if (bytesSent < size) {
        _droppedBytes += (size - bytesSent);
    }

    if (_mutex) xSemaphoreGive(_mutex);
    return size;
}

void SerialForwarder::updateClientCount(int count) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (count > 0 && _isValid && _webSerialEnabled.load(std::memory_order_acquire) && !_streamBuffer) {
            _streamBuffer = xStreamBufferCreate(BUFFER_CAPACITY, 16);
            if (!_streamBuffer) {
                _allocFailures.fetch_add(1, std::memory_order_relaxed);
                if (_hwSerial) {
                    _hwSerial->println("[WEB_SERIAL] OOM during lazy buffer allocation!");
                }
            }
        }
        _activeClients.store(count, std::memory_order_release);
        xSemaphoreGive(_mutex);
    } else if (!_mutex) {
        _activeClients.store(count, std::memory_order_release);
    }

    if (count > 0 && _flushTaskHandle) {
        xTaskNotifyGiveIndexed(_flushTaskHandle, 1);
    }
}

void SerialForwarder::enableWebSerial(bool enable) {
    _webSerialEnabled.store(enable, std::memory_order_release);
    if (!enable) {
        // Defer xStreamBufferReset() to flushTask (the sole receiver) so it cannot
        // fail while flushTask is blocked inside xStreamBufferReceive().
        _resetStreamPending.store(true, std::memory_order_release);
        if (_flushTaskHandle) {
            xTaskNotifyGiveIndexed(_flushTaskHandle, 1);
        }
    }
}

void SerialForwarder::setPromptRedraw(PromptRedrawFn fn, void* ctx) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        _promptRedrawFn = fn;
        _promptRedrawCtx = ctx;
        xSemaphoreGive(_mutex);
    } else if (!_mutex) {
        _promptRedrawFn = fn;
        _promptRedrawCtx = ctx;
    }
}

void SerialForwarder::setPromptActive(bool active) {
    _promptActive.store(active, std::memory_order_release);
}

void SerialForwarder::writeInteractive(const uint8_t* buffer, size_t size) {
    if (!buffer || size == 0 || !_hwSerial) return;
    if (xPortInIsrContext()) return;
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return;
    _hwSerial->write(buffer, size);
    _hwAtLineStart = (buffer[size - 1] == '\n');
    if (_hwAtLineStart) {
        _logLineOpen = false;
    }
    if (_mutex) xSemaphoreGive(_mutex);
}

void SerialForwarder::writeInteractive(const char* str) {
    if (!str) return;
    writeInteractive(reinterpret_cast<const uint8_t*>(str), strlen(str));
}

void SerialForwarder::setSecondarySink(SecondarySinkFn fn, void* ctx) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        _secondarySinkFn = fn;
        _secondarySinkCtx = ctx;
        xSemaphoreGive(_mutex);
    } else if (!_mutex) {
        _secondarySinkFn = fn;
        _secondarySinkCtx = ctx;
    }
}

size_t SerialForwarder::getStreamBufferBytesUsed() const {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(20)) != pdTRUE) {
        return 0;
    }
    size_t used = _streamBuffer ? xStreamBufferBytesAvailable(_streamBuffer) : 0;
    if (_mutex) xSemaphoreGive(_mutex);
    return used;
}

// --- Background Task ---
void SerialForwarder::flushTask(void* parameter) {
    SerialForwarder* self = static_cast<SerialForwarder*>(parameter);
    uint8_t batchBuffer[MAX_PACKET_SIZE];

    while (!self->_stopping.load(std::memory_order_acquire)) {
        if (self->_resetStreamPending.exchange(false, std::memory_order_acq_rel)) {
            StreamBufferHandle_t sbToReset = self->_streamBuffer;
            if (sbToReset) {
                xStreamBufferReset(sbToReset);
            }
        }

        if (self->_activeClients.load(std::memory_order_acquire) <= 0) {
            if (self->_mutex) xSemaphoreTake(self->_mutex, portMAX_DELAY);
            if (self->_activeClients.load(std::memory_order_relaxed) <= 0 && self->_streamBuffer) {
                vStreamBufferDelete(self->_streamBuffer);
                self->_streamBuffer = nullptr;
            }
            if (self->_mutex) xSemaphoreGive(self->_mutex);

            ulTaskNotifyTakeIndexed(1, pdTRUE, portMAX_DELAY);
            continue;
        }

        // Prevent pulling data out of the stream and losing it if we can't allocate memory to send it
        if (ESP.getFreeHeap() < 15000) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        StreamBufferHandle_t sb = self->_streamBuffer;
        if (!sb) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        size_t totalBytes = xStreamBufferReceive(sb, batchBuffer, MAX_PACKET_SIZE, pdMS_TO_TICKS(100));

        if (self->_stopping.load(std::memory_order_acquire)) {
            break;
        }

        if (totalBytes > 0 && self->_webSerial && self->_webSerialEnabled.load(std::memory_order_acquire) &&
            !self->_resetStreamPending.load(std::memory_order_acquire) &&
            self->_activeClients.load(std::memory_order_acquire) > 0) {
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
    self->_flushTaskHandle = nullptr;
    vTaskDelete(nullptr);
}
