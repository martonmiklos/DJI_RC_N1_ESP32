#include "hw.h"
#include "pins.h"
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_attr.h>

// ============================================================================
// LEDs
// ============================================================================
static const uint8_t LED_PINS[4] = { PIN_LED1, PIN_LED2, PIN_LED3, PIN_LED4 };

void ledsInit()
{
    for (uint8_t p : LED_PINS) {
        pinMode(p, OUTPUT);
        digitalWrite(p, LOW);
    }
}

void ledsSet(uint8_t mask)
{
    for (int i = 0; i < 4; i++)
        digitalWrite(LED_PINS[i], (mask >> i) & 1 ? HIGH : LOW);
}

uint8_t ledsBar(uint8_t n)        { return n >= 4 ? 0x0F : (uint8_t)((1u << n) - 1); }

// ============================================================================
// Buzzer
// ============================================================================
#define NOTE_C5 523
#define NOTE_E5 659
#define NOTE_G5 784
#define NOTE_A3 220
#define NOTE_C6 1047
#define NOTE_D6 1175
#define NOTE_E6 1319
#define NOTE_G6 1568
#define NOTE_A6 1760
#define NOTE_C7 2093

const Note MELODY_POWER_ON[]   = { {NOTE_C5,120}, {NOTE_E5,120}, {NOTE_G5,120}, {NOTE_C6,250}, {0,0} };
const Note MELODY_POWER_OFF[]  = { {NOTE_C6,120}, {NOTE_G5,120}, {NOTE_E5,120}, {NOTE_C5,250}, {0,0} };
const Note MELODY_CAL_OK[]     = { {NOTE_G5,90}, {NOTE_C6,90}, {NOTE_E6,90}, {NOTE_G6,90}, {0,60},
                                   {NOTE_E6,90}, {NOTE_G6,250}, {0,0} };
const Note MELODY_ERROR[]      = { {NOTE_A3,300}, {0,120}, {NOTE_A3,300}, {0,0} };
const Note MELODY_BIND_OK[]    = { {NOTE_C6,80}, {NOTE_E6,80}, {NOTE_G6,80}, {0,80},
                                   {NOTE_C6,80}, {NOTE_E6,80}, {NOTE_G6,80}, {NOTE_C7,200}, {0,0} };
const Note MELODY_CONNECT[]    = { {NOTE_E6,80}, {NOTE_G6,120}, {0,0} };
const Note MELODY_DISCONNECT[] = { {NOTE_G6,80}, {NOTE_E6,120}, {0,0} };
const Note MELODY_BEEP[]       = { {NOTE_C6,60}, {0,0} };
const Note MELODY_IDLE_WARN[]  = { {NOTE_A6,150}, {0,0} };

static const uint8_t BUZZER_CH = 0;
static const Note*   s_melody = nullptr;
static uint32_t      s_noteEnd = 0;

static void toneOut(uint16_t f)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (f) ledcWriteTone(PIN_BUZZER, f); else ledcWrite(PIN_BUZZER, 0);
#else
    if (f) ledcWriteTone(BUZZER_CH, f); else ledcWrite(BUZZER_CH, 0);
#endif
}

void buzzerInit()
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PIN_BUZZER, 2000, 8);
#else
    ledcSetup(BUZZER_CH, 2000, 8);
    ledcAttachPin(PIN_BUZZER, BUZZER_CH);
#endif
    toneOut(0);
}

void melodyStart(const Note* melody)
{
    s_melody = melody;
    if (!melody || melody->ms == 0) { s_melody = nullptr; toneOut(0); return; }
    toneOut(melody->freq);
    s_noteEnd = millis() + melody->ms;
}

void melodyUpdate()
{
    if (!s_melody || (int32_t)(millis() - s_noteEnd) < 0)
        return;
    s_melody++;
    if (s_melody->ms == 0) {
        s_melody = nullptr;
        toneOut(0);
        return;
    }
    toneOut(s_melody->freq);
    s_noteEnd = millis() + s_melody->ms;
}

bool melodyPlaying() { return s_melody != nullptr; }

