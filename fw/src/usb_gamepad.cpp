#include "gamepad.h"
#include <Arduino.h>
#include <USB.h>
#include <USBHIDGamepad.h>

static USBHIDGamepad s_pad;
// CDC interface: lets PlatformIO reset the chip into the bootloader (1200 baud touch)
static USBCDC        s_cdc;
static uint8_t  s_last[12];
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
    int8_t x  = toI8(a.x);
    int8_t y  = toI8(a.y);
    int8_t z  = toI8(a.z);
    int8_t rx = toI8(a.rx);
    int8_t ry = toI8(a.ry);

    uint8_t cur[12];
    memset(cur, 0, sizeof(cur));
    cur[0] = x; cur[1] = y; cur[2] = z; cur[3] = rx; cur[4] = ry;
    memcpy(&cur[5], &c.buttons, 4);

    uint32_t now = millis();
    if (memcmp(cur, s_last, sizeof(cur)) == 0 && now - s_lastSend < 100)
        return;
    if (s_pad.send(x, y, z, 0 /* rz */, rx, ry, HAT_CENTER, c.buttons)) {
        memcpy(s_last, cur, sizeof(cur));
        s_lastSend = now;
    }
}
