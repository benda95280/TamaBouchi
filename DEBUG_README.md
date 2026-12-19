# TamaBouchi Debug System

This document describes the bitmask-based debug logging system implemented in `src/DebugUtils.h` / `src/DebugUtils.cpp`.

## Overview

Debug output is controlled at runtime by a `uint32_t debugFlags` bitmask keyed on the `DebugFeature` enum. This lets you enable or disable logs per subsystem over UART, WebSerial, or the TCP shell without recompiling.

## Build Flag

Debug output macros/paths are controlled via `platformio.ini`:

```ini
build_flags =
    -DDEBUG_ENABLED=1
    -D CORE_DEBUG_LEVEL=1
```

## Debug Features (`enum class DebugFeature`)

| Feature | Description |
| --- | --- |
| `MASTER` | Master switch to enable/disable all feature debug output |
| `ANIMATOR` | Animation debugging |
| `GAME_STATS` | Game statistics & persistence debugging |
| `DIALOG_BOX` | Dialog box debugging |
| `PATH_GENERATOR` | Path generation debugging |
| `CHARACTER_MANAGER` | Character management debugging |
| `SCENES` | Scene lifecycle & transitions |
| `WIFI_MANAGER` | Wi-Fi connection, backoff & OTA |
| `SLEEP_CONTROLLER` | Inactivity & sleep controller |
| `HARDWARE_INPUT` | Hardware button polling |
| `SYSTEM` | System-level diagnostics & benchmarks |
| `EFFECTS_MANAGER` | Visual screen effects |
| `WEATHER` | Weather manager & effects |
| `PARTICLE_SYSTEM` | Particle system |
| `TASK` | Background task diagnostics |
| `DEEP_SLEEP` | Deep sleep entry & wake handling |
| `U8G2_WEBSTREAM` | Live WebSocket OLED streaming |
| `EDGE` | EDGE game engine logs |

`CRITICAL_DEBUG_FLAGS` groups `MASTER`, `SYSTEM`, and `WIFI_MANAGER`.

## Debug API (`src/DebugUtils.h`)

- `bool isDebugEnabled(DebugFeature feature)` — inline bitmask check (requires `MASTER` bit set).
- `void debugPrint(DebugFeature feature, std::string_view message)` *(plus null-safe `const char*` overload)*
- `void debugPrintf(DebugFeature feature, const char* format, ...)`
- `void debugPrint_P(DebugFeature feature, const char* pgmMessage)`
- `void debugPrintf_P(DebugFeature feature, const char* pgmFormat, ...)`
- `bool setDebugFlag(std::string_view feature, bool value)` *(plus null-safe `const char*` overload)*
- `void printDebugConfig(Print& p)` — prints current flag configuration to any `Print` output.
- `void logSystemError(const char* severity, DebugFeature feature, const char* message, const char* file, int line)` — unconditional error logging to WebSerial and hardware serial.

### Example

```cpp
if (isDebugEnabled(DebugFeature::ANIMATOR)) {
    // Perform debug-only work
}

debugPrint_P(DebugFeature::SYSTEM, PSTR("Initializing WiFiManager..."));
debugPrintf(DebugFeature::SCENES, "Scene change requested: %s\r\n", sceneName);
```

## Console Commands

Available over UART (`460800` baud), WebSerial, and the TCP shell (port `23`):

| Command | Description |
| --- | --- |
| `debug_status` | Show current debug flag configuration |
| `debug_enable <feature>` | Enable logging for a specific `DebugFeature` |
| `debug_disable <feature>` | Disable logging for a specific `DebugFeature` |
| `debug_enable_all` | Enable all debug features |
| `debug_disable_all` | Disable all debug features (turns `MASTER` off) |

## Implementation Files

- `src/DebugUtils.h` — `DebugFeature` enum, `CRITICAL_DEBUG_FLAGS`, inline check, API declarations
- `src/DebugUtils.cpp` — formatting, routing, and flag management
- `src/Main.cpp` — runtime initialization
- `src/SerialCommandHandler.cpp` — console command handlers (`debug_*`)
