#include <ESP32Servo.h>
#include "servo_ctrl.h"
#include "pins.h"
#include "config.h"
#include "state.h"
#include "pet.h"

static Servo servo;

// ---- Calibration: the horn on the servo shaft is not perfectly straight ----
// SERVO_TRIM_DEG shifts EVERY angle by this many degrees (can be negative, decimals are fine, e.g. 4.5). All the
// angles in config.h stay "logical" (90 = the head looks straight); the trim is added only at the very last step, so
// the pet wiggle, the alarm sweep and the head-follows-the-eyes all move around the corrected centre.
// How to find the value: upload, look at the head at rest. Head turned too far one way -> go the other way, change
// the number by 3-5, upload again, repeat until it looks straight. You can also set it without editing this file:
// add  -D SERVO_TRIM_DEG=5  to build_flags in platformio.ini.
#ifndef SERVO_TRIM_DEG
#define SERVO_TRIM_DEG 35.0f // calibrated for this build: the head looks straight at rest
#endif
// ---- Gear noise: how much slower than the original timing every visible movement is ----
// 1.0 = exactly the original durations (180 ms wiggle halves, 220 ms alarm sweep halves, ...). Bigger = the loaded head
// accelerates and brakes more gently, so the servo gears clunk less. Try 1.3 .. 2.0. Can also be set with
// -D SERVO_SLOW_FACTOR=1.6 in platformio.ini.
#ifndef SERVO_SLOW_FACTOR
#define SERVO_SLOW_FACTOR 1.5f
#endif
// ---- Fine resolution (the main cure for gear noise) ----
// The library's default PWM timer is 10 bit: 20 ms / 1024 = 19.5 us per step = about 1.9 degrees. The head could only
// move in jerks of ~2 degrees, and every jerk makes the loaded gears clunk. With 16 bit one step is 0.3 us (0.03 degrees),
// so a slow movement really is smooth. Set to 10 to get the old behaviour back.
#ifndef SERVO_TIMER_BITS
#define SERVO_TIMER_BITS 16
#endif
// ---- Hold at rest ----
// 0 = (default, saves battery) the servo is powered only while it moves: SERVO_SETTLE_MS (400 ms) after a movement
//     it is detached and the signal line is parked LOW, so it draws no holding current.
// 1 = the servo stays powered after a movement and keeps holding the zero point (the head can't sag or drift, but the
//     servo draws current all the time).
#ifndef SERVO_HOLD_AT_REST
#define SERVO_HOLD_AT_REST 0
#endif
// Pulse range of the servo (microseconds) for 0 and 180 degrees; same values as the old attach(500, 2400).
static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2400;

// This owns the *timing* of each mood's movement, not just its target angle:
// a pet wiggle is one out-and-back motion that then hands mood back to
// IDLE_BLINK itself, and an alarm sweep repeats until alarmActive clears.
enum class ServoAnim
{
    REST,
    PET_WIGGLE_OUT,
    PET_WIGGLE_BACK,
    PET_PURR, // gentle tremble around the rest angle while the Pet button is held
    ALARM_SWEEP,
    PET_WAIT, // the head follows the eyes: wait SERVO_FOLLOW_DELAY_MS before moving
    PET_HOLD  // holding the tilt / stretch
};
static ServoAnim animState = ServoAnim::REST;
static uint32_t animStepStartMs = 0;
static bool sweepAtAlertAngle = false;

// Original timing (180 / 220 / 70 ms) stretched by SERVO_SLOW_FACTOR; the purr tremble keeps its original speed.
static const uint16_t WIGGLE_LEG_MS = (uint16_t)(180 * SERVO_SLOW_FACTOR); // each half of the pet wiggle
static const uint16_t SWEEP_LEG_MS = (uint16_t)(220 * SERVO_SLOW_FACTOR);  // each half of the alarm sweep
static const uint16_t PURR_LEG_MS = 70;                                    // one tremble step while purring
static bool purrUp = false;

