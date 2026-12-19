// BLE central handling the toy gadgets.
//
// Protocols:
//  * Shell / Bburago Ferrari cars (name "SL-..."):  plain 8 byte command to 0xFFF1
//  * Shell / Brandbase Nissan Formula E (name "QCAR..."): pre-encrypted 16 byte
//    commands to d44bc439-...-600 (see github.com/martonmiklos/sailfish-ble-rc)
//  * LEGO Powered Up / Control+ hubs (e.g. 42140): LEGO Wireless Protocol 3,
//    driven as a tank: left stick = left track, right stick = right track
#include "gadgets.h"
#include "storage.h"
#include <Arduino.h>
#include <NimBLEDevice.h>

// ---------------------------------------------------------------------------
// Device matching for binding. A device matches when its MAC address starts
// with macPrefix OR its advertised name starts with namePrefix (nullptr = unused).
// ---------------------------------------------------------------------------
struct MatchRule { GadgetType type; const char* macPrefix; const char* namePrefix; };
static const MatchRule MATCH_RULES[] = {
    { GadgetType::LegoHub,   "90:84:2b", nullptr },   // LEGO System A/S OUI
    { GadgetType::Bburago,   nullptr,    "SL-"   },   // SL-FXX-K Evo, SL-SF1000, SL-488 Challenge Evo
    { GadgetType::Brandbase, nullptr,    "QCAR"  },
    // add car MAC prefixes here once known, e.g. { GadgetType::Bburago, "ed:5c:", nullptr },
};

static GadgetType classify(const NimBLEAdvertisedDevice* d)
{
    std::string mac = d->getAddress().toString();
    std::string name = d->haveName() ? d->getName() : std::string();
    for (const auto& r : MATCH_RULES) {
        if (r.macPrefix && strncasecmp(mac.c_str(), r.macPrefix, strlen(r.macPrefix)) == 0)
            return r.type;
        if (r.namePrefix && !name.empty() && strncmp(name.c_str(), r.namePrefix, strlen(r.namePrefix)) == 0)
            return r.type;
    }
    // LEGO hubs also advertise the LWP3 service and manufacturer id 0x0397
    if (d->isAdvertisingService(NimBLEUUID("00001623-1212-efde-1623-785feabcd123")))
        return GadgetType::LegoHub;
    return GadgetType::None;
}

// ---------------------------------------------------------------------------
// Drivers
// ---------------------------------------------------------------------------
class GadgetDriver {
public:
    virtual ~GadgetDriver() {}
    virtual bool attach(NimBLEClient* c) = 0;
    virtual void send(const Controls& c) = 0;
    virtual void stop() = 0;
protected:
    NimBLERemoteCharacteristic* m_chr = nullptr;
    bool write(const uint8_t* d, size_t n)
    {
        return m_chr && m_chr->writeValue(d, n, !m_chr->canWriteNoResponse());
    }
};

static int8_t digital(float v)
{
    if (v > SHELL_DIGITAL_THRESHOLD) return 1;
    if (v < -SHELL_DIGITAL_THRESHOLD) return -1;
    return 0;
}

// ---- Bburago (Shell Ferrari) ----
class BburagoDriver : public GadgetDriver {
public:
    bool attach(NimBLEClient* c) override
    {
        NimBLERemoteService* svc = c->getService("fff0");
        if (!svc) return false;
        m_chr = svc->getCharacteristic("fff1");
        if (!m_chr) return false;
        NimBLERemoteService* bat = c->getService("180f");
        if (bat) {
            NimBLERemoteCharacteristic* b = bat->getCharacteristic("2a19");
            if (b && b->canNotify())
                b->subscribe(true, [](NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
                    if (n == 1) DBG.printf("Car battery: %u %%\n", d[0]);
                });
        }
        return true;
    }
    void send(const Controls& c) override
    {
        uint8_t d[8] = { 0x01, 0, 0, 0, 0, 0, 0, 0 };
        int8_t thr = digital(c.throttle());
        int8_t str = digital(c.steering());
        d[1] = thr > 0;
        d[2] = thr < 0;
        d[3] = str < 0;    // left
        d[4] = str > 0;    // right
        d[5] = c.lamp;
        d[6] = c.turbo;
        write(d, sizeof(d));
    }
    void stop() override
    {
        uint8_t d[8] = { 0x01, 0, 0, 0, 0, 0, 0, 0 };
        write(d, sizeof(d));
    }
};

