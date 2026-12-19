#include "sticks.h"
#include "hw.h"
#include "storage.h"

static uint16_t s_raw[AXIS_COUNT];
static float    s_filt[AXIS_COUNT];
static bool     s_first = true;
static float    s_val[AXIS_COUNT];

static uint16_t s_calMin[AXIS_COUNT], s_calMax[AXIS_COUNT];

static float normalise(int axis, float raw)
{
    const AxisCal& c = g_settings.cal[axis];
    float v;
    if (raw >= c.center)
        v = c.max > c.center ? (raw - c.center) / (float)(c.max - c.center) : 0.0f;
    else
        v = c.center > c.min ? (raw - c.center) / (float)(c.center - c.min) : 0.0f;
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    // dead band around the centre, rescaled so the output stays continuous
    float a = fabsf(v);
    if (a < AXIS_DEADBAND) v = 0.0f;
    else v = (v > 0 ? 1 : -1) * (a - AXIS_DEADBAND) / (1.0f - AXIS_DEADBAND);
    return v * AXIS_DIR[axis];
}

void sticksUpdate()
{
    uint16_t raw[AXIS_COUNT];
    sticksSample(raw);
    for (int i = 0; i < AXIS_COUNT; i++) {
        if (s_first) s_filt[i] = raw[i];
        else s_filt[i] += (raw[i] - s_filt[i]) * 0.5f;   // light IIR low pass
        s_raw[i] = (uint16_t)(s_filt[i] + 0.5f);
        s_val[i] = normalise(i, s_filt[i]);
    }
    s_first = false;
}

uint16_t stickRaw(int axis)   { return s_raw[axis]; }
float    stickValue(int axis) { return s_val[axis]; }

void calStart()
{
    for (int i = 0; i < AXIS_COUNT; i++)
        s_calMin[i] = s_calMax[i] = s_raw[i];
}

void calTrack()
{
    for (int i = 0; i < AXIS_COUNT; i++) {
        if (s_raw[i] < s_calMin[i]) s_calMin[i] = s_raw[i];
        if (s_raw[i] > s_calMax[i]) s_calMax[i] = s_raw[i];
    }
}

CalResult calFinish(int* failedAxis)
{
    AxisCal cal[AXIS_COUNT];
    for (int i = 0; i < AXIS_COUNT; i++) {
        cal[i] = { s_calMin[i], s_raw[i], s_calMax[i] };
        uint16_t range = s_calMax[i] - s_calMin[i];
        uint16_t margin = range * CAL_EDGE_MARGIN_PCT / 100;
        bool moved = range >= CAL_MIN_RANGE;
        bool centred = s_raw[i] > s_calMin[i] + margin && s_raw[i] + margin < s_calMax[i];
        DBG.printf("CAL axis %d: min %u centre %u max %u %s%s\n", i, cal[i].min, cal[i].center,
                   cal[i].max, moved ? "" : "NOT MOVED ", centred ? "" : "NOT CENTRED");

        if (i < STICK_AXES) {
            if (!moved)   { if (failedAxis) *failedAxis = i; return CalResult::NotMoved; }
            if (!centred) { if (failedAxis) *failedAxis = i; return CalResult::NotCentered; }
        } else if (!moved || !centred) {
            cal[i] = g_settings.cal[i];   // optional axis (zoom wheel): keep previous
        }
    }
    memcpy(g_settings.cal, cal, sizeof(cal));
    g_settings.calValid = 1;
    storageSave();
    return CalResult::Ok;
}
