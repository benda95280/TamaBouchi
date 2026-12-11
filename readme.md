# TamaBouchi - ESP32 Tamagotchi Game

A modern Tamagotchi-like game for ESP32 microcontrollers using monochrome OLED displays.

## Quick Start

### Prerequisites

1. **PlatformIO IDE** (VS Code extension recommended)
   - Install from: https://platformio.org/install/ide?install=vscode
   
2. **ESP32-S3 Development Board**
   - Recommended: ESP32-S3-DevKitC or similar
   - Display: SSD1306 128x64 OLED (I2C)

3. **Hardware Connections**
   ```
   OLED Display:
   - SDA → GPIO 5
   - SCL → GPIO 4
   - VCC → 3.3V
   - GND → GND
   
   Buttons (optional):
   - Up → GPIO 34
   - Down → GPIO 35
   - Wake button → GPIO 0 (BOOT button)
   ```

### Build, Test & Upload

```bash
# Build the project
pio run

# Run unit tests (requires connected hardware)
pio test

# Upload to device
pio run --target upload

# Monitor serial output
pio device monitor
```

### CI Validation

This project uses GitHub Actions for continuous integration:
- **Build validation**: Automatically builds on push/PR to main/master
- **Test execution**: Runs hardware tests on connected devices
- **Workflow file**: `.github/workflows/ci.yml`

To run CI locally:
```bash
# Build only
pio run

# Run tests (requires hardware)
pio test
```

**Note**: Tests require the physical ESP32 hardware to be connected. The CI workflow handles this automatically on GitHub Actions runners.

### First Boot

1. Upload firmware to ESP32-S3
2. Device will boot and show language selection (Prequel sequence)
3. Follow the on-screen prompts to set up your virtual pet
4. Use buttons or WebSerial interface to interact

## Development Environment Setup

### Option 1: VS Code + PlatformIO (Recommended)

1. Install VS Code
2. Install PlatformIO IDE extension
3. Clone this repository
4. Open folder in VS Code
5. PlatformIO will automatically install dependencies

### Option 2: Command Line

```bash
# Install PlatformIO Core
pip install platformio

# Build project
pio run

# Upload firmware
pio run --target upload

# Clean build
pio run --target clean
```

### Project Structure

```
TestGame/
├── src/                    # Main source code
│   ├── Main.cpp           # Entry point and main loop
│   ├── Scenes/            # Game scenes (menus, games, etc.)
│   ├── Character/         # Character system and graphics
│   ├── Helper/            # Utility functions and managers
│   ├── System/            # System-level components
│   └── DialogBox/         # Dialog system
├── include/               # Header files
├── lib/                   # Local libraries
├── web/                   # Web interface files
├── Images/                # Documentation images and assets
├── platformio.ini         # PlatformIO configuration
└── CMakeLists.txt         # ESP-IDF CMake configuration
```

## Key Components

### EDGE Engine
The game uses EDGE (ESP32 Display Game Engine) for scene management and rendering. Scenes are located in `src/Scenes/`.

### Display System
- **U8g2**: Monochrome display library
- **WebStreamer**: Real-time screen streaming via WebSocket
- **Renderer**: Custom U8G2 renderer wrapper

### WiFi Features
- **OTA Updates**: Over-the-air firmware updates
- **WebSerial**: Browser-based serial communication
- **Screen Viewer**: Real-time display streaming

### Game Features
- Virtual pet with mood, hunger, energy stats
- Mini-games (FlappyTuck)
- Prequel storyline
- Deep sleep with wake-on-button

## Configuration

### WiFi Settings
Edit `src/Main.cpp` lines 103-104:
```cpp
const char *WIFI_SSID = "your_SSID";
const char *WIFI_PASSWORD = "your_PASSWORD";
```

### Display Configuration
Edit `src/GlobalMappings.h` for display constants:
- `SCREEN_WIDTH`: 128 pixels
- `SCREEN_HEIGHT`: 64 pixels
- `SCREEN_BUFFER_SIZE`: 1024 bytes

