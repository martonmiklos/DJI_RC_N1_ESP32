// Tunable firmware parameters
#pragma once
#include <stdint.h>

#define FW_DEVICE_NAME          "DJI RC-N1 ESP32"
#define DBG                     Serial    // UART0 (USB CDC on boot is off) on J2 (GPIO43 TX / GPIO44 RX)

// ---- Timing ----------------------------------------------------------------
#define LOOP_PERIOD_MS          10
#define POWER_ON_STEP_MS        250       // LED step time of the power on sequence
#define POWER_STEP_MS           500       // LED step time of the power off sequence
#define VBAT_PERIOD_MS          500
#define VBAT_SETTLE_MS          50        // divider on -> ADC read (51k * 100nF, ~10 tau)

// ---- Idle auto power off ---------------------------------------------------
// No stick / button / mode switch activity for IDLE_TIMEOUT_MS: one warning beep
// every IDLE_WARN1_PERIOD_MS IDLE_WARN1_COUNT times, then every IDLE_WARN2_PERIOD_MS
// IDLE_WARN2_COUNT times, then power off. Any activity cancels it.
#define IDLE_TIMEOUT_MS         (5UL * 60 * 1000)
#define IDLE_WARN1_PERIOD_MS    30000
#define IDLE_WARN1_COUNT        5
#define IDLE_WARN2_PERIOD_MS    10000
#define IDLE_WARN2_COUNT        5
#define IDLE_AXIS_THRESHOLD     0.10f     // calibrated stick travel that counts as activity

// ---- Battery (1S Li-ion) -----------------------------------------------------
#define VBAT_LVC_MV             3000      // cut-off voltage
#define VBAT_LVC_SAMPLES        3         // consecutive low samples before shutdown
#define VBAT_LOW_WARN_MV        3300      // LED1 starts blinking below this
#define VBAT_EMPTY_MV           3300      // 0 %   (for the LED bar / BLE battery level)
#define VBAT_FULL_MV            4150      // 100 %

// ---- Buttons ---------------------------------------------------------------
// Polarity of the stick connector buttons (FN, camera change). The SHOOT,
// LAND and POWER buttons are switching to GND on the board for sure.
#define STICK_BTN_ACTIVE_LOW    1
#define BTN_DEBOUNCE_MS         30
#define BIND_HOLD_MS            3000      // hold FN this long in Normal mode to start binding

// ---- Analog sticks --------------------------------------------------------
#define AXIS_COUNT              5         // AD0..AD3 + zoom wheel
#define STICK_AXES              4         // AD0..AD3 must be calibrated
#define CAL_MIN_RANGE           1200      // raw ADC counts an axis must travel
#define CAL_EDGE_MARGIN_PCT     15        // centre must be this far from min/max
#define AXIS_DEADBAND           0.04f     // around the centre after calibration
// Invert an axis after calibration (+1 / -1), index = AD0..AD3, zoom
static const int8_t AXIS_DIR[AXIS_COUNT] = { +1, +1, +1, +1, +1 };

// ---- BLE gadgets -------------------------------------------------------------
#define GADGET_SEND_PERIOD_MS   50
#define SHELL_DIGITAL_THRESHOLD 0.30f     // stick deflection for on/off car commands
#define TURBO_THRESHOLD         0.5f      // forward throttle (AD1) above this = turbo
#define LEGO_DEADBAND_PCT       6
#define LEGO_LEFT_PORT          0         // port A
#define LEGO_RIGHT_PORT         1         // port B
#define LEGO_LEFT_DIR           (+1)
#define LEGO_RIGHT_DIR          (+1)
// 42140 drives on both sides. Directions and ports above are for the orange side
// up; the hub accelerometer tells when it is flipped (4096 = 1 g).
#define LEGO_ORANGE_UP_Z_SIGN   (-1)      // sign of the Z acceleration, orange side up
#define LEGO_FLIP_THRESHOLD     2000      // |Z| below this: on its edge, keep the last side
#define LEGO_FLIP_STABLE_MS     250
