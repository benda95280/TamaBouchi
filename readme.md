![TamaBouchi Banner](TamaBanner.jpg)

# TamaBouchi

A Tamagotchi-like virtual pet game for **ESP32** microcontrollers with a monochrome **SSD1306 128×64 OLED** display, built on an **ESP-IDF 5.x + Arduino hybrid** stack (`pioarduino`, C++20).

## Quick Start

### Prerequisites

1. **PlatformIO** ([VS Code extension](https://platformio.org/install/ide?install=vscode) recommended, or PlatformIO Core CLI).
2. **Hardware**
   - **MCU**: ESP32 WROOM (`upesy_wroom`, ESP32-D0WD-V3, 4 MB Flash)
   - **Display**: SSD1306 128×64 OLED (I2C, 1 MHz)
   - **Buttons** *(optional — virtual buttons are available in the Web Viewer)*: Up, Down, and OK/Wake

### Pin Assignments

| Function | GPIO | Notes |
| --- | --- | --- |
| I2C SDA | `5` | SSD1306 OLED display |
| I2C SCL | `4` | SSD1306 OLED display |
| Button OK / Wake | `0` | BOOT button — also used as Deep Sleep wake source |
| Button Up | `34` | Optional (input-only pin) |
| Button Down | `35` | Optional (input-only pin) |

### Build, Check, Upload & Monitor

```bash
# Build firmware (strict warnings enabled for src/ via build_src_flags)
pio run

# Run static analysis on src/ (optional, slower)
pio check -f "+<src/*>" --skip-packages

# Run unit tests (requires connected ESP32 hardware)
pio test

# Upload firmware
pio run --target upload

# Open serial monitor (matches monitor_speed = 460800 in platformio.ini)
pio device monitor
```

> **Note on PlatformIO environment name:** `platformio.ini` currently defines `[env:esp32s3box]` for compatibility, even though the target board is `upesy_wroom` (classic ESP32).

### First Boot

1. Upload the firmware to the ESP32.
2. Select a language during the Prequel sequence.
3. Follow the on-screen prompts to raise your virtual pet.
4. Interact using physical buttons, the Web Viewer virtual buttons, WebSerial, or the TCP shell.

## Key Features

- **EDGE Engine & Scenes**: Scene-based architecture powered by [ESP32-Game-Engine](https://github.com/benda95280/ESP32-Game-Engine) — prequel sequence, main scene with procedural background & dynamic weather effects, stats, action/play menus, sleeping scene, FlappyTuck mini-game, effects test, and a 29-page micro-benchmark suite (`SceneBenchmark`).
- **Display & Live Streaming**: U8g2 renderer with custom `FastDraw` framebuffer helpers and `U8g2WebStreamer` ([ScreenStreamer](https://github.com/benda95280/ScreenStreamer)) streaming the OLED live over WebSocket at `/screenviewer`.
- **Web Interface & OTA**: Built-in `AsyncWebServer` dashboard with system stats, time-of-day controls, WebSerial console, and OTA firmware updates (`/update`). OTA supports HTTP Basic Auth (user: `admin`, password configured via `OTA_PASSWORD` in `src/Main.cpp`).
- **TCP Shell (`TcpShellServer`)**: Single-client raw TCP/Telnet shell on **port 23** with zero extra FreeRTOS tasks or idle heap buffers. Incoming connections require approval from the web dashboard banner (`/tcp_status`, `/tcp_action`, 30 s timeout).
- **Persistence & Power**: Packed NVS `SaveBlob` (version 2) created via `SaveBlob::createClean()`, inactivity auto-sleep (`2 min`), and deep sleep wake on `GPIO 0`.

## Project Structure

```text
TamaBouchi/
├── src/
│   ├── Main.cpp                 # Entry point, setup(), main loop, pins & network init
│   ├── Character/               # Character manager and graphics
│   ├── DialogBox/               # Static-buffer formatted dialog box (std::string_view)
│   ├── Helper/                  # AssetDrawer, FastDraw, TrigUtils, CircleLUT, generated assets
│   ├── Scenes/                  # BaseGameScene, Prequel, Main (+Weather), Games, Benchmark, etc.
│   ├── System/                  # TcpShellServer, HeapMonitor, DeepSleepController, SystemCleanup
│   ├── Transitions/             # PageFlipTransition
│   ├── SerialCommandHandler.*   # Console command dispatcher (UART, WebSerial, TCP shell)
│   ├── SerialForwarder.*        # Multi-sink log forwarder (UART / WebSerial / TCP shell)
│   └── WiFiManager.*            # Wi-Fi lifecycle, retry backoff, OTA server & auth
├── include/                     # FastNoiseLite, SimpleButton, DialogKeys
├── test/                        # Hardware unit tests (test_memory.cpp)
├── web/                         # Web dashboard HTML sources & Build-WebAssets.js bundler
├── Images/                      # Sprites, CSV manifest, Build-Assets.ps1, demo images
├── platformio.ini               # pioarduino hybrid config, libs & strict build_src_flags
├── sdkconfig.defaults           # ESP-IDF defaults (WDT, selective Arduino, Wi-Fi memory tuning)
├── min_spiffs.csv               # Partition table
├── CMakeLists.txt               # ESP-IDF CMake config
└── DEBUG_README.md              # Debug flag documentation
```

## Asset Pipelines

Generated C++ headers/sources are already committed, so neither PowerShell nor Node.js is required just to build the firmware.

### Sprites (`Images/Assets/Build-Assets.ps1`)
Reads `Images/Assets/Assets.csv`, converts sprites into `2BPP`, `RLE_2BPP`, or `RLE_VCOL8` (8 px vertical-page column RLE matching SSD1306 R2 bit order), picks the smallest format per asset, and outputs `src/Helper/GeneratedAssets.h` and `src/Helper/GeneratedAssets.cpp`.

*Requires ImageMagick (`convert.exe`) in `PATH`.*

```powershell
.\Images\Assets\Build-Assets.ps1
```

### Web Assets (`web/Build-WebAssets.js`)
Minifies and gzip-compresses (`html-minifier-terser` + `@gfx/zopfli`) the HTML pages in `web/` into `src/Helper/GeneratedWebAssets.h`.

```bash
cd web
npm install
npm run build
```

## Configuration

### Wi-Fi & OTA

Default credentials are defined in `src/Main.cpp` (lines 97–99):

```cpp
const char *WIFI_SSID = "testSSID";
const char *WIFI_PASSWORD = "testPW";
const char *OTA_PASSWORD = ""; // HTTP user: "admin". Empty string or nullptr disables auth.
```

You can also update and persist Wi-Fi credentials at runtime in NVS using the console commands `set_wifi_ssid`, `set_wifi_pwd`, and `save_wifi`.

### Display & Timing Constants

- **Display dimensions**: `SCREEN_WIDTH` (`128`), `SCREEN_HEIGHT` (`64`), `SCREEN_BUFFER_SIZE` (`1024`) in `src/GlobalMappings.h`.
- **Main loop tick**: `TICK_SPEED = 30` Hz in `src/Main.cpp` (line 144).
- **Inactivity sleep timeout**: `INACTIVITY_TIMEOUT_MILLIS = 2 * ONE_MINUTE_MILLIS` in `src/Main.cpp` (line 150).

## Console Commands & Debugging

The same command handler is available over UART (`460800` baud), WebSerial, and the TCP shell (port `23`, after approval in the web UI). Run `help` to list all registered commands.

Common commands:

| Command | Description |
| --- | --- |
| `help` | List all available commands |
| `get_stats` | Print current pet/game statistics |
| `get_system_info` | Print firmware & system information |
| `get_weather` / `set_weather` | Inspect or change weather |
| `heap_diag` | Print heap and fragmentation diagnostics |
| `list_scenes` / `set_scene` | List or switch active scene |
| `debug_status` / `debug_enable` / `debug_disable` | Manage runtime debug flags |
| `force_sleep` | Enter deep sleep immediately |
| `reset` | Reset saved state (`tama`, `settings`, or `all`) |
| `reboot` | Restart the ESP32 |
| `set_wifi_ssid` / `set_wifi_pwd` / `save_wifi` | Configure and save Wi-Fi credentials to NVS |

See [DEBUG_README.md](DEBUG_README.md) for details on the feature-based debug flag system.

## Troubleshooting

- **`undefined reference to app_main`**: Verify `CMakeLists.txt` and `CONFIG_AUTOSTART_ARDUINO=y` in `sdkconfig.defaults`.
- **`Failed to connect to ESP32`**: Hold the `BOOT` button (`GPIO 0`) during upload, verify you are using a data USB cable, and check the serial port.
- **`Failed to write to target`**: Lower `upload_speed` in `platformio.ini` (e.g. `460800`).
- **Display shows nothing / garbage**: Check I2C wiring (`SDA=5`, `SCL=4`) and OLED address (`0x3C` / `0x3D`).
- **Low heap / allocation failure**: Monitor with `heap_diag` and keep `-DDEBUG_ENABLED=1` in `platformio.ini` while investigating.

## Contributing

1. Create a feature branch from `main`.
2. Ensure `pio run` builds cleanly (monitor strict `build_src_flags` warnings, especially `-Wdouble-promotion` and `-Wformat=2`).
3. Verify memory usage, sleep/wake cycles, and relevant scenes on hardware.
4. Open a pull request with a clear description of the changes.

## Resources

- [PlatformIO Documentation](https://docs.platformio.org/)
- [ESP32 Datasheet](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf)
- [SSD1306 Datasheet](https://cdn-shop.adafruit.com/datasheets/SSD1306.pdf)
- [U8g2](https://github.com/olikraus/u8g2) · [EDGE Engine](https://github.com/benda95280/ESP32-Game-Engine) · [ScreenStreamer](https://github.com/benda95280/ScreenStreamer) · [GEM](https://github.com/benda95280/GEM) · [MycilaWebSerial](https://github.com/benda95280/MycilaWebSerial)

## License

Licensed under the [GNU General Public License v3.0](LICENSE).
