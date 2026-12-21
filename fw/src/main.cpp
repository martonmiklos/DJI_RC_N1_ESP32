// DJI RC-N1 ESP32 replacement board – universal BLE remote
//
// Features:
//  * DJI style power on/off (hold power button, LED1..4 step every 500 ms, melody)
//  * battery voltage monitoring every 500 ms, LED bar, low voltage cut-off
//  * stick calibration (power on with CAM CHANGE held)
//  * gadget binding (hold FN for BIND_HOLD_MS in Normal mode)
//  * mode switch: Cine = BLE HID gamepad, Normal = BLE gadgets, Sport = reserved (WiFi)
//  * USB HID gamepad, always active
//  * idle auto power off with warning beeps (see IDLE_* in config.h)
#include <Arduino.h>
#include "pins.h"
#include "hw.h"
#include "sticks.h"
#include "storage.h"
#include "gamepad.h"
#include "gadgets.h"

const char* modeName(RcMode m)
{
    switch (m) {
    case RcMode::Cine:   return "Cine";
    case RcMode::Normal: return "Normal";
    case RcMode::Sport:  return "Sport";
    default:             return "?";
    }
}

const char* gadgetName(GadgetType t)
{
    switch (t) {
    case GadgetType::Bburago:   return "Bburago car";
    case GadgetType::Brandbase: return "Brandbase car";
    case GadgetType::LegoHub:   return "LEGO hub";
    default:                    return "none";
    }
}

// ---------------------------------------------------------------------------
enum class State { Calibration, Bind, Run };
enum class Role  { None, Gamepad, Gadgets };

static State    s_state = State::Run;
static Role     s_role = Role::None;
static RcMode   s_mode = RcMode::Unknown;
static bool     s_pwrArmed = false;       // power button released since power on
static uint32_t s_pwrOffStart = 0;        // != 0 while the power off sequence runs
static bool     s_waitRelease = false;    // calibration / bind: wait for the start button release
static bool     s_fnBindArmed = false;    // FN released since the last bind / calibration
static bool     s_lamp = false;

static uint32_t s_vbatMv = 4000;
static uint8_t  s_vbatPct = 100;
static uint8_t  s_lvcCount = 0;
static uint32_t s_lastVbat = 0;
static bool     s_vbatMeasuring = false;  // divider switched on, waiting to settle

static uint32_t s_lastActivity = 0;
static uint8_t  s_idleBeeps = 0;          // idle warning beeps given so far
static float    s_idleAxisRef[AXIS_COUNT];

// ---------------------------------------------------------------------------
static uint8_t vbatToPct(uint32_t mv)
{
    if (mv <= VBAT_EMPTY_MV) return 0;
    if (mv >= VBAT_FULL_MV) return 100;
    return (uint8_t)((mv - VBAT_EMPTY_MV) * 100 / (VBAT_FULL_MV - VBAT_EMPTY_MV));
}

static uint8_t batteryLeds(uint32_t now)
{
    ChargeState cs = chargerState();
    if (cs == ChargeState::Full) return 0x0F;
    uint8_t n = (s_vbatPct + 24) / 25;    // 1..4 LEDs
    if (n < 1) n = 1;
    if (n > 4) n = 4;
    uint8_t mask = ledsBar(n);
    if (cs == ChargeState::Charging) {
        // blink the next LED of the bar while charging
        if (n < 4 && (now / 500) % 2) mask |= 1 << n;
    } else if (s_vbatMv < VBAT_LOW_WARN_MV) {
        mask = (now / 250) % 2 ? 0x01 : 0x00;
    }
    return mask;
}

static void setRole(Role r, bool bind = false)
{
    if (r == s_role) return;
    switch (s_role) {
    case Role::Gamepad: bleGamepadStop(); break;
    case Role::Gadgets: gadgetsStop(); break;
    default: break;
    }
    s_role = r;
    switch (r) {
    case Role::Gamepad: bleGamepadStart(); break;
    case Role::Gadgets: gadgetsStart(bind); break;
    default: break;
    }
}

[[noreturn]] static void shutdown(bool playLedSequence)
{
    DBG.println("Shutting down");
    setRole(Role::None);
    if (playLedSequence) {
        // LED4 goes out first, LED1 last
        for (int n = 3; n >= 0; n--) {
            ledsSet(ledsBar(n));
            delay(POWER_STEP_MS);
        }
    }
    ledsSet(0);
    melodyPlayBlocking(MELODY_POWER_OFF);
    powerCut();
}

static void flashLeds(uint8_t mask, int count, uint32_t onMs = 200, uint32_t offMs = 200)
{
    for (int i = 0; i < count; i++) {
        ledsSet(mask);
        delay(onMs);
        ledsSet(0);
        delay(offMs);
    }
}

