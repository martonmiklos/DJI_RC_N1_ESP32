#pragma once
#include <stdint.h>
#include "config.h"

enum class RcMode : uint8_t { Unknown = 0, Cine, Normal, Sport };

enum ButtonId : uint8_t { BTN_FN = 0, BTN_CAM, BTN_SHOOT, BTN_LAND, BTN_PWR, BTN_COUNT };

enum class GadgetType : uint8_t { None = 0, Bburago, Brandbase, LegoHub };

// Snapshot of the processed user inputs, shared between tasks
struct Controls {
    float    axis[AXIS_COUNT];  // -1.0 .. +1.0 after calibration (AD0..AD3, zoom)
    uint32_t buttons;           // bit n = ButtonId n, bit 5..7 = mode cine/normal/sport
    bool     lamp;              // toggled with the camera change button
    bool     turbo;             // forward throttle above TURBO_THRESHOLD
};

struct AxisCal {
    uint16_t min, center, max;
};

const char* modeName(RcMode m);
const char* gadgetName(GadgetType t);
