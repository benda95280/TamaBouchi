#include "TcpShellServer.h"
#include <ESPAsyncWebServer.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include "SerialForwarder.h"
#include "SerialCommandHandler.h"

namespace {
    constexpr const char PROMPT_STR[] = "Tama> ";
    constexpr const char ANSI_CLEAR_LINE[] = "\r\x1b[2K";
    constexpr const char MSG_WAIT[] = "[TcpShell] Waiting for approval on web page (30s)...\r\n";
    constexpr const char MSG_APPROVED[] = "\r\n[TcpShell] Approved.\r\n";
    constexpr const char MSG_DENIED[] = "\r\n[TcpShell] Connection denied.\r\n";
    constexpr const char MSG_TIMEOUT[] = "\r\n[TcpShell] Approval timed out.\r\n";
    constexpr const char MSG_KILLED[] = "\r\n[TcpShell] Session closed by web console.\r\n";
    constexpr const char MSG_BUSY[] = "Busy: another TCP shell session is active.\r\n";

    // RFC 4253 banner + unencrypted SSH_MSG_DISCONNECT (code 11: BY_APPLICATION)
    // Makes PuTTY show a readable popup instead of a blank hanging window.
    constexpr const char SSH_BANNER[] = "SSH-2.0-TamaShell_NotSSH\r\n";
    constexpr uint8_t SSH_DISCONNECT_PKT[72] = {
        0x00, 0x00, 0x00, 0x44, // packet_length = 68 (1 pad_len + 56 payload + 11 pad)
        0x0B,                   // padding_length = 11
        0x01,                   // SSH_MSG_DISCONNECT
        0x00, 0x00, 0x00, 0x0B, // reason = SSH_DISCONNECT_BY_APPLICATION (11)
        0x00, 0x00, 0x00, 0x2B, // description length = 43
        'U','s','e',' ','T','e','l','n','e','t',' ','o','r',' ','R','a','w',' ',
        'm','o','d','e',' ','(','n','o','t',' ','S','S','H',')',' ','o','n',' ',
        'p','o','r','t',' ','2','3',
        0x00, 0x00, 0x00, 0x00, // language tag length = 0
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 // 11 bytes padding
    };
}

TcpShellServer::TcpShellServer() {
    _cmdBuf[0] = '\0';
    _pendingCmd[0] = '\0';
    _clientMutex = xSemaphoreCreateRecursiveMutex();
}

