// Persistent settings in the emulated EEPROM (flash/NVS backed)
#pragma once
#include "types.h"

struct Settings {
    uint32_t   magic;
    uint8_t    version;
    uint8_t    calValid;
    AxisCal    cal[AXIS_COUNT];
    char       boundMac[18];   // "aa:bb:cc:dd:ee:ff" or empty
    uint8_t    boundAddrType;
    GadgetType boundType;
    uint8_t    crc;
};

extern Settings g_settings;

void storageLoad();
void storageSave();