// ---------------------------------------------------------------------------
static void batteryTask(uint32_t now)
{
    // Non blocking: switch the divider on, read it VBAT_SETTLE_MS later.
    if (!s_vbatMeasuring) {
        if (now - s_lastVbat < VBAT_PERIOD_MS) return;
        s_lastVbat = now;
        vbatMeasStart();
        s_vbatMeasuring = true;
        return;
    }
    if (now - s_lastVbat < VBAT_SETTLE_MS) return;
    s_vbatMeasuring = false;
    s_vbatMv = vbatMeasFinish();
    s_vbatPct = vbatToPct(s_vbatMv);
    if (s_vbatMv < VBAT_LVC_MV) {
        if (++s_lvcCount >= VBAT_LVC_SAMPLES) {
            DBG.printf("Low battery cut-off: %u mV\n", s_vbatMv);
            shutdown(true);
        }
    } else {
        s_lvcCount = 0;
    }
}

// Idle time of the n-th warning beep, n == WARN1 + WARN2 is the power off.
static uint32_t idleWarnAt(uint8_t n)
{
    if (n < IDLE_WARN1_COUNT) return IDLE_TIMEOUT_MS + (uint32_t)n * IDLE_WARN1_PERIOD_MS;
    return IDLE_TIMEOUT_MS + (uint32_t)(IDLE_WARN1_COUNT - 1) * IDLE_WARN1_PERIOD_MS
           + (uint32_t)(n - IDLE_WARN1_COUNT + 1) * IDLE_WARN2_PERIOD_MS;
}

static void idleActivity(uint32_t now)
{
    if (s_idleBeeps) DBG.println("Idle power off cancelled");
    s_lastActivity = now;
    s_idleBeeps = 0;
}

static void idleTask(uint32_t now, const Controls& c, bool modeChanged)
{
    bool active = modeChanged || (c.buttons & ((1u << BTN_COUNT) - 1));
    for (int i = 0; i < AXIS_COUNT; i++) {
        if (fabsf(c.axis[i] - s_idleAxisRef[i]) > IDLE_AXIS_THRESHOLD) {
            s_idleAxisRef[i] = c.axis[i];
            active = true;
        }
    }
    if (active) {
        idleActivity(now);
        return;
    }
    uint32_t idle = now - s_lastActivity;
    if (idle < idleWarnAt(s_idleBeeps)) return;
    if (s_idleBeeps >= IDLE_WARN1_COUNT + IDLE_WARN2_COUNT) {
        DBG.println("Idle power off");
        shutdown(true);
    }
    s_idleBeeps++;
    DBG.printf("Idle %lu s, warning beep %u\n", (unsigned long)(idle / 1000), s_idleBeeps);
    melodyStart(MELODY_IDLE_WARN);
}

static void powerOnSequence()
{
    DBG.println("Power on sequence");
    for (int step = 1; step <= 4; step++) {
        ledsSet(ledsBar(step));
        if (step == 4) break;   // all LEDs on: latch now, the button may be released
        uint32_t t0 = millis();
        while (millis() - t0 < POWER_ON_STEP_MS) {
            buttonsUpdate();
            sticksUpdate();
            if (!btnDown(BTN_PWR)) {
                DBG.println("Power button released early");
                powerCut();
            }
            delay(LOOP_PERIOD_MS);
        }
    }
    powerLatch();
    melodyPlayBlocking(MELODY_POWER_ON);
}

static void enterCalibration()
{
    DBG.println("Stick calibration: move every axis to both ends, centre sticks, press CAM CHANGE");
    s_state = State::Calibration;
    s_waitRelease = true;
    calStart();
}

static void enterBind()
{
    if (s_mode != RcMode::Normal) {
        DBG.println("Binding is only available in Normal (BLE gadget) mode");
        melodyPlayBlocking(MELODY_ERROR);
        s_state = State::Run;
        return;
    }
    DBG.println("Bind mode");
    s_state = State::Bind;
    s_waitRelease = true;
    s_fnBindArmed = false;
    melodyStart(MELODY_BEEP);
    // restart the gadget task in bind mode (drops the current connection)
    setRole(Role::None);
    setRole(Role::Gadgets, true);
}

// ---------------------------------------------------------------------------
void setup()
{
    DBG.begin(115200);
    ledsInit();
    buzzerInit();
    buttonsInit();
    modeInit();
    analogInputsInit();
    storageLoad();

    bool warm = powerIsWarmBoot();
    DBG.printf("\n" FW_DEVICE_NAME " start (%s boot, reset reason %d)\n", warm ? "warm" : "cold",
               (int)esp_reset_reason());

    if (warm) powerLatch();
    else powerOnSequence();

    usbGamepadBegin();

    s_vbatMv = vbatReadMv();
    s_vbatPct = vbatToPct(s_vbatMv);
    DBG.printf("VBAT %u mV (%u %%)\n", s_vbatMv, s_vbatPct);
    if (s_vbatMv < VBAT_LVC_MV) shutdown(true);

    for (int i = 0; i < 10; i++) { sticksUpdate(); delay(2); }
    buttonsUpdate();
    s_mode = modeRead();
    DBG.printf("Mode: %s\n", modeName(s_mode));

    if (!warm && btnDown(BTN_CAM)) enterCalibration();
    s_pwrArmed = false;
    for (int i = 0; i < AXIS_COUNT; i++) s_idleAxisRef[i] = stickValue(i);
    idleActivity(millis());
}

