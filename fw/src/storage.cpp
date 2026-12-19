#include "storage.h"
#include <Arduino.h>
#include <EEPROM.h>

static const uint32_t SETTINGS_MAGIC   = 0x524E3145;  // "RN1E"
static const uint8_t  SETTINGS_VERSION = 1;

Settings g_settings;

static uint8_t crc8(const uint8_t* d, size_t n)
{
    uint8_t c = 0;
    while (n--) {
        c ^= *d++;
        for (int i = 0; i < 8; i++)
            c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

static void setDefaults()
{
    memset(&g_settings, 0, sizeof(g_settings));
    g_settings.magic = SETTINGS_MAGIC;
    g_settings.version = SETTINGS_VERSION;
    for (auto& c : g_settings.cal)
        c = { 300, 2048, 3800 };
    g_settings.boundType = GadgetType::None;
}

void storageLoad()
{
    EEPROM.begin(sizeof(Settings));
    EEPROM.get(0, g_settings);
    bool ok = g_settings.magic == SETTINGS_MAGIC && g_settings.version == SETTINGS_VERSION &&
              g_settings.crc == crc8((const uint8_t*)&g_settings, offsetof(Settings, crc));
    if (!ok) {
        DBG.println("Settings invalid, using defaults");
        setDefaults();
    }
    g_settings.boundMac[sizeof(g_settings.boundMac) - 1] = 0;
}

void storageSave()
{
    g_settings.magic = SETTINGS_MAGIC;
    g_settings.version = SETTINGS_VERSION;
    g_settings.crc = crc8((const uint8_t*)&g_settings, offsetof(Settings, crc));
    EEPROM.put(0, g_settings);
    EEPROM.commit();
}