// ---- Brandbase (Shell Nissan Formula E) ----
class BrandbaseDriver : public GadgetDriver {
    // Pre-encrypted (AES-128 ECB) command frames
    static constexpr uint8_t IDLE[16]     = {0x02,0x5e,0x69,0x5a,0x48,0xff,0x2a,0x43,0x8c,0xa6,0x80,0xf8,0x3e,0x04,0xe4,0x5d};
    static constexpr uint8_t FWD[16]      = {0x29,0x60,0x9c,0x66,0x48,0x52,0xcf,0xf1,0xb0,0xf0,0xcb,0xb9,0x80,0x14,0xbd,0x2c};
    static constexpr uint8_t FWD_T[16]    = {0xe6,0x55,0x67,0xda,0x8e,0x6c,0x56,0x0d,0x09,0xd3,0x73,0x3a,0x7f,0x47,0xff,0x06};
    static constexpr uint8_t BWD[16]      = {0x03,0x20,0x99,0x09,0xba,0x9d,0xa1,0xc8,0xb9,0x86,0x16,0x3c,0x6d,0x48,0x46,0x55};
    static constexpr uint8_t BWD_T[16]    = {0xce,0xc2,0xff,0x1d,0x7a,0xcc,0x16,0x3c,0xd1,0x3b,0x7e,0x61,0x53,0xad,0x5c,0x45};
    static constexpr uint8_t FWD_L[16]    = {0x99,0x28,0xe5,0x90,0xdf,0xe8,0x21,0x48,0x5f,0x41,0x4f,0xbb,0x63,0x3d,0x5c,0x4e};
    static constexpr uint8_t LEFT[16]     = {0x51,0x38,0x21,0x12,0x13,0x5c,0xcc,0xdb,0x46,0xcf,0x89,0x21,0xb7,0x05,0x49,0x9a};
    static constexpr uint8_t FWD_R[16]    = {0x0f,0x2c,0xe5,0x66,0x62,0xd4,0xfd,0x9d,0x32,0xa4,0x4f,0x10,0x2b,0xf2,0x0a,0xa7};
    static constexpr uint8_t BWD_L[16]    = {0x98,0xce,0x98,0x1d,0x58,0xd1,0x15,0xaf,0xe1,0x19,0x60,0xbf,0x46,0x13,0x92,0x5c};
    static constexpr uint8_t RIGHT[16]    = {0x1b,0x57,0x69,0xcd,0xf1,0x3e,0x8a,0xb6,0x27,0x08,0x0f,0xf3,0xce,0xfc,0x3b,0xc0};
    static constexpr uint8_t BWD_R[16]    = {0xf2,0x52,0x0f,0xba,0x31,0x44,0xfb,0x11,0x46,0x8f,0xe0,0x80,0xc6,0xc2,0xc2,0x3c};
    static constexpr uint8_t FWD_T_L[16]  = {0x59,0x23,0x81,0xc9,0x43,0xa4,0x17,0xca,0x1b,0xc3,0xb5,0x94,0x00,0xe0,0xfc,0x12};
    static constexpr uint8_t FWD_T_R[16]  = {0xfb,0x97,0x6f,0xba,0x04,0xaf,0x87,0x02,0x22,0x26,0xec,0x50,0xae,0x82,0xf8,0xc4};
    static constexpr uint8_t BWD_T_L[16]  = {0xd5,0x4a,0xd5,0x58,0x57,0xd3,0x27,0x74,0x5f,0x14,0x1d,0xd0,0x0d,0x67,0x15,0x95};
    static constexpr uint8_t BWD_T_R[16]  = {0x80,0xdf,0xb2,0x16,0x5f,0x32,0x60,0xf1,0xd9,0x83,0x77,0x50,0xf4,0x3a,0x43,0xda};
public:
    bool attach(NimBLEClient* c) override
    {
        NimBLERemoteService* svc = c->getService("fff0");
        if (!svc) return false;
        m_chr = svc->getCharacteristic("d44bc439-abfd-45a2-b575-925416129600");
        return m_chr != nullptr;
    }
    void send(const Controls& c) override
    {
        int8_t thr = digital(c.throttle());
        int8_t str = digital(c.steering());
        const uint8_t* d = IDLE;
        if (c.turbo && thr != 0) {
            if (thr > 0) d = str < 0 ? FWD_T_L : str > 0 ? FWD_T_R : FWD_T;
            else         d = str < 0 ? BWD_T_L : str > 0 ? BWD_T_R : BWD_T;
        } else if (thr > 0) d = str < 0 ? FWD_L : str > 0 ? FWD_R : FWD;
        else if (thr < 0)   d = str < 0 ? BWD_L : str > 0 ? BWD_R : BWD;
        else                d = str < 0 ? LEFT : str > 0 ? RIGHT : IDLE;
        write(d, 16);
    }
    void stop() override { write(IDLE, 16); }
};
constexpr uint8_t BrandbaseDriver::IDLE[16], BrandbaseDriver::FWD[16], BrandbaseDriver::FWD_T[16],
    BrandbaseDriver::BWD[16], BrandbaseDriver::BWD_T[16], BrandbaseDriver::FWD_L[16],
    BrandbaseDriver::LEFT[16], BrandbaseDriver::FWD_R[16], BrandbaseDriver::BWD_L[16],
    BrandbaseDriver::RIGHT[16], BrandbaseDriver::BWD_R[16], BrandbaseDriver::FWD_T_L[16],
    BrandbaseDriver::FWD_T_R[16], BrandbaseDriver::BWD_T_L[16], BrandbaseDriver::BWD_T_R[16];

