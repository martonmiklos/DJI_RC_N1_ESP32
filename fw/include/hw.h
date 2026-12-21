// Low level board drivers: LEDs, buzzer, buttons, mode switch, ADC, power latch
#pragma once
#include <Arduino.h>
#include "types.h"

// ---- LEDs ----
void     ledsInit();
void     ledsSet(uint8_t mask);           // bit0 = LED1 ... bit3 = LED4
uint8_t  ledsBar(uint8_t n);              // mask of LED1..LEDn

// ---- Buzzer / melodies ----
struct Note { uint16_t freq; uint16_t ms; };   // freq 0 = pause, ms 0 = end
extern const Note MELODY_POWER_ON[];
extern const Note MELODY_POWER_OFF[];
extern const Note MELODY_CAL_OK[];
extern const Note MELODY_ERROR[];
extern const Note MELODY_BIND_OK[];
extern const Note MELODY_CONNECT[];
extern const Note MELODY_DISCONNECT[];
extern const Note MELODY_BEEP[];
extern const Note MELODY_IDLE_WARN[];

void buzzerInit();
void melodyStart(const Note* melody);     // non-blocking, call melodyUpdate()
void melodyUpdate();
bool melodyPlaying();
void melodyPlayBlocking(const Note* melody);

// ---- Buttons ----
void buttonsInit();
void buttonsUpdate();                     // call every loop
bool btnDown(ButtonId b);
bool btnPressed(ButtonId b);              // edge, valid for one buttonsUpdate() cycle
bool btnReleased(ButtonId b);
uint32_t btnHeldMs(ButtonId b);

// ---- Mode switch ----
void   modeInit();
RcMode modeRead();                        // debounced position

// ---- Analog ----
void     analogInputsInit();
void     sticksSample(uint16_t raw[AXIS_COUNT]);   // averaged raw 12 bit values
uint32_t vbatReadMv();                     // blocking: switch divider on, settle, read, off
void     vbatMeasStart();                  // switch divider on (non blocking use)
uint32_t vbatMeasFinish();                 // read (after VBAT_SETTLE_MS), switch divider off

// ---- Charger ----
enum class ChargeState : uint8_t { NotCharging, Charging, Full, Fault };
ChargeState chargerState();

// ---- Power latch ----
bool powerIsWarmBoot();                   // reset while the latch was held (SW reset, WDT, ...)
void powerLatch();
[[noreturn]] void powerCut();             // release latch, sleep if the button keeps us alive
