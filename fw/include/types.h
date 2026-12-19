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

    // Car controls. Measured on the board: AD1 is the left stick vertical (up is
    // negative), AD3 the right stick horizontal (left is positive).
    float throttle() const { return -axis[1]; }   // + = forward
    float steering() const { return -axis[3]; }   // + = right

    // Tank controls: both sticks vertical (AD1, AD2), up is negative on both.
    float leftTrack() const  { return -axis[1]; }  // + = forward
    float rightTrack() const { return -axis[2]; }  // + = forward
};

struct AxisCal {
    uint16_t min, center, max;
};

const char* modeName(RcMode m);
const char* gadgetName(GadgetType t);
