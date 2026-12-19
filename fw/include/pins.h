// Pin mapping of the DJI RC-N1 ESP32 replacement board (ESP32-S3-WROOM-1U, U2).
// Extracted from the KiCad schematic netlist (DJI_RC_N1_ESP32.kicad_sch).
#pragma once

// ---- Power -------------------------------------------------------------
// SW2 is a DPST power button: pole A connects VBAT -> TPS631000 EN (BTN_PWR),
// pole B connects GND -> BTN_PWR_MCU so the MCU can read the button.
// KEEP_PWR drives the DCDC EN through D5 to latch the power after release.
#define PIN_KEEP_PWR        38   // output, high = keep 3V3 DCDC enabled
#define PIN_BTN_PWR         18   // input, active low (needs pull-up)

// ---- Battery measurement ------------------------------------------------
// High side switched divider: MEASURE_VBAT_EN turns on Q3, which pulls the
// gate of the P-FET Q5 low (R25 100k pull-up to VBAT), Q5 connects VBAT to the
// R14/R13 (100k/100k) divider. AD_VBAT is the divider mid point via R15 (1k)
// with C15 (100nF). Divider off = 0 V on the ADC pin and no battery drain.
#define PIN_VBAT_MEAS_EN    15
#define PIN_AD_VBAT         8    // ADC1_CH7
#define VBAT_DIVIDER        2.0f // (R14 + R13) / R13

// ---- Charger (MCP73833, open drain status outputs) ------------------------
#define PIN_CHG_STAT1       6
#define PIN_CHG_STAT2       7

// ---- Analog inputs (all ADC1, usable together with WiFi/BLE) ---------------
#define PIN_AD0             4    // left stick, vertical   (J_LEFT_STICK1.3)
#define PIN_AD1             2    // left stick, horizontal (J_LEFT_STICK1.4)
#define PIN_AD2             3    // right stick, vertical  (J_RIGHT_STICK1.3)
#define PIN_AD3             5    // right stick, horizontal(J_RIGHT_STICK1.4)
#define PIN_AD_ZOOM         1    // zoom / gimbal wheel    (J_ZOOM1.3)

// ---- Buttons ---------------------------------------------------------------
#define PIN_BTN_LAND        0    // SW1 to GND. NOTE: GPIO0 is the BOOT strap!
#define PIN_BTN_FN          21   // J_LEFT_STICK1.5
#define PIN_BTN_CAM         13   // J_RIGHT_STICK1.5 (camera change)
#define PIN_BTN_SHOOT       9    // J4.2 (J4.1 = GND)

// ---- Mode switch (SW_MODE1, common = GND) -----------------------------------
#define PIN_MODE_CINE       47
#define PIN_MODE_NORMAL     48
#define PIN_MODE_SPORT      45   // GPIO45 is the VDD_SPI strap: never pull it up externally

// ---- User interface --------------------------------------------------------
#define PIN_LED1            46
#define PIN_LED2            10
#define PIN_LED3            11
#define PIN_LED4            12
#define PIN_BUZZER          17   // Q4 gate, LS1 low side switch

// ---- Misc -----------------------------------------------------------------
// GPIO19/20: native USB (USB_D-/USB_D+), GPIO43/44: UART0 on J2
