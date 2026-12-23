#include "gamepad.h"
#include <Arduino.h>
#include <USB.h>
#include <USBHID.h>

// Own descriptor instead of the Arduino USBHIDGamepad, which always reports
// 6 axes, a hat and 32 buttons.
static const uint8_t REPORT_DESC[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x05,        // Usage (Game Pad)
    0xA1, 0x01,        // Collection (Application)
    0x85, HID_REPORT_ID_GAMEPAD,
    0x09, 0x30,        //   Usage (X)
    0x09, 0x31,        //   Usage (Y)
    0x09, 0x32,        //   Usage (Z)
    0x09, 0x33,        //   Usage (Rx)
    0x09, 0x34,        //   Usage (Ry)
    0x15, 0x81,        //   Logical Minimum (-127)
    0x25, 0x7F,        //   Logical Maximum (127)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x05,        //   Report Count (5)
    0x81, 0x02,        //   Input (Data, Var, Abs)
    0x05, 0x09,        //   Usage Page (Button)
    0x19, 0x01,        //   Usage Minimum (1)
    0x29, PAD_BUTTON_COUNT,
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, PAD_BUTTON_COUNT,
    0x81, 0x02,        //   Input (Data, Var, Abs)
    0xC0               // End Collection
};

struct __attribute__((packed)) UsbPadReport {
    int8_t  x, y, z, rx, ry;
    uint8_t buttons;
};
static_assert(PAD_BUTTON_COUNT == 8, "UsbPadReport and REPORT_DESC assume 8 buttons");

class UsbPad : public USBHIDDevice {
public:
    UsbPad() { USBHID::addDevice(this, sizeof(REPORT_DESC)); }
    void begin() { m_hid.begin(); }
    bool send(const UsbPadReport& r) { return m_hid.SendReport(HID_REPORT_ID_GAMEPAD, &r, sizeof(r)); }
    uint16_t _onGetDescriptor(uint8_t* dst) override
    {
        memcpy(dst, REPORT_DESC, sizeof(REPORT_DESC));
        return sizeof(REPORT_DESC);
    }
private:
    USBHID m_hid;
};

static UsbPad s_pad;
// CDC interface: lets PlatformIO reset the chip into the bootloader (1200 baud touch)
static USBCDC        s_cdc;
static UsbPadReport s_last;
static uint32_t s_lastSend = 0;

static int8_t toI8(float v) { return (int8_t)lroundf(v * 127.0f); }

void usbGamepadBegin()
{
    USB.productName(FW_DEVICE_NAME);
    USB.manufacturerName("DIY");
    s_pad.begin();
    s_cdc.begin();
    USB.begin();
}

void usbGamepadUpdate(const Controls& c)
{
    PadAxes a = padAxes(c);
    UsbPadReport cur = { toI8(a.x), toI8(a.y), toI8(a.z), toI8(a.rx), toI8(a.ry),
                         (uint8_t)c.buttons };

    uint32_t now = millis();
    if (memcmp(&cur, &s_last, sizeof(cur)) == 0 && now - s_lastSend < 100)
        return;
    if (s_pad.send(cur)) {
        s_last = cur;
        s_lastSend = now;
    }
}