// ---- LEGO Powered Up hub (LWP3), tank steering ----
class LegoHubDriver : public GadgetDriver {
    static constexpr uint8_t PORT_ACCEL = 0x61;   // Technic hub accelerometer, mode 0: 3x int16
    static volatile int16_t s_accZ;         // written by the NimBLE host task

    int8_t   m_left = 127, m_right = 127;   // 127 = "nothing sent yet"
    uint32_t m_lastSend = 0;
    bool     m_flipped = false;
    uint32_t m_sideSince = 0;               // start of a pending side change, 0 = none

    void updateSide()
    {
        int z = s_accZ * LEGO_ORANGE_UP_Z_SIGN;
        bool flipped = m_flipped;
        if (z > LEGO_FLIP_THRESHOLD) flipped = false;
        else if (z < -LEGO_FLIP_THRESHOLD) flipped = true;
        if (flipped == m_flipped) { m_sideSince = 0; return; }
        uint32_t now = millis();
        if (!m_sideSince) m_sideSince = now | 1;
        else if (now - m_sideSince >= LEGO_FLIP_STABLE_MS) {
            m_flipped = flipped;
            m_sideSince = 0;
            DBG.printf("LEGO: %s side up\n", flipped ? "blue" : "orange");
        }
    }

    void startPower(uint8_t port, int8_t power)
    {
        // Port Output Command, execute immediately, WriteDirectModeData mode 0 (power)
        uint8_t d[8] = { 8, 0x00, 0x81, port, 0x10, 0x51, 0x00, (uint8_t)power };
        write(d, sizeof(d));
    }
    static int8_t toPower(float v, int dir)
    {
        int p = (int)lroundf(v * 100.0f) * dir;
        if (abs(p) < LEGO_DEADBAND_PCT) p = 0;
        return (int8_t)constrain(p, -100, 100);
    }
public:
    bool attach(NimBLEClient* c) override
    {
        NimBLERemoteService* svc = c->getService("00001623-1212-efde-1623-785feabcd123");
        if (!svc) return false;
        m_chr = svc->getCharacteristic("00001624-1212-efde-1623-785feabcd123");
        if (!m_chr) return false;
        if (m_chr->canNotify())
            m_chr->subscribe(true, [](NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
                // Port Value (Single) of the accelerometer: x, y, z
                if (n >= 10 && d[2] == 0x45 && d[3] == PORT_ACCEL)
                    s_accZ = (int16_t)(d[8] | (d[9] << 8));
            });
        // accelerometer mode 0, notify on a change of 400 (~0.1 g)
        s_accZ = 0;
        uint8_t acc[10] = { 10, 0x00, 0x41, PORT_ACCEL, 0x00, 0x90, 0x01, 0x00, 0x00, 1 };
        write(acc, sizeof(acc));
        // hub status LED (port 0x32 on the Technic hub) -> green
        uint8_t led[8] = { 8, 0x00, 0x81, 0x32, 0x10, 0x51, 0x00, 6 };
        write(led, sizeof(led));
        return true;
    }
    void send(const Controls& c) override
    {
        updateSide();
        // Blue side up the motors swap sides, the direction stays (tested on the 42140)
        float left  = m_flipped ? c.rightTrack() : c.leftTrack();
        float right = m_flipped ? c.leftTrack()  : c.rightTrack();
        int8_t l = toPower(left, LEGO_LEFT_DIR);
        int8_t r = toPower(right, LEGO_RIGHT_DIR);
        uint32_t now = millis();
        bool refresh = now - m_lastSend > 500;
        if (l != m_left || refresh)  { startPower(LEGO_LEFT_PORT, l);  m_left = l; }
        if (r != m_right || refresh) { startPower(LEGO_RIGHT_PORT, r); m_right = r; }
        if (refresh) m_lastSend = now;
    }
    void stop() override
    {
        startPower(LEGO_LEFT_PORT, 0);
        startPower(LEGO_RIGHT_PORT, 0);
    }
};

