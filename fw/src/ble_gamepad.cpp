// BLE HID-over-GATT game controller (Cine mode)
#include "gamepad.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

static const uint8_t REPORT_ID = 1;

static uint8_t REPORT_MAP[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x05,        // Usage (Game Pad)
    0xA1, 0x01,        // Collection (Application)
    0x85, REPORT_ID,   //   Report ID
    0x05, 0x09,        //   Usage Page (Button)
    0x19, 0x01,        //   Usage Minimum (1)
    0x29, PAD_BUTTON_COUNT,
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, PAD_BUTTON_COUNT,
    0x81, 0x02,        //   Input (Data, Var, Abs)
    0x05, 0x01,        //   Usage Page (Generic Desktop)
    0x09, 0x30,        //   Usage (X)
    0x09, 0x31,        //   Usage (Y)
    0x09, 0x32,        //   Usage (Z)
    0x09, 0x33,        //   Usage (Rx)
    0x09, 0x34,        //   Usage (Ry)
    0x16, 0x01, 0x80,  //   Logical Minimum (-32767)
    0x26, 0xFF, 0x7F,  //   Logical Maximum (32767)
    0x75, 0x10,        //   Report Size (16)
    0x95, 0x05,        //   Report Count (5)
    0x81, 0x02,        //   Input (Data, Var, Abs)
    0xC0               // End Collection
};

struct __attribute__((packed)) PadReport {
    uint8_t buttons;
    int16_t x, y, z, rx, ry;
};
static_assert(PAD_BUTTON_COUNT == 8, "PadReport assumes 8 buttons");

static NimBLEServer*         s_server = nullptr;
static NimBLEHIDDevice*      s_hid = nullptr;
static NimBLECharacteristic* s_input = nullptr;
static volatile bool         s_connected = false;
static PadReport             s_last;
static uint32_t              s_lastSend = 0;
static uint8_t               s_lastBattery = 0xFF;

class PadServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* server, NimBLEConnInfo& info) override
    {
        DBG.printf("BLE gamepad: connected %s\n", info.getAddress().toString().c_str());
        s_connected = true;
    }
    void onDisconnect(NimBLEServer* server, NimBLEConnInfo& info, int reason) override
    {
        DBG.printf("BLE gamepad: disconnected (%d)\n", reason);
        s_connected = false;
        NimBLEDevice::startAdvertising();
    }
};
static PadServerCallbacks s_cb;

void bleGamepadStart()
{
    if (s_server) return;
    NimBLEDevice::init(FW_DEVICE_NAME " Gamepad");
    NimBLEDevice::setSecurityAuth(true, false, true);       // bonding, no MITM, SC
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    s_server = NimBLEDevice::createServer();
    s_server->setCallbacks(&s_cb, false);
    s_server->advertiseOnDisconnect(true);

    s_hid = new NimBLEHIDDevice(s_server);
    s_hid->setManufacturer("DIY");
    s_hid->setPnp(0x02, 0xE502, 0xA111, 0x0100);
    s_hid->setHidInfo(0x00, 0x01);
    s_hid->setReportMap(REPORT_MAP, sizeof(REPORT_MAP));
    s_input = s_hid->getInputReport(REPORT_ID);
    s_hid->setBatteryLevel(100);
    s_server->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(0x03C4);   // HID gamepad
    adv->addServiceUUID(s_hid->getHidService()->getUUID());
    // Must precede setName(): the name only fits in the scan response, the
    // advertising packet has no room left for it and it would be dropped.
    adv->enableScanResponse(true);
    if (!adv->setName(FW_DEVICE_NAME " Gamepad"))
        DBG.println("BLE gamepad: name does not fit in the advertisement");
    adv->start();
    memset(&s_last, 0, sizeof(s_last));
    s_lastBattery = 0xFF;
    DBG.println("BLE gamepad: advertising");
}

void bleGamepadStop()
{
    if (!s_server) return;
    NimBLEDevice::getAdvertising()->stop();
    NimBLEDevice::deinit(true);
    delete s_hid;
    s_hid = nullptr;
    s_server = nullptr;
    s_input = nullptr;
    s_connected = false;
    DBG.println("BLE gamepad: stopped");
}

bool bleGamepadConnected() { return s_server && s_connected; }

static int16_t toI16(float v) { return (int16_t)lroundf(v * 32767.0f); }

void bleGamepadUpdate(const Controls& c, uint8_t batteryPct)
{
    if (!bleGamepadConnected() || !s_input) return;

    PadReport r;
    r.buttons = (uint8_t)c.buttons;
    PadAxes a = padAxes(c);
    r.x  = toI16(a.x);
    r.y  = toI16(a.y);
    r.z  = toI16(a.z);
    r.rx = toI16(a.rx);
    r.ry = toI16(a.ry);

    uint32_t now = millis();
    if (memcmp(&r, &s_last, sizeof(r)) != 0 || now - s_lastSend > 200) {
        s_input->setValue((uint8_t*)&r, sizeof(r));
        s_input->notify();
        s_last = r;
        s_lastSend = now;
    }
    if (batteryPct != s_lastBattery) {
        s_hid->setBatteryLevel(batteryPct, true);
        s_lastBattery = batteryPct;
    }
}
