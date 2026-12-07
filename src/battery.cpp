#include <Arduino.h>
#include "battery.h"
#include "pins.h"
#include "state.h"
#include "pet.h"
#include "ui_state.h"
#include "sun.h"
#include <time.h>

// ---- Settings: change here (or with -D NAME=value in platformio.ini build_flags) ----
// Battery pack: how many Li-ion cells are in series (2 x 18650 in series = 2, full 8.4 V, empty ~6.6 V).
#ifndef BATTERY_CELLS
#define BATTERY_CELLS 2
#endif
// The two divider resistors, in ohms. The ADC pin must never see more than 3.3 V, and it is only accurate up to about
// 2.45 V, so a full 8.4 V pack has to be divided by at least 3.5:
//   330k + 100k  ->  ratio 0.2326  ->  8.4 V gives 1.95 V on the pin, 6.6 V gives 1.53 V.
// Together they draw only Vbat / 430k = ~20 uA from the pack.
#ifndef BATTERY_R_TOP_OHM
#define BATTERY_R_TOP_OHM 330000.0f // R1: battery + to the ADC pin
#endif
#ifndef BATTERY_R_BOTTOM_OHM
#define BATTERY_R_BOTTOM_OHM 100000.0f // R2: ADC pin to GND
#endif
// Fine tuning: measure the battery with a multimeter and compare with the Serial Monitor line. If the meter says 8.00 V
// and the monitor says 7.84 V, set this to 8.00 / 7.84 = 1.020.
#ifndef BATTERY_CAL
#define BATTERY_CAL 1.0f
#endif
// The robot reacts (yawns, droops, the battery symbol on his face, amber LED) when the percentage reaches
// BATTERY_LOW_PERCENT, and gets more tired (falls asleep, red) at BATTERY_CRITICAL_PERCENT.
#ifndef BATTERY_LOW_PERCENT
#define BATTERY_LOW_PERCENT 20
#endif
#ifndef BATTERY_CRITICAL_PERCENT
#define BATTERY_CRITICAL_PERCENT 10
#endif
// After a reaction the battery has to recover to this percentage (charged) before the next "first" reaction is armed;
// it keeps the reaction from repeating when the percentage wobbles around 20 (the reading moves with the load).
#ifndef BATTERY_REARM_PERCENT
#define BATTERY_REARM_PERCENT 25
#endif
// While the battery stays low the robot reminds you now and then: every this many minutes at "low" / at "critical".
#ifndef BATTERY_REPEAT_LOW_MIN
#define BATTERY_REPEAT_LOW_MIN 30
#endif
#ifndef BATTERY_REPEAT_CRIT_MIN
#define BATTERY_REPEAT_CRIT_MIN 10
#endif
// Below this voltage on the ADC pin the battery counts as "not connected" (a floating / grounded pin reads ~0).
#ifndef BATTERY_PRESENT_MIN_PIN_MV
#define BATTERY_PRESENT_MIN_PIN_MV 150
#endif
// How many seconds between lines in the Serial Monitor (0 = no lines at all). The first reading is always printed.
#ifndef BATTERY_LOG_EVERY_S
#define BATTERY_LOG_EVERY_S 60
#endif

// One Li-ion / LiPo cell, open-circuit voltage (mV) -> percent. Linear between the points. For a pack the voltage is first
// divided by BATTERY_CELLS. Under load or while charging the voltage is a little different, so the percentage is an estimate.
struct CurvePoint
{
    int mv;
    int pct;
};
static const CurvePoint CURVE[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80}, {3980, 75}, {3950, 70}, {3910, 65}, {3870, 60}, {3850, 55},
    {3840, 50},  {3820, 45}, {3800, 40}, {3790, 35}, {3770, 30}, {3750, 25}, {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5},
    {3270, 0}};
static const int CURVE_N = sizeof(CURVE) / sizeof(CURVE[0]);

static volatile float s_mv = 0.0f;    // smoothed battery voltage in mV
static volatile float s_mvNow = 0.0f; // last single reading in mV (not smoothed)
static volatile float s_mvMin = 0.0f, s_mvMax = 0.0f;
// reaction schedule
static bool s_reactArmed = true;  // the first reaction of a low period has not happened yet
static uint32_t s_lastReactMs = 0;
static bool s_reactPending = false;
static volatile bool s_present = false;
static volatile int s_pct = -1;
static bool s_first = true;
static uint32_t s_logCounter = 0;

static int percentFromMv(float mv)
{
    if (mv >= CURVE[0].mv)
        return 100;
    if (mv <= CURVE[CURVE_N - 1].mv)
        return 0;
    for (int i = 0; i < CURVE_N - 1; i++)
    {
        if (mv <= CURVE[i].mv && mv > CURVE[i + 1].mv)
        {
            float t = (mv - CURVE[i + 1].mv) / (float)(CURVE[i].mv - CURVE[i + 1].mv);
            return (int)lroundf(CURVE[i + 1].pct + t * (CURVE[i].pct - CURVE[i + 1].pct));
        }
    }
    return 0;
}