TcpShellServer::~TcpShellServer() {
    if (_forwarder) {
        _forwarder->setSecondarySink(nullptr, nullptr);
    }
    _server.end();
    if (_clientMutex) {
        if (xSemaphoreTakeRecursive(_clientMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (_client) {
                AsyncClient* c = _client;
                _client = nullptr;
                c->close();
            }
            xSemaphoreGiveRecursive(_clientMutex);
        }
        vSemaphoreDelete(_clientMutex);
        _clientMutex = nullptr;
    }
}

void TcpShellServer::begin(AsyncWebServer* httpServer, SerialForwarder* forwarder, SerialCommandHandler* cmdHandler) {
    _forwarder = forwarder;
    _cmdHandler = cmdHandler;

    if (_forwarder) {
        _forwarder->setSecondarySink(&TcpShellServer::onForwarderOutput, this);
    }

    if (httpServer) {
        httpServer->on("/tcp_status", HTTP_GET, [this](AsyncWebServerRequest* request) {
            State st;
            uint8_t ip[4];
            unsigned long connectMs;
            portENTER_CRITICAL(&_mux);
            st = _closeRequested.load(std::memory_order_acquire) ? State::IDLE : _state;
            memcpy(ip, _clientIp, sizeof(ip));
            connectMs = _connectTimeMs;
            portEXIT_CRITICAL(&_mux);

            char json[96];
            if (st == State::PENDING) {
                unsigned long elapsed = millis() - connectMs;
                unsigned long rem = (elapsed < APPROVAL_TIMEOUT_MS) ? ((APPROVAL_TIMEOUT_MS - elapsed + 999UL) / 1000UL) : 0UL;
                snprintf(json, sizeof(json),
                         "{\"state\":\"pending\",\"ip\":\"%u.%u.%u.%u\",\"rem\":%lu}",
                         ip[0], ip[1], ip[2], ip[3], rem);
            } else if (st == State::APPROVED) {
                snprintf(json, sizeof(json),
                         "{\"state\":\"connected\",\"ip\":\"%u.%u.%u.%u\"}",
                         ip[0], ip[1], ip[2], ip[3]);
            } else {
                snprintf(json, sizeof(json), "{\"state\":\"idle\"}");
            }
            request->send(200, "application/json", json);
        });

        httpServer->on("/tcp_action", HTTP_POST, [this](AsyncWebServerRequest* request) {
            const AsyncWebParameter* opParam = request->getParam("op", false);
            if (!opParam) {
                request->send(400, "text/plain", "Missing op");
                return;
            }
            const String& op = opParam->value();
            if (op == "approve") {
                portENTER_CRITICAL(&_mux);
                if (_state == State::PENDING && !_closeRequested.load(std::memory_order_acquire)) {
                    _state = State::APPROVED;
                    _txAtLineStart = true;
                    _txLogOpen = false;
                    txPushCStrLocked(MSG_APPROVED);
                    txPushLocked(PROMPT_STR, sizeof(PROMPT_STR) - 1);
                    _txAtLineStart = false;
                }
                portEXIT_CRITICAL(&_mux);
                request->send(200, "text/plain", "OK");
            } else if (op == "deny" || op == "kill") {
                portENTER_CRITICAL(&_mux);
                if (_state != State::IDLE) {
                    const char* msg = (op == "deny") ? MSG_DENIED : MSG_KILLED;
                    txPushCStrLocked(msg);
                    _closeRequested.store(true, std::memory_order_release);
                }
                portEXIT_CRITICAL(&_mux);
                request->send(200, "text/plain", "OK");
            } else {
                request->send(400, "text/plain", "Invalid op");
            }
        });
    }

    _server.onClient(&TcpShellServer::onNewClient, this);
    _server.begin();
}

void TcpShellServer::txPushLocked(const char* data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        size_t next = (_txHead + 1) % TX_BUF_SIZE;
        if (next == _txTail) {
            break; // Ring full: drop newest bytes rather than blocking or allocating
        }
        _txBuf[_txHead] = data[i];
        _txHead = next;
    }
}

void TcpShellServer::txPushCStrLocked(const char* str) {
    if (str) {
        txPushLocked(str, strlen(str));
    }
}

void TcpShellServer::queueOutput(const uint8_t* data, size_t len) {
    if (!data || len == 0) return;

    portENTER_CRITICAL(&_mux);
    if (_state != State::APPROVED) {
        portEXIT_CRITICAL(&_mux);
        return;
    }

    bool promptOn = !_inCommand.load(std::memory_order_acquire);
    if (promptOn && !_txAtLineStart && !_txLogOpen) {
        txPushLocked(ANSI_CLEAR_LINE, sizeof(ANSI_CLEAR_LINE) - 1);
        _txLogOpen = true;
    }
    txPushLocked(reinterpret_cast<const char*>(data), len);

    bool endedWithNewline = (data[len - 1] == '\n');
    _txAtLineStart = endedWithNewline;
    if (endedWithNewline) {
        _txLogOpen = false;
        if (promptOn) {
            txPushLocked(PROMPT_STR, sizeof(PROMPT_STR) - 1);
            if (_cmdLen > 0) {
                txPushLocked(_cmdBuf, _cmdLen);
            }
            _txAtLineStart = false;
        }
    }
    portEXIT_CRITICAL(&_mux);
}

void TcpShellServer::queueRaw(const char* data, size_t len) {
    if (!data || len == 0) return;
    portENTER_CRITICAL(&_mux);
    txPushLocked(data, len);
    _txAtLineStart = (data[len - 1] == '\n');
    if (_txAtLineStart) {
        _txLogOpen = false;
    }
    portEXIT_CRITICAL(&_mux);
}