void melodyPlayBlocking(const Note* melody)
{
    melodyStart(melody);
    while (melodyPlaying()) {
        melodyUpdate();
        delay(2);
    }
}

// ============================================================================
// Buttons
// ============================================================================
struct Btn {
    uint8_t  pin;
    bool     activeLow;
    bool     stable;        // debounced state (true = pressed)
    bool     lastRaw;
    uint32_t rawChanged;
    uint32_t stableSince;
    bool     pressedEdge;
    bool     releasedEdge;
};

static Btn s_btn[BTN_COUNT] = {
    { PIN_BTN_FN,    STICK_BTN_ACTIVE_LOW, false, false, 0, 0, false, false },
    { PIN_BTN_CAM,   STICK_BTN_ACTIVE_LOW, false, false, 0, 0, false, false },
    { PIN_BTN_SHOOT, true,                 false, false, 0, 0, false, false },
    { PIN_BTN_LAND,  true,                 false, false, 0, 0, false, false },
    { PIN_BTN_PWR,   true,                 false, false, 0, 0, false, false },
};

static bool btnRaw(const Btn& b)
{
    bool level = digitalRead(b.pin);
    return b.activeLow ? !level : level;
}

void buttonsInit()
{
    uint32_t now = millis();
    for (auto& b : s_btn) {
        pinMode(b.pin, b.activeLow ? INPUT_PULLUP : INPUT_PULLDOWN);
    }
    delay(2);
    for (auto& b : s_btn) {
        b.lastRaw = b.stable = btnRaw(b);
        b.rawChanged = b.stableSince = now;
    }
}

void buttonsUpdate()
{
    uint32_t now = millis();
    for (auto& b : s_btn) {
        b.pressedEdge = b.releasedEdge = false;
        bool raw = btnRaw(b);
        if (raw != b.lastRaw) {
            b.lastRaw = raw;
            b.rawChanged = now;
        }
        if (raw != b.stable && now - b.rawChanged >= BTN_DEBOUNCE_MS) {
            b.stable = raw;
            b.stableSince = now;
            if (raw) b.pressedEdge = true; else b.releasedEdge = true;
        }
    }
}

bool     btnDown(ButtonId b)     { return s_btn[b].stable; }
bool     btnPressed(ButtonId b)  { return s_btn[b].pressedEdge; }
bool     btnReleased(ButtonId b) { return s_btn[b].releasedEdge; }
uint32_t btnHeldMs(ButtonId b)   { return s_btn[b].stable ? millis() - s_btn[b].stableSince : 0; }

// ============================================================================
// Mode switch (3 position, common = GND)
// ============================================================================
static RcMode   s_mode = RcMode::Unknown;
static RcMode   s_modeCandidate = RcMode::Unknown;
static uint32_t s_modeCandidateSince = 0;

static RcMode modeRaw()
{
    if (!digitalRead(PIN_MODE_CINE))   return RcMode::Cine;
    if (!digitalRead(PIN_MODE_NORMAL)) return RcMode::Normal;
    if (!digitalRead(PIN_MODE_SPORT))  return RcMode::Sport;
    return RcMode::Unknown;  // between two positions
}

void modeInit()
{
    pinMode(PIN_MODE_CINE, INPUT_PULLUP);
    pinMode(PIN_MODE_NORMAL, INPUT_PULLUP);
    pinMode(PIN_MODE_SPORT, INPUT_PULLUP);   // internal pull-up only after boot (strap pin)
    delay(2);
    s_mode = s_modeCandidate = modeRaw();
    s_modeCandidateSince = millis();
}

RcMode modeRead()
{
    RcMode raw = modeRaw();
    uint32_t now = millis();
    if (raw != s_modeCandidate) {
        s_modeCandidate = raw;
        s_modeCandidateSince = now;
    } else if (raw != RcMode::Unknown && raw != s_mode && now - s_modeCandidateSince > 100) {
        s_mode = raw;
    }
    return s_mode;
}

// ============================================================================
// Analog
// ============================================================================
static const uint8_t AXIS_PINS[AXIS_COUNT] = { PIN_AD0, PIN_AD1, PIN_AD2, PIN_AD3, PIN_AD_ZOOM };

