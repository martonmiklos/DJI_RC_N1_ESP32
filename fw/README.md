# DJI RC-N1 ESP32 – firmware

PlatformIO / Arduino (ESP32-S3) firmware for the replacement board.

```
pio run              # build
pio run -t upload    # flash over native USB
pio device monitor   # log on UART0 (J2: GPIO43 TX, GPIO44 RX), 115200 baud
```

## Pin map (from the schematic netlist)

| Signal | GPIO | Notes |
|---|---|---|
| KEEP_PWR | 38 | through D5 to the TPS631000 EN, high = latched on |
| BTN_PWR_MCU | 18 | power button, active low |
| MEASURE_VBAT_EN / AD_VBAT | 15 / 8 | 100k/100k divider, high side switched (Q3 + P-FET Q5), on only while measuring |
| CHARGER_ST1 / ST2 | 6 / 7 | MCP73833 status lines, open drain |
| AD0 / AD1 | 4 / 2 | left stick vertical / horizontal |
| AD2 / AD3 | 3 / 5 | right stick vertical / horizontal |
| AD_ZOOM | 1 | wheel |
| BOOT/BTN_LAND | 0 | **strap pin** |
| BTN_FN / BTN_CAM_CHANGE / BTN_SHOOT | 21 / 13 / 9 | |
| MODE Cine / Normal / Sport | 47 / 48 / 45 | common = GND; GPIO45 is a strap pin |
| LED1..LED4 | 46, 10, 11, 12 | active high |
| BUZZER_PWM | 17 | Q4 gate |
| USB D- / D+ | 19 / 20 | native USB (TinyUSB: HID gamepad + CDC) |

## How to use it

* **Power on:** hold the power button. LED1→LED4 light up one by one every 250 ms. The power is latched as soon as all 4 are on (0.75 s), so the button can be released, and the start melody plays. If you let go earlier, the board switches off again.
* **Power off:** hold the power button. The LEDs go out one by one, LED4 first and LED1 last. Once LED1 is out (1.5 s) the power off is final even if the button is released: the stop melody plays and the latch is released (the board actually switches off when you let go of the button).
* **Battery:** measured every 500 ms and shown as a 1–4 LED bar. Below 3.3 V LED1 blinks. After 3 readings below 3.0 V in a row, the stop effect plays and the board switches off. While charging, the next LED of the bar blinks. When the battery is full, all 4 LEDs are on.
* **Stick calibration:** hold **CAM CHANGE** during the power-on sequence. LED1+3 and LED2+4 alternate while it runs.
  1. Release CAM CHANGE.
  2. Move every stick through its full range: left and right on the horizontal axis, up and down on the vertical axis.
  3. Let the sticks return to the centre and press CAM CHANGE.
  * Success: calibration melody and all 4 LEDs flash 5 times.
  * Failure (an AD0–AD3 axis was not moved, or it rests at its min/max): error tone, and the LED of the failing axis (LED1 = AD0 … LED4 = AD3) flashes 5 times. The previous calibration is kept.
* **Binding (Normal mode only):** hold **FN** for 3 s while the remote is running in Normal mode. A short beep confirms it. Any existing gadget connection is dropped.
  * All LEDs blink fast while binding. The first matching device found is connected, and its MAC is saved to the emulated EEPROM. From then on the remote connects to it automatically. Release FN, then press it again to cancel binding.
* **Mode switch:**
  * Cine: BLE HID gamepad
  * Normal: BLE gadgets
  * Sport: not used yet (reserved for WiFi). Only the battery bar is shown.
* **Normal mode:** with no device connected, one LED runs left↔right. When connected, the LEDs show the battery bar.
  * Shell cars: left stick up/down (AD1) = throttle, right stick left/right (AD3) = steering, turbo above half forward throttle, CAM = lamp on/off
  * LEGO hub (42140): tank steering, left stick up/down (AD1) = left side (port A), right stick up/down (AD2) = right side (port B). When the vehicle is flipped over, the hub accelerometer detects it and the two sides are swapped automatically
* **USB:** always enumerates as a HID gamepad with 5 axes and 8 buttons (FN, CAM, SHOOT, LAND, PWR, Cine, Normal, Sport). Axis order (same over BLE): 0 = AD0 inverted, 1 = AD1, 2 = AD3 inverted, 3 = AD2, 4 = zoom. The USB descriptor has 8 axes; 5–7 are unused and stay at 0.

## Things to check on hardware

* Polarity of the FN/CAM stick buttons (`STICK_BTN_ACTIVE_LOW` in `include/config.h`).
* Axis directions (`AXIS_DIR`), and the LEGO motor directions and ports (`LEGO_*`).
* The car MAC prefixes are not known yet, so cars are matched by name (`SL-…`, `QCAR…`). LEGO hubs are matched by the `90:84:2b` OUI. Add more rules to `MATCH_RULES` in `src/gadgets.cpp`.
