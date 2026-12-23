// USB HID and BLE HID game controller front ends
#pragma once
#include "types.h"

// Button bits of the gamepad reports
//  1 FN, 2 camera change, 3 shoot, 4 landing, 5 power, 6 cine, 7 normal, 8 sport
#define PAD_BUTTON_COUNT 8

// Axes (USB and BLE, in Linux joystick order):
//  0 X = -AD0, 1 Y = AD1, 2 Z = -AD3, 3 Rx = AD2, 4 Ry = zoom
//  (measured on the board: left and up are negative)
// jstest-gtk draws 0/1 and 2/3 as sticks and 4 as a throttle.
struct PadAxes { float x, y, z, rx, ry; };
inline PadAxes padAxes(const Controls& c)
{
    return { -c.axis[0], c.axis[1], -c.axis[3], -c.axis[2], -c.axis[4] };
}

void usbGamepadBegin();
void usbGamepadUpdate(const Controls& c);

void bleGamepadStart();
void bleGamepadStop();
void bleGamepadUpdate(const Controls& c, uint8_t batteryPct);
bool bleGamepadConnected();