// ---- Eased movement ----
// Visible movements are not one jump: every SERVO_STEP_MS the angle moves along a smoothstep curve from
// where it is to the target, taking `durMs` in total. The angle is a float and goes to the servo in microseconds, so
// slow movements are really smooth instead of moving in 1-degree steps.
static float curAngle = SERVO_REST_ANGLE;
static float moveFrom = SERVO_REST_ANGLE;
static float moveTo = SERVO_REST_ANGLE;
static uint32_t moveStartMs = 0, moveLastStepMs = 0;
static uint16_t moveDurMs = 0;
static bool moveActive = false;

// What the current pet reaction does with the head (chosen when it starts).
struct PetMotion
{
    float outAngle;
    uint16_t outMs, holdMs, backMs;
};
static PetMotion petMotion = {SERVO_PET_ANGLE, WIGGLE_LEG_MS, 0, WIGGLE_LEG_MS};

// The servo is only powered (attached) while it moves. After a movement it
// gets SERVO_SETTLE_MS to arrive, then it is detached: no holding current,
// no buzzing, less load on the USB supply.
static bool releasePending = false;
static uint32_t releaseAtMs = 0;

// ---- Head follows the eyes (servo_look) ----
// The display asks for an angle; the servo task moves toward it in small steps (smooth, quiet) and, once it is back at
// rest, lets go again.
static volatile bool lookWanted = false;
static volatile float lookTargetAngle = SERVO_REST_ANGLE;
static bool lookTurned = false; // the head is (or was) away from rest because of servo_look
static uint32_t lookLastStepMs = 0;
static const uint16_t LOOK_STEP_MS = 20;
static const float LOOK_STEP_MAX_DEG = 1.0f; // fastest the head follows the eyes: 1 deg / 20 ms = 50 deg/s (original: 66)
static const float LOOK_STEP_MIN_DEG = 0.2f; // never slower than this, so it still arrives

static Mood readMood()
{
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    Mood m = g_state.mood;
    xSemaphoreGive(g_stateMutex);
    return m;
}

static void setMood(Mood m)
{
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    g_state.mood = m;
    xSemaphoreGive(g_stateMutex);
}

static bool readAlarmActive()
{
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    bool a = g_state.alarmActive;
    xSemaphoreGive(g_stateMutex);
    return a;
}

// Moves to `angle`, attaching first if the servo was released. Cancels any
// pending release.
static void servoMove(float angle)
{
    if (!servo.attached())
    {
        servo.setPeriodHertz(50);
        servo.attach(SERVO_PIN, SERVO_MIN_US, SERVO_MAX_US);
        servo.setTimerWidth(SERVO_TIMER_BITS); // after attach(): attach() resets the width to the default
    }
    float a = angle + SERVO_TRIM_DEG; // the calibration, added last
    if (a < 0.0f)
        a = 0.0f;
    if (a > 180.0f)
        a = 180.0f;
    servo.writeMicroseconds((int)lroundf(SERVO_MIN_US + a * (float)(SERVO_MAX_US - SERVO_MIN_US) / 180.0f));
    curAngle = angle; // the logical angle (without the trim)
    releasePending = false;
}

static void moveStart(float to, uint16_t durMs, uint32_t now)
{
    moveFrom = curAngle;
    moveTo = to;
    moveStartMs = now;
    moveLastStepMs = 0;
    moveDurMs = durMs ? durMs : 1;
    moveActive = true;
}

// Call every tick; writes a new angle at most every SERVO_STEP_MS. Returns true while still moving.
static bool moveStep(uint32_t now)
{
    if (!moveActive)
        return false;
    if (moveLastStepMs != 0 && (now - moveLastStepMs) < SERVO_STEP_MS)
        return true;
    moveLastStepMs = now ? now : 1;
    float t = (float)(now - moveStartMs) / (float)moveDurMs;
    if (t >= 1.0f)
    {
        servoMove(moveTo);
        moveActive = false;
        return false;
    }
    // smootherstep: starts and ends with zero speed AND zero acceleration (softer than the old smoothstep)
    float e = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    servoMove(moveFrom + (moveTo - moveFrom) * e);
    return true;
}