### Game Settings
- `TICK_SPEED`: 30 Hz (line 124 in Main.cpp)
- `INACTIVITY_TIMEOUT_MILLIS`: 2 minutes (line 131)

## Debugging

### Serial Monitor
```bash
pio device monitor --baud 921600
```

### WebSerial Interface
1. Connect to device WiFi or use serial connection
2. Open browser to device IP
3. Use WebSerial console for commands

### Common Commands
- `help`: Show available commands
- `stats`: Display game statistics
- `reset`: Reset game data
- `sleep`: Enter deep sleep

### Debug Features
Enable debug output in `platformio.ini`:
```ini
build_flags =
    -DDEBUG_ENABLED=1
    -DCORE_DEBUG_LEVEL=1
```

## Hardware Requirements

### Minimum Setup
- ESP32-S3 development board
- SSD1306 128x64 OLED display
- 3 buttons (optional, can use WebSerial)

### Recommended Setup
- ESP32-S3-DevKitC-1 N8R8
- SSD1306 OLED display
- 3 tactile buttons
- Breadboard and jumper wires

### Pin Assignments
| Function | GPIO | Notes |
|----------|------|-------|
| I2C SDA | 5 | OLED display |
| I2C SCL | 4 | OLED display |
| Button Up | 34 | Optional |
| Button Down | 35 | Optional |
| Wake Button | 0 | BOOT button |

## Troubleshooting

### Build Errors

**Problem**: `fatal error: Arduino.h: No such file`
- **Solution**: Ensure PlatformIO is configured for Arduino framework

**Problem**: `undefined reference to app_main`
- **Solution**: Check CMakeLists.txt includes proper ESP-IDF setup

### Upload Issues

**Problem**: `Failed to connect to ESP32`
- **Solution**: 
  1. Hold BOOT button while uploading
  2. Check USB cable (data cable, not charge-only)
  3. Verify correct COM port in PlatformIO

**Problem**: `A fatal error occurred: Failed to write to target`
- **Solution**: Reduce upload speed in platformio.ini:
  ```ini
  upload_speed = 460800
  ```

### Display Issues

**Problem**: Display shows garbage or nothing
- **Solution**:
  1. Check I2C connections (SDA, SCL)
  2. Verify I2C address (usually 0x3C or 0x3D)
  3. Try different I2C frequency in code

### Memory Issues

**Problem**: `panic: malloc failed`
- **Solution**:
  1. Check heap usage in serial monitor
  2. Reduce buffer sizes if needed
  3. Enable memory debugging: `-DDEBUG_ENABLED=1`

## Contributing

### Code Style
- Follow existing code patterns
- Use descriptive variable names
- Add comments for complex logic
- Keep functions focused and small

### Testing Changes
1. Build and test on hardware
2. Verify memory usage doesn't increase significantly
3. Test deep sleep/wake cycles
4. Check OTA update functionality

### Pull Request Process
1. Create feature branch from `main`
2. Make changes and test thoroughly
3. Update documentation if needed
4. Submit PR with clear description

## Resources

### Documentation
- [PlatformIO Documentation](https://docs.platformio.org/)
- [ESP32 Arduino Core](https://docs.espressif.com/projects/arduino-esp32/)
- [U8g2 Library](https://github.com/olikraus/u8g2)
- [EDGE Engine](https://github.com/benda95280/ESP32-Game-Engine)

### Community
- ESP32 Arduino Community
- PlatformIO Forums
- GitHub Issues

### Hardware References
- [ESP32-S3 Datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf)
- [SSD1306 OLED Datasheet](https://cdn-shop.adafruit.com/datasheets/SSD1306.pdf)

## License

This project is open source.

## Support

For issues and questions:
1. Check this README
2. Search existing GitHub issues
3. Create new issue with detailed description
4. Include serial output and hardware setup details

---

**Last Updated**: 2026-07-14
**Version**: 1.0
**Maintainer**: BendaBuilders Team