volatile int16_t LegoHubDriver::s_accZ = 0;

static GadgetDriver* createDriver(GadgetType t)
{
    switch (t) {
    case GadgetType::Bburago:   return new BburagoDriver();
    case GadgetType::Brandbase: return new BrandbaseDriver();
    case GadgetType::LegoHub:   return new LegoHubDriver();
    default:                    return nullptr;
    }
}

// ---------------------------------------------------------------------------
// State shared between the main loop, the NimBLE host task and our task
// ---------------------------------------------------------------------------
static portMUX_TYPE  s_mux = portMUX_INITIALIZER_UNLOCKED;
static Controls      s_ctrl;
static TaskHandle_t  s_task = nullptr;
static volatile bool s_running = false;
static volatile bool s_stopReq = false;
static volatile bool s_taskDone = false;
static volatile bool s_bind = false;
static volatile bool s_connected = false;
static volatile bool s_bindEvent = false;
static volatile int  s_connEvent = 0;

static volatile bool s_pending = false;
static std::string   s_pendingMac;
static uint8_t       s_pendingAddrType = 0;
static GadgetType    s_pendingType = GadgetType::None;

class ScanCb : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* d) override
    {
        if (s_pending) return;
        std::string mac = d->getAddress().toString();
        GadgetType t = GadgetType::None;
        if (s_bind) {
            t = classify(d);
            if (t != GadgetType::None)
                DBG.printf("Bind candidate: %s '%s' -> %s\n", mac.c_str(),
                           d->haveName() ? d->getName().c_str() : "", gadgetName(t));
        } else if (g_settings.boundMac[0] && strcasecmp(mac.c_str(), g_settings.boundMac) == 0) {
            t = g_settings.boundType;
        }
        if (t == GadgetType::None) return;
        s_pendingMac = mac;
        s_pendingAddrType = d->getAddressType();
        s_pendingType = t;
        s_pending = true;
        NimBLEDevice::getScan()->stop();
    }
};
static ScanCb s_scanCb;