void loop()
{
    uint32_t now = millis();
    buttonsUpdate();
    sticksUpdate();
    melodyUpdate();
    batteryTask(now);

    RcMode m = modeRead();
    bool modeChanged = m != s_mode;
    if (modeChanged) {
        DBG.printf("Mode: %s\n", modeName(m));
        s_mode = m;
        melodyStart(MELODY_BEEP);
    }

    // ---- inputs ----
    if (s_state == State::Run && btnPressed(BTN_CAM)) s_lamp = !s_lamp;
    Controls c;
    for (int i = 0; i < AXIS_COUNT; i++) c.axis[i] = stickValue(i);
    c.buttons = 0;
    for (int b = 0; b < BTN_COUNT; b++)
        if (btnDown((ButtonId)b)) c.buttons |= 1u << b;
    if (s_mode == RcMode::Cine)   c.buttons |= 1u << 5;
    if (s_mode == RcMode::Normal) c.buttons |= 1u << 6;
    if (s_mode == RcMode::Sport)  c.buttons |= 1u << 7;
    c.lamp = s_lamp;
    // turbo: upper half of the forward throttle travel
    c.turbo = c.throttle() > TURBO_THRESHOLD;

    idleTask(now, c, modeChanged);

    // ---- power button: hold to switch off ----
    if (!s_pwrArmed && !btnDown(BTN_PWR)) s_pwrArmed = true;
    if (s_pwrArmed && btnPressed(BTN_PWR)) {
        s_pwrOffStart = now;
        DBG.println("Power off sequence");
    }
    if (s_pwrOffStart) {
        if (!btnDown(BTN_PWR)) {
            s_pwrOffStart = 0;          // released too early: cancelled
        } else if (now - s_pwrOffStart >= 3 * POWER_STEP_MS) {
            // LED1 goes out now: committed, the button may be released
            shutdown(false);
        }
    }

    // ---- state machine ----
    uint8_t leds = 0;
    switch (s_state) {
    case State::Calibration:
        calTrack();
        if (s_waitRelease) {
            if (!btnDown(BTN_CAM)) s_waitRelease = false;
        } else if (btnPressed(BTN_CAM)) {
            int axis = -1;
            CalResult r = calFinish(&axis);
            if (r == CalResult::Ok) {
                DBG.println("Calibration OK");
                melodyPlayBlocking(MELODY_CAL_OK);
                flashLeds(0x0F, 5);
            } else {
                DBG.printf("Calibration FAILED on AD%d (%s)\n", axis,
                           r == CalResult::NotMoved ? "not moved" : "not centred");
                melodyPlayBlocking(MELODY_ERROR);
                flashLeds(1u << axis, 5, 300, 300);   // show the failing axis
            }
            s_state = State::Run;
        }
        leds = (now / 250) % 2 ? 0x05 : 0x0A;
        break;

    case State::Bind:
        if (s_waitRelease && !btnDown(BTN_FN)) s_waitRelease = false;
        if (gadgetsTakeBindEvent()) {
            melodyStart(MELODY_BIND_OK);
            s_state = State::Run;
        } else if (s_mode != RcMode::Normal || (!s_waitRelease && btnPressed(BTN_FN))) {
            DBG.println("Bind cancelled");
            gadgetsCancelBind();
            s_state = State::Run;
        }
        leds = (now / 100) % 2 ? 0x0F : 0x00;
        break;

    case State::Run:
        switch (s_mode) {
        case RcMode::Cine:
            setRole(Role::Gamepad);
            bleGamepadUpdate(c, s_vbatPct);
            leds = batteryLeds(now);
            if (!bleGamepadConnected() && (now % 1000) > 700) leds = 0;
            break;
        case RcMode::Normal:
            setRole(Role::Gadgets);
            // long FN press starts binding
            if (!btnDown(BTN_FN)) s_fnBindArmed = true;
            else if (s_fnBindArmed && btnHeldMs(BTN_FN) >= BIND_HOLD_MS) {
                enterBind();
                break;
            }
            if (gadgetsConnected()) {
                leds = batteryLeds(now);
            } else {
                // running light left <-> right
                static const uint8_t seq[6] = { 0, 1, 2, 3, 2, 1 };
                leds = 1u << seq[(now / 150) % 6];
            }
            break;
        default:   // Sport: reserved for WiFi, not implemented yet
            setRole(Role::None);
            leds = batteryLeds(now);
            break;
        }
        break;
    }

    if (s_role == Role::Gadgets) {
        gadgetsSetControls(c);
        int ev = gadgetsTakeConnEvent();
        if (ev > 0 && s_state == State::Run) melodyStart(MELODY_CONNECT);
        if (ev < 0) melodyStart(MELODY_DISCONNECT);
    }
    usbGamepadUpdate(c);

    if (s_pwrOffStart)
        leds = ledsBar(3 - (now - s_pwrOffStart) / POWER_STEP_MS);   // LED4 goes out first, LED1 last
    ledsSet(leds);

    uint32_t el = millis() - now;
    if (el < LOOP_PERIOD_MS) delay(LOOP_PERIOD_MS - el);
}