// Call right after the last move of a sequence: detach after the settle time.
static void servoReleaseSoon(uint32_t now)
{
#if SERVO_HOLD_AT_REST
    (void)now;
    return; // keep holding the zero point
#endif
    releasePending = true;
    releaseAtMs = now + SERVO_SETTLE_MS;
}

static void servoReleaseIfDue(uint32_t now)
{
    if (!releasePending || (int32_t)(now - releaseAtMs) < 0) // wrap-safe compare
        return;
    releasePending = false;
    servo.detach();
    // Park the signal line LOW so it can't float and make the servo twitch.
    pinMode(SERVO_PIN, OUTPUT);
    digitalWrite(SERVO_PIN, LOW);
}

// Idle only: step the head toward what servo_look asked for (or back to rest). The step is proportional to the
// distance (fast far away, slow when close), so the head eases in and out and never snaps.
static void lookStep(uint32_t now)
{
    if (moveActive || (uint32_t)(now - lookLastStepMs) < LOOK_STEP_MS)
        return;
    float target = lookWanted ? (float)lookTargetAngle : (float)SERVO_REST_ANGLE;
    float d = target - curAngle;
    if (fabsf(d) < 0.05f)
    {
        if (lookTurned && !lookWanted)
        {
            lookTurned = false;
            servoReleaseSoon(now); // back at rest: let go
        }
        return;
    }
    lookLastStepMs = now;
    float step = d * 0.12f;
    float mag = fabsf(step);
    if (mag > LOOK_STEP_MAX_DEG)
        step = (d > 0) ? LOOK_STEP_MAX_DEG : -LOOK_STEP_MAX_DEG;
    else if (mag < LOOK_STEP_MIN_DEG)
        step = (d > 0) ? LOOK_STEP_MIN_DEG : -LOOK_STEP_MIN_DEG;
    if (fabsf(step) >= fabsf(d))
        step = d; // the last bit: land exactly on the target
    servoMove(curAngle + step);
    lookTurned = true;
}

void servo_look(float x)
{
    if (x > 1.0f)
        x = 1.0f;
    if (x < -1.0f)
        x = -1.0f;
    lookTargetAngle = SERVO_REST_ANGLE + x * SERVO_LOOK_DEG * SERVO_LOOK_DIR;
    lookWanted = true;
}

void servo_look_end()
{
    lookWanted = false;
}

void servo_early_init()
{
    // First thing in setup(): start driving the zero point at once, so the signal line does not float (and the servo
    // does not wander) during the rest of the boot.
    servoMove(SERVO_REST_ANGLE);
}

void servo_init()
{
    servoMove(SERVO_REST_ANGLE);
    servoReleaseSoon(millis()); // let it reach rest, then let go
}