void TcpShellServer::resetSessionLocked() {
    _state = State::IDLE;
    _cmdLen = 0;
    _cmdBuf[0] = '\0';
    _pendingCmdReady = false;
    _pendingCmd[0] = '\0';
    _txHead = 0;
    _txTail = 0;
    _txAtLineStart = true;
    _txLogOpen = false;
    _lastCharWasCR = false;
    _iacState = 0;
    _sshMatchIdx = 0;
    _sshChecked = false;
    _closeRequested.store(false, std::memory_order_release);
    _inCommand.store(false, std::memory_order_release);
}

void TcpShellServer::handleRxBytes(const uint8_t* data, size_t len) {
    if (!data || len == 0) return;

    char echoBuf[64];
    size_t echoLen = 0;
    auto flushEcho = [&]() {
        if (echoLen > 0) {
            queueRaw(echoBuf, echoLen);
            echoLen = 0;
        }
    };

    for (size_t i = 0; i < len; ++i) {
        uint8_t b = data[i];

        // Minimal Telnet IAC negotiation filter (supports both Raw and Telnet PuTTY modes)
        if (_iacState == 1) {
            if (b >= 0xFB && b <= 0xFE) {
                _iacState = 2; // WILL/WONT/DO/DONT + option byte
            } else if (b == 0xFA) {
                _iacState = 3; // SB ... IAC SE
            } else {
                _iacState = 0;
            }
            continue;
        } else if (_iacState == 2) {
            _iacState = 0;
            continue;
        } else if (_iacState == 3) {
            if (b == 0xFF) _iacState = 4;
            continue;
        } else if (_iacState == 4) {
            _iacState = (b == 0xF0) ? 0 : 3;
            continue;
        } else if (b == 0xFF) {
            _iacState = 1;
            continue;
        }

        portENTER_CRITICAL(&_mux);
        State curState = _state;
        portEXIT_CRITICAL(&_mux);

        // Detect accidental SSH client connections (e.g. PuTTY set to SSH on port 23)
        if (curState == State::PENDING && !_sshChecked) {
            static constexpr char SSH_MAGIC[] = "SSH-";
            if (b == static_cast<uint8_t>(SSH_MAGIC[_sshMatchIdx])) {
                _sshMatchIdx++;
                if (_sshMatchIdx == 4) {
                    _sshChecked = true;
                    portENTER_CRITICAL(&_mux);
                    if (_state == State::PENDING) {
                        _txHead = 0;
                        _txTail = 0;
                        txPushLocked(SSH_BANNER, sizeof(SSH_BANNER) - 1);
                        txPushLocked(reinterpret_cast<const char*>(SSH_DISCONNECT_PKT), sizeof(SSH_DISCONNECT_PKT));
                        _closeRequested.store(true, std::memory_order_release);
                    }
                    portEXIT_CRITICAL(&_mux);
                    return;
                }
                continue;
            } else {
                _sshChecked = true;
            }
        }

        if (curState != State::APPROVED) continue;

        char c = static_cast<char>(b);
        // Handle Telnet CR-LF and CR-NUL sequences
        if (_lastCharWasCR && (c == '\n' || c == '\0')) {
            _lastCharWasCR = false;
            continue;
        }
        _lastCharWasCR = (c == '\r');

        if (c == '\r' || c == '\n') {
            flushEcho();
            portENTER_CRITICAL(&_mux);
            txPushLocked("\r\n", 2);
            _txAtLineStart = true;
            _txLogOpen = false;
            if (_cmdLen > 0 && !_pendingCmdReady) {
                memcpy(_pendingCmd, _cmdBuf, _cmdLen);
                _pendingCmd[_cmdLen] = '\0';
                _pendingCmdReady = true;
                _cmdLen = 0;
                _cmdBuf[0] = '\0';
            } else if (_cmdLen == 0 && !_pendingCmdReady) {
                txPushLocked(PROMPT_STR, sizeof(PROMPT_STR) - 1);
                _txAtLineStart = false;
            }
            portEXIT_CRITICAL(&_mux);
        } else if (b == '\b' || b == 127) {
            flushEcho();
            bool deleted = false;
            portENTER_CRITICAL(&_mux);
            if (_cmdLen > 0) {
                _cmdLen--;
                _cmdBuf[_cmdLen] = '\0';
                txPushLocked("\b \b", 3);
                _txAtLineStart = false;
                deleted = true;
            }
            portEXIT_CRITICAL(&_mux);
            (void)deleted;
        } else if (isprint(static_cast<unsigned char>(c))) {
            bool added = false;
            portENTER_CRITICAL(&_mux);
            if (_cmdLen < CMD_BUF_SIZE - 1) {
                _cmdBuf[_cmdLen++] = c;
                _cmdBuf[_cmdLen] = '\0';
                added = true;
            }
            portEXIT_CRITICAL(&_mux);
            if (added) {
                echoBuf[echoLen++] = c;
                if (echoLen == sizeof(echoBuf)) {
                    flushEcho();
                }
            }
        }
    }
    flushEcho();
}