void analogInputsInit()
{
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
    // The battery divider is high side switched (Q5), it is only enabled for
    // the duration of a measurement. R9 keeps it off while the pin floats.
    pinMode(PIN_VBAT_MEAS_EN, OUTPUT);
    digitalWrite(PIN_VBAT_MEAS_EN, LOW);
}

void sticksSample(uint16_t raw[AXIS_COUNT])
{
    for (int i = 0; i < AXIS_COUNT; i++) {
        uint32_t acc = 0;
        for (int s = 0; s < 4; s++)
            acc += analogRead(AXIS_PINS[i]);
        raw[i] = acc / 4;
    }
}

void vbatMeasStart()
{
    digitalWrite(PIN_VBAT_MEAS_EN, HIGH);
}

uint32_t vbatMeasFinish()
{
    uint32_t acc = 0;
    for (int i = 0; i < 16; i++)
        acc += analogReadMilliVolts(PIN_AD_VBAT);
    digitalWrite(PIN_VBAT_MEAS_EN, LOW);
    return (uint32_t)((acc / 16) * VBAT_DIVIDER);
}

uint32_t vbatReadMv()
{
    vbatMeasStart();
    delay(VBAT_SETTLE_MS);
    return vbatMeasFinish();
}

// ============================================================================
// Charger
// ============================================================================
ChargeState chargerState()
{
    static bool init = false;
    if (!init) {
        pinMode(PIN_CHG_STAT1, INPUT_PULLUP);
        pinMode(PIN_CHG_STAT2, INPUT_PULLUP);
        init = true;
    }
    bool s1 = !digitalRead(PIN_CHG_STAT1);   // open drain, low = active
    bool s2 = !digitalRead(PIN_CHG_STAT2);
    if (s1 && !s2) return ChargeState::Charging;
    if (!s1 && s2) return ChargeState::Full;
    if (s1 && s2)  return ChargeState::Fault;
    return ChargeState::NotCharging;
}

// ============================================================================
// Power latch
// ============================================================================
// Survives software resets / watchdog resets, cleared by a power-on reset.
static RTC_NOINIT_ATTR uint32_t s_latchMagic;
static const uint32_t LATCH_MAGIC = 0x50574F4E;  // "PWON"

bool powerIsWarmBoot()
{
    esp_reset_reason_t r = esp_reset_reason();
    bool warmReason = r == ESP_RST_SW || r == ESP_RST_PANIC || r == ESP_RST_INT_WDT ||
                      r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
    return warmReason && s_latchMagic == LATCH_MAGIC;
}

void powerLatch()
{
    gpio_hold_dis((gpio_num_t)PIN_KEEP_PWR);
    pinMode(PIN_KEEP_PWR, OUTPUT);
    digitalWrite(PIN_KEEP_PWR, HIGH);
    // keep the pad high during a software reset as well
    gpio_hold_en((gpio_num_t)PIN_KEEP_PWR);
    s_latchMagic = LATCH_MAGIC;
}

void powerCut()
{
    s_latchMagic = 0;
    ledsSet(0);
    toneOut(0);
    gpio_hold_dis((gpio_num_t)PIN_KEEP_PWR);
    pinMode(PIN_KEEP_PWR, OUTPUT);
    digitalWrite(PIN_KEEP_PWR, LOW);
    DBG.println("Power cut");
    DBG.flush();

    // While the power button is still held VBAT keeps the DCDC enabled through
    // SW2, so the board stays alive until the button is released.
    pinMode(PIN_BTN_PWR, INPUT_PULLUP);
    uint32_t releasedAt = 0;
    for (;;) {
        if (digitalRead(PIN_BTN_PWR)) {
            if (!releasedAt) releasedAt = millis();
            // Still running 1 s after release: the regulator did not switch off
            // (e.g. USB/debug supply). Go to deep sleep, power button wakes us.
            if (millis() - releasedAt > 1000) {
                rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_PWR);
                rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_PWR);
                esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BTN_PWR, 0);
                esp_deep_sleep_start();
            }
        } else {
            releasedAt = 0;
        }
        delay(10);
    }
}