// Decides when the robot shows the low-battery reaction. Runs every tick; the reaction itself is a pet reaction
// (PetKind::LOW_BATTERY) that the face, the head servo and the LED play like the ones you get from a touch.
static void reactionTick()
{
    const uint32_t now = millis();
    if (!s_present || s_pct < 0)
    {
        s_reactPending = false;
        return;
    }
    if (s_pct >= BATTERY_REARM_PERCENT) // charged again: arm the next low period
    {
        s_reactArmed = true;
        s_reactPending = false;
        return;
    }
    if (s_pct > BATTERY_LOW_PERCENT)
        return; // between 20 and 25: nothing new, nothing re-armed
    if (s_reactArmed)
    {
        s_reactPending = true; // just got low: react as soon as the situation allows
        s_reactArmed = false;
    }
    else if (!s_reactPending)
    {
        const uint32_t every = (s_pct <= BATTERY_CRITICAL_PERCENT ? BATTERY_REPEAT_CRIT_MIN : BATTERY_REPEAT_LOW_MIN) * 60000UL;
        if ((uint32_t)(now - s_lastReactMs) >= every)
            s_reactPending = true; // a reminder while it stays low
    }
    if (!s_reactPending)
        return;

    // Not at night: the robot sleeps (and the head servo would wake the room). The reaction waits until morning.
    {
        struct tm ti;
        if (getLocalTime(&ti, 0) && sun_is_night(ti))
            return;
    }

    // Only when the face is on screen and nothing more important is going on: the clock / face page, no alarm, no
    // special pet state. Otherwise try again at the next tick.
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    const bool free = g_state.displayMode == DisplayMode::CLOCK && !g_state.alarmActive && g_state.mood == Mood::IDLE_BLINK &&
                      !g_state.wifiPortalActive && g_state.otaPercent < 0;
    if (free)
        g_state.mood = Mood::PET_HAPPY; // the servo droops (servo_ctrl.cpp), the display plays the face
    xSemaphoreGive(g_stateMutex);
    if (!free)
        return;
    pet_inject_event(PetKind::LOW_BATTERY);
    s_reactPending = false;
    s_lastReactMs = now ? now : 1;
    Serial.printf("Battery: low (%d %%), the robot reacts\n", (int)s_pct);
}

void battery_init()
{
    pinMode(BATTERY_ADC_PIN, INPUT); // GPIO34 is input-only, ADC1: works while WiFi is on (ADC2 would not)
    analogReadResolution(12);
    analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db); // measures up to ~3.1 V on the pin
    battery_tick();
}

void battery_tick()
{
    // average of 16 readings: the ESP32 ADC is noisy; analogReadMilliVolts() already uses the chip's factory calibration
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++)
    {
        sum += analogReadMilliVolts(BATTERY_ADC_PIN);
        delayMicroseconds(300);
    }
    float pinMv = sum / 16.0f;

    if (pinMv < BATTERY_PRESENT_MIN_PIN_MV)
    {
        s_present = false;
        s_pct = -1;
        s_mv = 0.0f;
        s_mvNow = 0.0f;
        s_first = true;
    }
    else
    {
        // voltage divider rule, backwards: Vbat = Vpin * (R1 + R2) / R2
        float batMv = pinMv * (BATTERY_R_TOP_OHM + BATTERY_R_BOTTOM_OHM) / BATTERY_R_BOTTOM_OHM * BATTERY_CAL;
        // smoothing: slow low-pass so one noisy reading cannot jump the percentage
        s_mv = s_first ? batMv : (s_mv * 0.8f + batMv * 0.2f);
        s_first = false;
        s_present = true;
        s_pct = percentFromMv(s_mv / BATTERY_CELLS); // per-cell voltage
        s_mvNow = batMv;
        if (s_mvMin == 0.0f || s_mv < s_mvMin)
            s_mvMin = s_mv;
        if (s_mv > s_mvMax)
            s_mvMax = s_mv;
    }
    reactionTick();

#if BATTERY_LOG_EVERY_S > 0
    static bool loggedOnce = false;
    if (!loggedOnce || (++s_logCounter * BATTERY_TICK_S) >= BATTERY_LOG_EVERY_S)
    {
        loggedOnce = true;
        s_logCounter = 0;
        if (s_present)
            Serial.printf("Battery: %.2f V pack, %.2f V per cell (%d %%) | pin %.0f mV\n", (double)(s_mv / 1000.0f),
                          (double)(s_mv / 1000.0f / BATTERY_CELLS), (int)s_pct, (double)pinMv);
        else
            Serial.printf("Battery: not connected (pin %.0f mV)\n", (double)pinMv);
    }
#endif
}

bool battery_present() { return s_present; }
float battery_voltage() { return s_present ? s_mv / 1000.0f : 0.0f; }
float battery_voltage_now() { return s_present ? s_mvNow / 1000.0f : 0.0f; }
float battery_cell_voltage() { return s_present ? s_mv / 1000.0f / BATTERY_CELLS : 0.0f; }
float battery_min_voltage() { return s_mvMin / 1000.0f; }
float battery_max_voltage() { return s_mvMax / 1000.0f; }
int battery_cells() { return BATTERY_CELLS; }
int battery_percent() { return s_pct; }
bool battery_low() { return s_present && s_pct <= BATTERY_LOW_PERCENT; }
bool battery_critical() { return s_present && s_pct <= BATTERY_CRITICAL_PERCENT; }
int battery_level() { return !s_present ? 0 : (s_pct <= BATTERY_CRITICAL_PERCENT ? 3 : (s_pct <= BATTERY_LOW_PERCENT ? 2 : 1)); }