static void gadgetTask(void*)
{
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&s_scanCb, false);
    scan->setActiveScan(true);   // we need the names from the scan response
    scan->setInterval(100);
    scan->setWindow(80);

    NimBLEClient* client = NimBLEDevice::createClient();
    client->setConnectTimeout(5000);
    GadgetDriver* drv = nullptr;
    uint32_t lastSend = 0;

    while (!s_stopReq) {
        if (drv && !client->isConnected()) {
            DBG.println("Gadget disconnected");
            delete drv;
            drv = nullptr;
            s_connected = false;
            s_connEvent = -1;
        }

        if (!drv) {
            bool wantScan = s_bind || g_settings.boundMac[0];
            if (s_pending) {
                if (scan->isScanning()) scan->stop();
                GadgetType type = s_pendingType;
                NimBLEAddress addr(s_pendingMac, s_pendingAddrType);
                DBG.printf("Connecting to %s (%s)\n", s_pendingMac.c_str(), gadgetName(type));
                if (client->connect(addr)) {
                    drv = createDriver(type);
                    if (drv && drv->attach(client)) {
                        DBG.println("Gadget ready");
                        s_connected = true;
                        s_connEvent = 1;
                        if (s_bind) {
                            strncpy(g_settings.boundMac, s_pendingMac.c_str(), sizeof(g_settings.boundMac) - 1);
                            g_settings.boundAddrType = s_pendingAddrType;
                            g_settings.boundType = type;
                            storageSave();
                            s_bind = false;
                            s_bindEvent = true;
                            DBG.printf("Bound to %s\n", g_settings.boundMac);
                        }
                    } else {
                        DBG.println("Gadget service discovery failed");
                        delete drv;
                        drv = nullptr;
                        client->disconnect();
                    }
                } else {
                    DBG.println("Connect failed");
                }
                s_pending = false;
            } else if (wantScan && !scan->isScanning()) {
                scan->start(0, false, true);
            } else if (!wantScan && scan->isScanning()) {
                scan->stop();
            }
        } else if (millis() - lastSend >= GADGET_SEND_PERIOD_MS) {
            Controls c;
            portENTER_CRITICAL(&s_mux);
            c = s_ctrl;
            portEXIT_CRITICAL(&s_mux);
            drv->send(c);
            lastSend = millis();
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }

    // shutdown
    if (scan->isScanning()) scan->stop();
    if (drv) {
        drv->stop();
        vTaskDelay(pdMS_TO_TICKS(60));
        delete drv;
    }
    if (client->isConnected()) {
        client->disconnect();
        for (int i = 0; i < 50 && client->isConnected(); i++)
            vTaskDelay(pdMS_TO_TICKS(10));
    }
    s_connected = false;
    s_taskDone = true;
    vTaskDelete(nullptr);
}

void gadgetsStart(bool bindMode)
{
    if (s_running) return;
    memset(&s_ctrl, 0, sizeof(s_ctrl));
    s_bind = bindMode;
    s_pending = false;
    s_stopReq = false;
    s_taskDone = false;
    s_connected = false;
    s_bindEvent = false;
    s_connEvent = 0;
    NimBLEDevice::init(FW_DEVICE_NAME);
    s_running = true;
    xTaskCreatePinnedToCore(gadgetTask, "gadgets", 6144, nullptr, 2, &s_task, 1);
    DBG.printf("Gadgets started%s, bound: %s (%s)\n", bindMode ? " in BIND mode" : "",
               g_settings.boundMac[0] ? g_settings.boundMac : "-", gadgetName(g_settings.boundType));
}

void gadgetsStop()
{
    if (!s_running) return;
    s_stopReq = true;
    for (int i = 0; i < 300 && !s_taskDone; i++)
        delay(10);
    NimBLEDevice::deinit(true);
    s_running = false;
    s_task = nullptr;
    s_bind = false;
    DBG.println("Gadgets stopped");
}

bool gadgetsRunning()   { return s_running; }
bool gadgetsConnected() { return s_running && s_connected; }
bool gadgetsBindMode()  { return s_running && s_bind; }
void gadgetsCancelBind() { s_bind = false; }

void gadgetsSetControls(const Controls& c)
{
    portENTER_CRITICAL(&s_mux);
    s_ctrl = c;
    portEXIT_CRITICAL(&s_mux);
}

bool gadgetsTakeBindEvent()
{
    bool e = s_bindEvent;
    s_bindEvent = false;
    return e;
}

int gadgetsTakeConnEvent()
{
    int e = s_connEvent;
    s_connEvent = 0;
    return e;
}
