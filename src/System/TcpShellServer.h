#ifndef TCP_SHELL_SERVER_H
#define TCP_SHELL_SERVER_H

#include <Arduino.h>
#include <AsyncTCP.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include "../Helper/LineEditor.h"

class AsyncWebServer;
class SerialForwarder;
class SerialCommandHandler;
class WiFiManager;

// Minimal single-client Raw TCP / Telnet shell (port 23) with web approval gate.
// Zero extra FreeRTOS tasks, zero heap buffers when idle.
class TcpShellServer {
public:
    static constexpr uint16_t SHELL_PORT = 23;
    static constexpr uint32_t APPROVAL_TIMEOUT_MS = 30000;

    enum class State : uint8_t {
        IDLE = 0,
        PENDING,
        APPROVED
    };

    TcpShellServer();
    ~TcpShellServer();

    void begin(AsyncWebServer* httpServer, SerialForwarder* forwarder, SerialCommandHandler* cmdHandler, WiFiManager* wifiManager = nullptr);
    void update();

private:
    static constexpr size_t TX_BUF_SIZE = 1024;
    static constexpr size_t CMD_BUF_SIZE = 128;

    AsyncServer _server{SHELL_PORT};
    AsyncClient* _client = nullptr;
    SerialForwarder* _forwarder = nullptr;
    SerialCommandHandler* _cmdHandler = nullptr;
    WiFiManager* _wifiManager = nullptr;
    SemaphoreHandle_t _clientMutex = nullptr;
    portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;

    State _state = State::IDLE;
    uint8_t _clientIp[4] = {0, 0, 0, 0};
    unsigned long _connectTimeMs = 0;

    std::atomic<bool> _closeRequested{false};
    std::atomic<bool> _inCommand{false};
    std::atomic<bool> _hasWork{false};
    uint8_t _iacState = 0; // 0=normal, 1=after IAC, 2=skip option byte, 3=in SB..SE, 4=in SB after IAC
    uint8_t _sshMatchIdx = 0;
    bool _sshChecked = false;

    // Live line editor (for echo, CRLF/CR-NUL collapsing & ANSI prompt redraw)
    LineEditor<CMD_BUF_SIZE> _editor;

    // Single pending submitted command executed safely in loop()
    char _pendingCmd[CMD_BUF_SIZE];
    bool _pendingCmdReady = false;

    // Non-blocking fixed TX ring buffer drained in update()
    char _txBuf[TX_BUF_SIZE];
    size_t _txHead = 0;
    size_t _txTail = 0;
    bool _txAtLineStart = true;
    bool _txLogOpen = false;

    // Helpers (ring push requires caller to hold _mux)
    void txPushLocked(const char* data, size_t len);
    void txPushCStrLocked(const char* str);
    void queueOutput(const uint8_t* data, size_t len);
    void queueRaw(const char* data, size_t len);
    void handleRxBytes(const uint8_t* data, size_t len);
    void resetSessionLocked();

    // Static trampolines (avoid std::function overhead)
    static void onNewClient(void* arg, AsyncClient* client);
    static void onBusyDisconnect(void* arg, AsyncClient* client);
    static void onClientData(void* arg, AsyncClient* client, void* data, size_t len);
    static void onClientDisconnect(void* arg, AsyncClient* client);
    static void onClientError(void* arg, AsyncClient* client, int8_t error);
    static void onForwarderOutput(void* ctx, const uint8_t* buffer, size_t size);
};

#endif // TCP_SHELL_SERVER_H