void servo_tick()
{
    uint32_t now = millis();
    servoReleaseIfDue(now);
    Mood mood = readMood();

    if (mood == Mood::PET_HAPPY)
    {
        if (animState == ServoAnim::REST || animState == ServoAnim::PET_PURR)
        {
            // pick the head movement for this reaction; it starts a moment AFTER the eyes reacted
            switch (pet_get_event().kind)
            {
            case PetKind::RAISED_BROW:
            case PetKind::SORRY: // a slight tilt of the head, held while the face does its thing
                petMotion = {SERVO_REST_ANGLE + SERVO_TILT_DEG, (uint16_t)(260 * SERVO_SLOW_FACTOR), 900,
                             (uint16_t)(320 * SERVO_SLOW_FACTOR)};
                break;
            case PetKind::LOW_BATTERY: // tired: the head sinks slowly, stays down, and comes back up even more slowly
                petMotion = {SERVO_REST_ANGLE + SERVO_TILT_DEG, (uint16_t)(900 * SERVO_SLOW_FACTOR), 2300,
                             (uint16_t)(1100 * SERVO_SLOW_FACTOR)};
                break;
            case PetKind::MORNING: // stretch: slowly up, hold, slowly back
                petMotion = {SERVO_PET_ANGLE, (uint16_t)(700 * SERVO_SLOW_FACTOR), 300, (uint16_t)(700 * SERVO_SLOW_FACTOR)};
                break;
            default: // the classic wiggle
                petMotion = {SERVO_PET_ANGLE, WIGGLE_LEG_MS, 0, WIGGLE_LEG_MS};
                break;
            }
            animState = ServoAnim::PET_WAIT;
            animStepStartMs = now;
        }
        else if (animState == ServoAnim::PET_WAIT && (now - animStepStartMs) >= SERVO_FOLLOW_DELAY_MS)
        {
            animState = ServoAnim::PET_WIGGLE_OUT;
            animStepStartMs = now;
            moveStart(petMotion.outAngle, petMotion.outMs, now);
        }
        else if (animState == ServoAnim::PET_WIGGLE_OUT)
        {
            moveStep(now);
            if (!moveActive && (now - animStepStartMs) >= petMotion.outMs)
            {
                animState = ServoAnim::PET_HOLD;
                animStepStartMs = now;
            }
        }
        else if (animState == ServoAnim::PET_HOLD && (now - animStepStartMs) >= petMotion.holdMs)
        {
            animState = ServoAnim::PET_WIGGLE_BACK;
            animStepStartMs = now;
            moveStart(SERVO_REST_ANGLE, petMotion.backMs, now);
        }
        else if (animState == ServoAnim::PET_WIGGLE_BACK)
        {
            moveStep(now);
            if (!moveActive && (now - animStepStartMs) >= petMotion.backMs)
            {
                animState = ServoAnim::REST;
                servoReleaseSoon(now);
                setMood(Mood::IDLE_BLINK); // the movement is done: hand control back to idle
            }
        }
    }
    else if (mood == Mood::PET_PURR)
    {
        // the tremble around rest: every leg is a short eased move
        if (animState != ServoAnim::PET_PURR)
        {
            animState = ServoAnim::PET_PURR;
            animStepStartMs = now;
            purrUp = true;
            moveStart(SERVO_REST_ANGLE + PET_PURR_SERVO_DEG, PURR_LEG_MS, now);
        }
        else if ((now - animStepStartMs) > PURR_LEG_MS)
        {
            animStepStartMs = now;
            purrUp = !purrUp;
            moveStart(SERVO_REST_ANGLE + (purrUp ? PET_PURR_SERVO_DEG : -PET_PURR_SERVO_DEG), PURR_LEG_MS, now);
        }
        moveStep(now);
    }
    else if (mood == Mood::ALARM_ALERT)
    {
        if (animState != ServoAnim::ALARM_SWEEP)
        {
            animState = ServoAnim::ALARM_SWEEP;
            animStepStartMs = now;
            sweepAtAlertAngle = true;
            moveStart(SERVO_ALERT_ANGLE, SWEEP_LEG_MS, now);
        }
        else if ((now - animStepStartMs) > SWEEP_LEG_MS)
        {
            animStepStartMs = now;
            sweepAtAlertAngle = !sweepAtAlertAngle;
            moveStart(sweepAtAlertAngle ? SERVO_ALERT_ANGLE : SERVO_REST_ANGLE, SWEEP_LEG_MS, now);
        }
        moveStep(now);

        if (!readAlarmActive())
        {
            animState = ServoAnim::REST;
            moveActive = false;
            servoMove(SERVO_REST_ANGLE);
            servoReleaseSoon(now);
            setMood(Mood::IDLE_BLINK);
        }
    }
    else
    {
        if (animState != ServoAnim::REST)
        {
            animState = ServoAnim::REST;
            moveActive = false;
            servoMove(SERVO_REST_ANGLE);
            servoReleaseSoon(now);
        }
        else
            lookStep(now); // idle: the head may follow the eyes
    }
}