void TcpShellServer::update() {
    // Fast path when idle (no mutex taken)
    portENTER_CRITICAL(&_mux);
    State st = _state;
    unsigned long connectMs = _connectTimeMs;
    bool hasTx = (_txHead != _txTail);
    bool hasCmd = _pendingCmdReady;
    portEXIT_CRITICAL(&_mux);

    if (st == State::IDLE && !hasTx && !hasCmd) {
        return;
    }

    // 1. Pending approval timeout
    if (st == State::PENDING && (millis() - connectMs >= APPROVAL_TIMEOUT_MS)) {
        portENTER_CRITICAL(&_mux);
        if (_state == State::PENDING) {
            txPushCStrLocked(MSG_TIMEOUT);
            _closeRequested.store(true, std::memory_order_release);
            hasTx = true;
        }
        portEXIT_CRITICAL(&_mux);
    }

    // 3. Execute submitted command safely on main loop()
    if (hasCmd && _cmdHandler) {
        char execBuf[CMD_BUF_SIZE];
        bool shouldExec = false;
        portENTER_CRITICAL(&_mux);
        if (_pendingCmdReady && _state == State::APPROVED) {
            memcpy(execBuf, _pendingCmd, sizeof(execBuf));
            _pendingCmdReady = false;
            shouldExec = true;
        }
        portEXIT_CRITICAL(&_mux);

        if (shouldExec) {
            _inCommand.store(true, std::memory_order_release);
            _cmdHandler->processSerialCommand(execBuf);
            _inCommand.store(false, std::memory_order_release);

            portENTER_CRITICAL(&_mux);
            if (_state == State::APPROVED) {
                if (!_txAtLineStart) {
                    txPushLocked("\r\n", 2);
                }
                txPushLocked(PROMPT_STR, sizeof(PROMPT_STR) - 1);
                if (_cmdLen > 0) {
                    txPushLocked(_cmdBuf, _cmdLen);
                }
                _txAtLineStart = false;
                hasTx = true;
            }
            portEXIT_CRITICAL(&_mux);
        }
    }

    // 4. Drain TX ring buffer & handle pending close under recursive mutex
    bool wantClose = _closeRequested.load(std::memory_order_acquire);
    if (!hasTx && !wantClose) return;

    if (!_clientMutex || xSemaphoreTakeRecursive(_clientMutex, 0) != pdTRUE) {
        return;
    }

    if (_client && _client->connected()) {
        size_t space = _client->space();
        if (space > 0) {
            char outChunk[256];
            size_t toSend = 0;
            size_t limit = (space < sizeof(outChunk)) ? space : sizeof(outChunk);
            portENTER_CRITICAL(&_mux);
            while (_txTail != _txHead && toSend < limit) {
                outChunk[toSend++] = _txBuf[_txTail];
                _txTail = (_txTail + 1) % TX_BUF_SIZE;
            }
            portEXIT_CRITICAL(&_mux);

            if (toSend > 0) {
                _client->add(outChunk, toSend);
                _client->send();
            }
        }
    }

    bool txEmpty = false;
    portENTER_CRITICAL(&_mux);
    txEmpty = (_txHead == _txTail);
    portEXIT_CRITICAL(&_mux);

    if (_client && _closeRequested.load(std::memory_order_acquire) && (txEmpty || !_client->connected())) {
        _closeRequested.store(false, std::memory_order_release);
        AsyncClient* closing = _client;
        // Close may invoke onDisconnect synchronously (safe with recursive mutex);
        // do not touch `closing` afterward.
        closing->close();
    }

    xSemaphoreGiveRecursive(_clientMutex);
}

