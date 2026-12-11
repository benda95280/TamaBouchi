#ifndef GLOBAL_MAPPINGS_H
#define GLOBAL_MAPPINGS_H

#include "driver/gpio.h" // Include gpio_num_t definition
#include <U8g2lib.h>     // For font declarations

// Declare virtual button GPIO numbers as extern constants
extern const gpio_num_t VIRTUAL_BTN_OK;
extern const gpio_num_t VIRTUAL_BTN_LEFT;
extern const gpio_num_t VIRTUAL_BTN_RIGHT;

// Declare the physical button pins
extern const gpio_num_t PHYSICAL_UP_BUTTON_PIN;
extern const gpio_num_t PHYSICAL_DOWN_BUTTON_PIN;

// Declare the WAKEUP_BUTTON_PIN as extern const
extern const gpio_num_t WAKEUP_BUTTON_PIN;

// Screen dimensions
#ifndef SCREEN_WIDTH
#define SCREEN_WIDTH 128
#endif
#ifndef SCREEN_HEIGHT
#define SCREEN_HEIGHT 64
#endif

#define SCREEN_BUFFER_SIZE ((SCREEN_WIDTH * SCREEN_HEIGHT) / 8)

// UI Layout Constants
constexpr int MENU_PADDING_X = 5;
constexpr int MENU_TOP_OFFSET = 10;
constexpr int MENU_ITEM_HEIGHT = 10;
constexpr int MENU_WIDTH = 86;

// Dialog Box Constants
constexpr int DIALOG_ARROW_HEIGHT = 5;
constexpr int DIALOG_ARROW_BASE_WIDTH_DIVISOR = 2;
constexpr int DIALOG_ARROW_VERTICAL_MARGIN = 2;

// Trig Constants
constexpr int TRIG_LUT_SIZE = 256;

// Float constants for FPU optimization
constexpr float PI_F = 3.14159265f;
constexpr float TWO_PI_F = 6.28318531f;
constexpr float HALF_PI_F = 1.57079632f;
constexpr float PAGE_FLIP_PERSPECTIVE_Z = 140.0f;

// System Timing Constants
constexpr unsigned long AUTO_SAVE_INTERVAL_MS = 300000UL; // 5 minutes

// Consolidated Fonts (using _tr variants to save flash)
#define FONT_SMALL  u8g2_font_4x6_tr
#define FONT_MEDIUM u8g2_font_5x7_tr
#define FONT_LARGE  u8g2_font_9x15_tr

void updateLastActivityTime(); // Declaration

#include <algorithm> // Required for std::min / std::max

// --- Game Balance & Progression Rates ---
namespace GameRates {
    // Sleep State Modifiers
    constexpr int SLEEP_FATIGUE_RECOVERY_PER_MIN = 2;
    constexpr int SLEEP_HUNGER_INCREASE_INTERVAL_MIN = 4;   // +1 hunger per 4 mins
    constexpr int SLEEP_DIRTY_INCREASE_INTERVAL_MIN = 10;   // +1 dirty per 10 mins
    constexpr int SLEEP_HEALTH_RECOVERY_INTERVAL_MIN = 10;  // +1 health per 10 mins
    constexpr int SLEEP_HAPPY_RECOVERY_INTERVAL_MIN = 15;   // +1 happy per 15 mins
    constexpr int SLEEP_POOP_CHANCE_PER_MIN_OUT_OF_1000 = 1;

    // Awake State Modifiers
    constexpr int AWAKE_FATIGUE_INCREASE_PER_MIN = 1;
    constexpr int AWAKE_HUNGER_INCREASE_PER_MIN = 1;
    constexpr int AWAKE_BASE_POOP_CHANCE_PER_MIN_OUT_OF_1000 = 2;
}

// --- Global Math Helpers ---
namespace GameMath {
    // Safely adds/subtracts an amount to a stat while clamping it between 0 and max_val
    inline uint8_t applyStatDelta(uint8_t current, int delta, uint8_t max_val = 100) {
        return static_cast<uint8_t>(std::max(0, std::min((int)max_val, (int)current + delta)));
    }
}

#endif // GLOBAL_MAPPINGS_H