void TcpShellServer::onNewClient(void* arg, AsyncClient* client) {
    TcpShellServer* self = static_cast<TcpShellServer*>(arg);
    if (!self || !client) return;

    if (!self->_clientMutex || xSemaphoreTakeRecursive(self->_clientMutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        client->onDisconnect(&TcpShellServer::onBusyDisconnect, nullptr);
        client->close();
        return;
    }

    if (self->_client != nullptr) {
        client->onDisconnect(&TcpShellServer::onBusyDisconnect, nullptr);
        client->add(MSG_BUSY, sizeof(MSG_BUSY) - 1);
        client->send();
        client->close();
        xSemaphoreGiveRecursive(self->_clientMutex);
        return;
    }

    IPAddress rip = client->remoteIP();
    portENTER_CRITICAL(&self->_mux);
    self->resetSessionLocked();
    self->_client = client;
    self->_clientIp[0] = rip[0];
    self->_clientIp[1] = rip[1];
    self->_clientIp[2] = rip[2];
    self->_clientIp[3] = rip[3];
    self->_state = State::PENDING;
    self->_connectTimeMs = millis();
    self->txPushCStrLocked(MSG_WAIT);
    portEXIT_CRITICAL(&self->_mux);

    client->onData(&TcpShellServer::onClientData, self);
    client->onDisconnect(&TcpShellServer::onClientDisconnect, self);
    client->onError(&TcpShellServer::onClientError, self);
    client->setAckTimeout(5000);
    client->setNoDelay(true);
    client->setKeepAlive(10000, 3);

    xSemaphoreGiveRecursive(self->_clientMutex);
}

void TcpShellServer::onBusyDisconnect(void* /*arg*/, AsyncClient* client) {
    delete client;
}

void TcpShellServer::onClientData(void* arg, AsyncClient* /*client*/, void* data, size_t len) {
    TcpShellServer* self = static_cast<TcpShellServer*>(arg);
    if (!self || !data || len == 0) return;
    self->handleRxBytes(static_cast<const uint8_t*>(data), len);
}

void TcpShellServer::onClientDisconnect(void* arg, AsyncClient* client) {
    TcpShellServer* self = static_cast<TcpShellServer*>(arg);
    if (self && self->_clientMutex && xSemaphoreTakeRecursive(self->_clientMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        if (self->_client == client) {
            self->_client = nullptr;
            portENTER_CRITICAL(&self->_mux);
            self->resetSessionLocked();
            portEXIT_CRITICAL(&self->_mux);
        }
        xSemaphoreGiveRecursive(self->_clientMutex);
    } else if (self) {
        portENTER_CRITICAL(&self->_mux);
        if (self->_client == client) {
            self->_client = nullptr;
            self->resetSessionLocked();
        }
        portEXIT_CRITICAL(&self->_mux);
    }
    delete client;
}

void TcpShellServer::onClientError(void* /*arg*/, AsyncClient* client, int8_t /*error*/) {
    if (client) {
        client->close();
    }
}

void TcpShellServer::onForwarderOutput(void* ctx, const uint8_t* buffer, size_t size) {
    TcpShellServer* self = static_cast<TcpShellServer*>(ctx);
    if (self) {
        self->queueOutput(buffer, size);
    }
}
