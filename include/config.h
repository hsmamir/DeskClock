#pragma once

// ---- WiFi ----
// Real hardware: no SSID/password of your router lives in code. On first boot (or whenever
// the saved network is unusable because its password was refused) the clock opens a setup access
// point - join it from a phone, pick your network and enter its password.
// To forget the saved network later: hold the rotary knob's push button while powering on.
#define WIFI_PORTAL_AP_NAME "DeskClock"
#define WIFI_PORTAL_TIMEOUT_SEC 180

// Password of the setup access point itself (WPA2, so nobody can join the portal and read or change the
// router password you type into it). 8 to 63 characters. CHANGE IT - the default is public. It is shown on
// the clock's own screen while the portal is open (WIFI_PORTAL_SHOW_PASSWORD), so you do not have to remember it.
#define WIFI_PORTAL_PASSWORD "86662624"
#define WIFI_PORTAL_SHOW_PASSWORD 1 // 1 = the portal screen prints the password under the network name

// Connecting at power-on: the saved network is tried WIFI_BOOT_ATTEMPTS times, WIFI_BOOT_ATTEMPT_TIMEOUT_SEC
// seconds each (a router that boots at the same time as the clock needs a minute or two). If it still fails the
// clock does NOT open the portal (the network is saved, it is only not there yet): it starts normally and the
// background reconnect below keeps trying. Only a refused password opens the portal.
#define WIFI_BOOT_ATTEMPTS 3
#define WIFI_BOOT_ATTEMPT_TIMEOUT_SEC 20

// Reconnecting while running: when the connection is lost the clock retries by itself, first after
// WIFI_RECONNECT_FIRST_MS, then slower (see the table in time_sync.cpp) up to WIFI_RECONNECT_MAX_MS between tries.
// Every WIFI_RADIO_RESET_MS of being offline the WiFi radio is switched off and on again (a wedged driver).
#define WIFI_RECONNECT_FIRST_MS 2000
#define WIFI_RECONNECT_MAX_MS 30000
#define WIFI_RADIO_RESET_MS (5UL * 60 * 1000)

// Wokwi build only (USE_WOKWI_WIFI): a simulator has no phone to join the
// portal, so it connects straight to Wokwi's open simulated network.
#define WOKWI_WIFI_SSID "Wokwi-GUEST"
#define WOKWI_WIFI_PASSWORD ""
#define WIFI_CONNECT_TIMEOUT_MS 15000

// ---- Power / brownout ----
// A brownout reset means the 3.3 V rail dipped below the chip's threshold, usually when the servo
// starts, the speaker plays and the WiFi radio transmits at the same moment. These two settings
// lower the chip's own peak current; they do not replace a separate servo supply and a bulk
// capacitor (470-1000 uF) next to the ESP32.
// CPU_FREQ_MHZ: 80, 160 or 240. WiFi needs at least 80. 160 draws clearly less than 240; the
// display (SPI on the 80 MHz APB clock) and the servo PWM are not affected by it.
#define CPU_FREQ_MHZ 160
// WIFI_TX_POWER: a wifi_power_t value, e.g. WIFI_POWER_19_5dBm (the default of the core),
// WIFI_POWER_15dBm, WIFI_POWER_11dBm, WIFI_POWER_8_5dBm. Lower = shorter range: if the clock starts
// losing the router or the update/weather TLS requests fail more often, go one step up.
#define WIFI_TX_POWER WIFI_POWER_11dBm

// ---- NTP ----
#define NTP_SERVER "pool.ntp.org"
#define NTP_RESYNC_INTERVAL_MS (6UL * 60 * 60 * 1000) // resync every 6h

// ---- Settings page (web_ui.cpp) ----
// Open http://deskclock.local/ from a phone on the same WiFi to change the
// alarm time, volume, city and timezone. The values below (alarm, volume,
// city/coordinates, timezone) are only the FACTORY DEFAULTS: once you save
// something from the page, the saved value in flash wins.
#define WEB_HOSTNAME "deskclock" // -> deskclock.local
// Login of the settings page (HTTP Basic auth: the browser asks once and remembers it). "" as the password turns the
// login off and leaves the page open to anyone on your WiFi. 8 or more characters. CHANGE IT - the default is public.
// (HTTP is not encrypted: the login protects against other people on your WiFi using the page, not against someone
// who can read the WiFi traffic.)
#define WEB_UI_USER "admin"
#define WEB_UI_PASSWORD "deskclock-admin"
// Brute-force brake: after WEB_UI_MAX_FAILS wrong logins in a row the page answers "429" for WEB_UI_LOCK_SEC seconds.
#define WEB_UI_MAX_FAILS 5
#define WEB_UI_LOCK_SEC 60

// Default timezone: POSIX rule, so DST is handled automatically. Iran has had
// no DST since 2022, hence a fixed +3:30. Other examples:
//   Germany  "CET-1CEST,M3.5.0,M10.5.0/3"     US Eastern "EST5EDT,M3.2.0,M11.1.0"
#define DEFAULT_TZ_NAME "Asia-Tehran" // id used by the web page's dropdown
#define DEFAULT_TZ_POSIX "<+0330>-3:30"

// ---- Input debounce ----
#define TOUCH_DEBOUNCE_MS 50     // rotary push button (mechanical contact bounce)
#define TOUCH_PAD_DEBOUNCE_MS 30 // TTP223 touch pad (clean output, only filters noise)

// ---- Touch pad (TTP223): Pet + Snooze ----
// While the alarm is SNOOZED, holding the pad for ALARM_LONG_PRESS_MS switches the alarm off
// (a tap is still a normal pet). 0 = the pad never switches off a snoozed alarm: holding it
// purrs as usual and the alarm is then switched off from the web page (or by using up the snoozes).
#define PAD_HOLD_DISMISSES_SNOOZE 1

// ---- Rotary encoder (KY-040): pages ----
// Turn clockwise: Clock -> Date -> Weather -> Clock; counter-clockwise goes the other way.
// On the Weather page the knob first SCROLLS the page (see "Weather page: one scrollable page" below); only a turn
// at its top / bottom edge moves on to the previous / next page.
// Push: back to the clock. HOLD the push button for MODE_LONG_PRESS_MS: diagnostics page.
// ROTARY_REVERSE 1 swaps the two turn directions (if your module / wiring turns out mirrored).
#define ROTARY_REVERSE 0
// KNOB_DEBUG 1 = Serial log of the knob push (pushed / held / released) and of why the quick menu closes.
#define KNOB_DEBUG 1
// KNOB_PUSH_AFTER_TURN_MS: a knob push that starts less than this long after a turn is ignored (fast turning makes the
// shaft wobble and the push contact closes by itself; it used to leave the quick menu). 0 = off.
#define KNOB_PUSH_AFTER_TURN_MS 250
// A turn that closes a visible reminder is used up; the rest of that turn is ignored for this long
// so it doesn't also flip the page.
#define ROTARY_REMINDER_IGNORE_MS 300

// ---- Pages: rotary encoder and automatic return to the clock ----
// Turn the knob: Clock -> Date -> Weather -> Clock. The diagnostics page is NOT in that
// cycle: HOLD the knob's push button for MODE_LONG_PRESS_MS to open it (hold again to leave).
// With no input for DISPLAY_RETURN_MS on the Date / Weather page, or
// DIAG_RETURN_MS on the diagnostics page, the display goes back to the clock.
// 0 = stay where you left it. (Turning the knob counts as input, so scrolling the weather page keeps it open.)
#define MODE_LONG_PRESS_MS 1000
// While the knob button is held, a small ring fills on the face and completes exactly when the
// diagnostics page opens. It appears after MODE_HOLD_RING_DELAY_MS so a normal tap
// never flashes it. 0 = no ring.
#define MODE_HOLD_RING 1
#define MODE_HOLD_RING_DELAY_MS 250
static_assert(MODE_HOLD_RING_DELAY_MS < MODE_LONG_PRESS_MS, "ring delay must be shorter than the long press");
#define DISPLAY_RETURN_MS 45000
#define DIAG_RETURN_MS 15000

// ---- Hidden credits (easter egg, display_credits.cpp) ----
// Tap the touch pad EGG_CREDITS_TAPS times in a row (at most EGG_CREDITS_TAP_GAP_MS between two taps) while the
// diagnostics page is open: the credits scroll by and the little eyes read them. A tap during the credits skips
// them. The pad does not pet while the diagnostics page is open (the taps would only inflate the pet statistics).
//   EGG_CREDITS_ENABLED  0 = removed
//   EGG_CREDITS_SPEED    scroll speed in px per second on the 128 px display (scaled up on bigger ones)
//   EGG_CREDITS_AUTHOR   the name shown under "made by" (about 18 characters fit)
#define EGG_CREDITS_ENABLED 1
#define EGG_CREDITS_TAPS 5
#define EGG_CREDITS_TAP_GAP_MS 1200
#define EGG_CREDITS_SPEED 28
#define EGG_CREDITS_AUTHOR "AmirHosseinHasoomi"
static_assert(EGG_CREDITS_TAPS >= 2, "EGG_CREDITS_TAPS must be at least 2");

// ---- Special minutes (easter eggs, display_moments.cpp) ----
// Once a day, if the clock page is up and the eyes are awake and idle when the minute arrives:
//   11:11  a shooting star crosses the face, the eyes follow it, close and "make a wish"
//   12:34  the eyes look down and read the digits from left to right, the digits glow once
//   13:37  sunglasses drop onto the eyes ("deal with it"), a glint runs over the lenses, they lift off again
//   15:14  the eyes look up, "pi = 3.14159" is typed above them
// A pet reaction or an alarm cuts a moment short (it can start again while the minute lasts).
//   EGG_MOMENTS_ENABLED  0 = removed
//   EGG_MOMENTS_DEMO     1 = wish, 2 = digits, 3 = sunglasses, 4 = pi: play that one every ~25 s, at any time
//                        (to try it out, also in Wokwi); 0 = only at the real minutes
#define EGG_MOMENTS_ENABLED 1
#define EGG_MOMENTS_DEMO 0

// ---- Full-screen pages ----
// Only the clock page shows the face (eyes). The Date and Weather pages use the whole screen:
// the two cards are drawn as ONE page (the 3 px gap between them gets the page background).
//   CALENDAR_WEEK_START  first day of the week in the Date page's month calendar: 0 = Sunday, 1 = Monday, 6 = Saturday
#define CALENDAR_WEEK_START 6
static_assert(CALENDAR_WEEK_START >= 0 && CALENDAR_WEEK_START <= 6, "CALENDAR_WEEK_START must be 0-6");

// ---- RGB LED (rgb_led.cpp; pins in pins.h) ----
//   RGB_LED_ENABLED       0 = no LED code at all
//   RGB_LED_COMMON_ANODE  1 = long leg to 3V3 (the pin sinks current, LOW = lit); 0 = common cathode (long leg to GND)
//   RGB_LED_MAX_PCT       overall brightness cap in % (1-100). A 3 mm / 5 mm LED is very bright indoors: 30-40 is plenty
//   RGB_LED_BOOT_TEST     what the LED does at power-on:
//                           3 = START-UP PROGRESS: dim blue while the clock starts, blue pulsing = looking for the WiFi,
//                               cyan pulsing = connected, waiting for the real time (NTP), one green flash = ready.
//                               Gives up quietly after RGB_LED_BOOT_GIVEUP_S seconds (no WiFi: the normal blinks take over).
//                           2 = the robot "opens its eyes": warm white fades up, one blink, settles (about 1.7 s)
//                           1 = red, green, blue for 0.25 s each (wiring check: wrong order = swapped wires)
//                           0 = nothing
//   RGB_LED_IDLE_MODE     (first value; later set on the settings page) what the LED does while nothing else is going on:
//                           0 = off
//                           1 = a steady colour (RGB_LED_IDLE_R/G/B, 0-255)
//                           3 = THE ROBOT'S OWN COLOUR: warm white that breathes slowly (slower and softer at night)
//                           2 = WEATHER AMBIENT: colour of the temperature outside (violet < -10, blue 0, cyan 10, green 18,
//                               yellow 24, orange 30, red 38+), breathing slowly in rain / snow, quicker in a thunderstorm.
//                               Without a fresh weather reading it shows the steady colour of mode 1.
//   RGB_LED_IDLE_PCT      brightness of the idle colour by day, % (0 = off)
//   RGB_LED_IDLE_NIGHT_PCT same at night (from sunset to sunrise); 3 = a faint glow, 0 = off at night
//   RGB_LED_SUNRISE_MIN   minutes before the alarm during which the LED slowly brightens (red -> orange -> warm white),
//                         on the alarm's days, also at night; 0 = off. At the alarm time the red flashing takes over.
//   RGB_LED_SUNRISE_PCT   its maximum brightness, %
//   RGB_LED_SHOW_WIFI     1 = amber double blink every 3 s while the WiFi has been gone for RGB_LED_WIFI_LOST_S seconds
//   RGB_LED_SHOW_UPDATE   1 = one green pulse every 8 s while a firmware update is waiting for you on the settings page
//   (blinks for WiFi / update are not shown at night)
#define RGB_LED_ENABLED 1            // 0 = no LED code at all (the web page can then not switch it on)
#define RGB_LED_DEFAULT_ENABLED true // first value of the web page's on / off switch
#define RGB_LED_COMMON_ANODE 1
#define RGB_LED_MAX_PCT 40
#define RGB_LED_BOOT_TEST 3
#define RGB_LED_BOOT_GIVEUP_S 90
#define RGB_LED_IDLE_MODE 3
#define RGB_LED_IDLE_R 0
#define RGB_LED_IDLE_G 20
#define RGB_LED_IDLE_B 40
#define RGB_LED_IDLE_PCT 25
#define RGB_LED_IDLE_NIGHT_PCT 3
#define RGB_LED_SUNRISE_MIN 10
#define RGB_LED_SUNRISE_PCT 100
#define RGB_LED_SHOW_WIFI 1
#define RGB_LED_WIFI_LOST_S 30
#define RGB_LED_SHOW_UPDATE 1
#define RGB_LED_DEBUG 0 // 1 = Serial log lines "RGB LED: ..." (task started, alarm on / off)
#define RGB_LED_PWM_FREQ 5000
#define RGB_LED_PWM_CHANNEL0 12 // LEDC channels 12, 13, 14. Keep them away from the servo (it takes the first free channel, 0 upward)
                                // and from the backlight PWM (8); channel pairs share a timer, so 12 / 13 / 14 never share one with them
static_assert(RGB_LED_MAX_PCT >= 1 && RGB_LED_MAX_PCT <= 100, "RGB_LED_MAX_PCT must be 1-100");

// ---- Servo angles ----
#define SERVO_REST_ANGLE 90
#define SERVO_PET_ANGLE 130
#define SERVO_ALERT_ANGLE 60

// ---- Weather (Open-Meteo — free, no API key) ----
// Default location (changeable from the settings page): Tehran
#define WEATHER_CITY_NAME "Tehran"
#define WEATHER_LATITUDE "35.6892"
#define WEATHER_LONGITUDE "51.3890"
#define WEATHER_REFRESH_INTERVAL_MS (15UL * 60 * 1000) // refresh every 15 min
// A reading older than this is shown as "stale" (dimmed + age, e.g. "Clear 3h ago").
// Two missed refreshes: a normal schedule never gets there, an offline clock does.
// ---- Weather page: ONE scrollable page ----
// The same request that fetches the temperature also brings today's high / low, humidity, wind and the next
// hours' temperature and chance of rain. The weather page is a single tall page: "now" (icon, big temperature,
// high / low, feels like, humidity, wind, chance of rain) with the "forecast" (hourly bars, sunrise, sunset, UV,
// pressure) continuing below it. Turn the knob to scroll down / up.
// 0 = only the big temperature, as before (nothing to scroll).
#define WEATHER_DETAILS_ENABLED 1
#define WEATHER_WIND_ARROW_DOWNWIND 1 // wind arrow points where the wind blows TO (1, like weather maps) or where it comes FROM (0)
#define WEATHER_BARS 6                // hours shown as bars, starting with the current hour (2-8; 8 is a bit crowded on the 128 px display)
#define WEATHER_BAR_RAIN_PCT 50       // an hour with at least this chance of rain is marked blue
static_assert(WEATHER_BARS >= 2 && WEATHER_BARS <= 8, "WEATHER_BARS must be 2-8");

// ---- Weather page: scrolling, growing bars, rolling temperature ----
// WEATHER_SCROLL_STEPS:         knob clicks from the top of the page to its bottom (1-8). Fewer = bigger jumps.
// WEATHER_SCROLL_EASE_MS:       how softly the page glides to its new position (smaller = snappier, 0 = jumps).
// WEATHER_SCROLL_EDGE_PAUSE_MS: at the top / bottom edge the knob only moves on to the previous / next page after it
//                               was still for this long, so spinning fast does not fly right past the weather page.
//                               0 = the very next click moves on.
// WEATHER_SCROLLBAR:            thin position bar at the right edge while the page can scroll.
// WEATHER_BARS_GROW:            when the hourly bars scroll into view they grow up from the baseline, one after the
//   other (STAGGER = delay between neighbouring bars).
// WEATHER_TEMP_ROLL:            when the big temperature differs from what was on screen the last time it was
//   drawn (a new reading, also one that arrived while another page was showing), the digits that
//   changed roll - upward when it got warmer, downward when colder. The first reading after boot
//   just appears. Needs the info-panel sprite.
// Set the effects (SCROLLBAR / GROW / ROLL) to 0 to turn them off.
#define WEATHER_SCROLL_STEPS 4
#define WEATHER_SCROLL_EASE_MS 70
#define WEATHER_SCROLL_EDGE_PAUSE_MS 350
#define WEATHER_SCROLLBAR 1
#define WEATHER_BARS_GROW 1
#define WEATHER_BARS_GROW_MS 420
#define WEATHER_BARS_STAGGER_MS 60
#define WEATHER_TEMP_ROLL 1
#define WEATHER_TEMP_ROLL_MS 450
static_assert(WEATHER_SCROLL_STEPS >= 1 && WEATHER_SCROLL_STEPS <= 8, "WEATHER_SCROLL_STEPS must be 1-8");

#define WEATHER_STALE_MS (2UL * WEATHER_REFRESH_INTERVAL_MS)

// ---- Audio (JQ6500-16P onboard flash, UART2 @ 9600) ----
#define AUDIO_BAUD 9600
#define AUDIO_VOLUME 30       // default volume of the pet/touch sound, 0-30 (changeable from the settings page)
#define AUDIO_ALARM_VOLUME 30 // default volume of the ALARM, 1-30 (changeable from the settings page).
                              // Separate from the pet volume. Minimum 1: an alarm can't be set to silent.
// Anti-jam guards for the JQ6500 (it locks up or ignores commands when frames arrive too fast):
#define AUDIO_MIN_CMD_GAP_MS 60   // minimum pause between two serial frames sent to the module
#define AUDIO_SETTLE_MS 60        // wait after pause / volume before the next command
#define AUDIO_MIN_PLAY_GAP_MS 250 // pet/preview/yawn plays closer together than this are dropped (the alarm is never dropped)
#define AUDIO_FILE_COUNT 14       // how many clips are on the module (the test-sound endpoint accepts 1..this)

// File index = upload order into the module's onboard flash, starting at 1.
//   01_alarm_soft     02_alarm_main    03_pet_chirp     04_alarm_melodic  05_alarm_loud
//   06_pet_boing      07_pet_blips     08_yawn_servo    09_hour_chime     10_boot_blip
//   11_ui_on          12_ui_off        13_tick_tock     14_ui_error
// The module's K1..K5 pins play files 1..5, so the sound wired to K3 is file 3 (pet_chirp).
// If a clip plays one off from what you expect, change the index below.
#define SOUND_INDEX_PET 3   // pet/touch reaction = the K3 sound
#define SOUND_INDEX_ALARM 2 // default alarm tone (changeable from the settings page) — played on repeat while the alarm rings

// Clips the settings page offers as alarm tones (only the real alarm clips, not pet/UI sounds).
#define ALARM_SOUND_LIST {1, 2, 4, 5}

// ---- Extra sound clips (0 = not on the module, stays silent) ----
//   PET_B / PET_C: two more versions of the touch chirp, so it does not repeat (0 = only SOUND_INDEX_PET)
//   YAWN: every yawn          CHIME: the "ding" at the top of the hour          BOOT: short sound after waking up
// All of them go through audio_play_gentle(): at night they follow AUDIO_NIGHT_PET_VOLUME (silent by default).
#define SOUND_INDEX_PET_B 6
#define SOUND_INDEX_PET_C 7
#define SOUND_INDEX_YAWN 0      // set to 8 if you upload the yawn_servo clip to the module
#define SOUND_INDEX_SNEEZE 0    // the sneeze (idle life); 0 = silent. Set it to the index of a clip you upload yourself
#define SOUND_INDEX_FLY 0       // the fly buzzing in / away (idle life); 0 = silent. Set it to the index of a clip you upload yourself
#define SOUND_INDEX_FLY_SHAKE 0 // the head shake when the fly sits on his nose; 0 = silent
#define SOUND_INDEX_HICCUP 0    // one short "hic" per hiccup (idle life); 0 = silent. Set it to the index of a clip you upload yourself
#define SOUND_INDEX_CHIME 0     // hourly chime OFF (was 9 = 09_hour_chime); set back to 9 to re-enable
#define SOUND_INDEX_BOOT 10

// UI beeps (not wired to any feature yet — use these numbers when you add them):
#define SOUND_INDEX_UI_ON 11    // feature switched on
#define SOUND_INDEX_UI_OFF 12   // feature switched off
#define SOUND_INDEX_TICK 13     // tick-tock
#define SOUND_INDEX_UI_ERROR 14 // error / rejected action

// ---- Alarm ----
// Default alarm time (changeable from the settings page), local time of the
// configured timezone.
#define ALARM_ENABLED 1      // 0 = never ring
#define ALARM_HOUR 7         // 0-23
#define ALARM_MINUTE 30      // 0-59
#define ALARM_DAYS_MASK 0x7F // default days it rings (changeable from the settings page):
                             // bit0 = Sunday, bit1 = Monday ... bit6 = Saturday; 0x7F = every day
#define ALARM_SNOOZE_MIN 5   // touch pad while ringing = silence for this long, then ring again
#define ALARM_AUTO_OFF_MIN 3 // nobody pressed anything: stop by itself after this long
                             // (no more rings until the next day's alarm time)
#define ALARM_GRACE_MIN 10   // missed-alarm catch-up: if the clock was busy (test ring, snooze),
                             // rebooting or not yet synced at the alarm minute, it still rings
                             // when this is up to this many minutes late - once per day, and
                             // never after the alarm already rang. 0 = only in the exact minute

// How to switch the alarm OFF completely (not just snooze it):
//   * hold the touch pad for ALARM_LONG_PRESS_MS (works while it rings AND while it
//     is snoozed - a short touch snoozes at once, holding on turns it off), or
//   * use up all the snoozes: after ALARM_MAX_SNOOZES snoozes the next touch ends the alarm.
// The next day's alarm is not affected either way.
#define ALARM_LONG_PRESS_MS 1000 // hold time for "off"
#define ALARM_MAX_SNOOZES 3      // 0 = unlimited snoozes

// Bell icon + alarm time at the bottom-left of the clock page, shown while the
// alarm is switched on (red and flashing while it rings). 0 = no indicator.
#define ALARM_ICON_ENABLED 1

// ---- Face background scene ----
// The area behind the eyes follows the weather and the time of day: sun / moon,
// drifting clouds, rain, snow, fog, lightning, stars. Everything is drawn dim so
// the eyes stay the focus. 0 = back to the plain twinkling stars.
#define SCENE_ENABLED 1
// Sky gradient behind the eyes: darker at the top, a soft glow of the accent colour toward the
// bottom edge (the horizon). The glow is strongest at dawn / dusk and weaker under clouds, rain
// and fog. 0 = flat background as before.
#define SCENE_SKY_GRADIENT 1
#define SCENE_SKY_TOP_DARKEN 0.60f // 0 = the top has the background colour, 1 = black
#define SCENE_SKY_GLOW_SCALE 1.0f  // multiplies the horizon glow (0 = only the darker top)
// The sun (by day) and the moon (by night) travel across the sky: they rise on the left, climb to
// the top in the middle of the day / night and set on the right, following the real sunrise and
// sunset. Near the horizon the sun is redder and both are dimmer. 0 = fixed in the top-left corner.
#define SCENE_SUN_ARC 1
// Day / night follow the REAL sunrise and sunset of the city set in the web page
// (see "Real sun" below). SCENE_DAY_START/END_HOUR are only the fallback when
// SUN_ENABLED is 0 or the sun times can't be computed.
#define SCENE_DAY_START_HOUR 6 // sun from this hour (inclusive) ...
#define SCENE_DAY_END_HOUR 19  // ... until this hour (exclusive), then moon/stars
// A weather reading older than this is no longer trusted for the scene (the
// background then follows only the time of day).
#define SCENE_WEATHER_MAX_AGE_MS (3UL * 60 * 60 * 1000)

// ---- Real wind on the scene ----
// The background uses the wind speed and direction of the weather reading (the same ones the
// weather page shows): clouds and fog drift with the wind - faster when it is stronger, left or
// right depending on where it blows to - and rain / snow fall at a slant.
// The scene is a side view with the screen's right edge = east, so a west wind blows the clouds to
// the right, an east wind to the left. A pure north / south wind has no sideways part: clouds then
// only crawl (and rain falls straight). Changes of the wind are blended over SCENE_WIND_SMOOTH_MS.
// Without a (recent) reading, or without a direction, clouds drift gently to the right as before.
// 0 = no wind effect: gentle drift to the right, rain and snow fall straight.
#define SCENE_WIND_ENABLED 1
#define SCENE_WIND_MAX_KMH 60.0f          // at / above this the wind looks as strong as it gets
#define SCENE_WIND_CLOUD_CALM_PXS 4.0f    // cloud speed in calm air, px/s on the 128 px display
#define SCENE_WIND_CLOUD_PXS_PER_KMH 0.7f // ... plus this much per km/h (up to SCENE_WIND_MAX_KMH)
#define SCENE_WIND_RAIN_MAX_SLANT 1.0f    // rain at maximum wind: sideways px per px fallen (1.0 = 45 deg)
#define SCENE_WIND_SNOW_MAX_SLANT 2.0f    // snow is lighter, so it is blown further sideways
#define SCENE_WIND_SMOOTH_MS 3000         // a change of wind is blended in over about this long
#define SCENE_WIND_FALLBACK_KMH 10.0f     // drift speed while no wind is known

// ---- Real sun (sunrise / sunset) ----
// Sunrise and sunset are computed on the chip from the saved latitude / longitude,
// today's date and the timezone (NOAA formulas, no internet). They drive:
//   - the face background (sun by day, moon + stars by night),
//   - the colour theme (dawn at sunrise, dusk at sunset, see THEME_*_H below),
//   - night mode (dim backlight, muted pet sound, sleepy eyes).
// 0 = back to the fixed hours in this file.
#ifndef SUN_ENABLED
#define SUN_ENABLED 1
#endif

// Moon phase: the night sky shows the real phase (new, crescent, quarter, gibbous,
// full), computed from the date, mirrored for the southern hemisphere. 0 = the
// old fixed crescent.
#define MOON_PHASE_ENABLED 1

// ---- Page transition ----
// Turning the knob slides the new page in from the right over the old one
// instead of swapping instantly. Only between clock / date / weather (the
// diagnostics page switches instantly). 0 = instant swap.
#define TRANSITION_ENABLED 1
#define TRANSITION_MS 220

// ---- Cards ----
// The face and the info panel are two rounded cards on a darker frame instead of one hard
// 55/45 split. Sizes are in px on the 128 px wide display and scale with the screen like
// everything else (u()).
//   CARD_MARGIN       frame around the cards (left / right / top / bottom)
//   CARD_GAP          frame between the two cards
//   CARD_RADIUS       corner radius (the corners are cut with a small mask after each push)
//   CARD_FACE_FRAC    share of the height left after margins and gap that goes to the face card
//   CARD_FRAME_DARKEN frame colour = the card background darkened by this much (1 = black)
#define CARD_MARGIN 4
#define CARD_GAP 3
#define CARD_RADIUS 8
#define CARD_FACE_FRAC 0.55f
#define CARD_FRAME_DARKEN 0.78f

// ---- Emotional eye colour ----
// The eyes' time-of-day colour is mixed with the colour of the current feeling through a
// spring (emoTint): love = pink #FF5C93, anger = red, sleepy = washed-out and dark,
// cold = icy blue. 0 = eyes follow only the time of day, as before.
#define EMO_TINT_ENABLED 1

// ---- Ambient FX (kept sparse on purpose, more would look busy) ----
// AMBIENT_MOTES: tiny specks that slowly rise through the face card at night (3-5).
//   AMBIENT_MOTE_TINT is how far a speck is pulled toward the accent colour (0.15 = faint).
// AMBIENT_SUNRISE_FLASH: when the sun comes up (night -> day, seen live), the horizon glow
//   flashes warm for AMBIENT_SUNRISE_FLASH_MS; PEAK is the strongest mix (0..1).
// 0 = no ambient FX at all.
#define AMBIENT_FX 1
#define AMBIENT_MOTES 4
#define AMBIENT_MOTE_TINT 0.15f
#define AMBIENT_SUNRISE_FLASH_MS 2400
#define AMBIENT_SUNRISE_PEAK 0.55f
static_assert(AMBIENT_MOTES >= 3 && AMBIENT_MOTES <= 5, "AMBIENT_MOTES must be 3-5");

// ---- Behaviours (display_persona.cpp) ----
// BOOT: ~1.9 s wake-up (black, a thin line grows, the lids open, left / right / centre, blink).
// SLEEP: when night falls the lids sink over SLEEP_RAMP_MS, two yawns, then closed eyes + Zs; every
//   SLEEP_DREAM_MIN_S..MAX_S a lid twitch or a small dream bubble. A touch wakes him: eyes open,
//   SLEEP_FROWN_MS of frown, then the smile; he stays up SLEEP_STAY_AWAKE_S before dozing off again.
// CHIME: at the top of the hour the eyes look at the digits (CHIME_LOOK_Y: +1 = down, where the clock card is),
//   widen once, and the digits flash. Silent at night.
// PRE_ALARM: the last PRE_ALARM_S seconds before the alarm: quick glances at the bell, a slight shiver.
// SULK: after the "that's enough!" face he turns away for SULK_MS; the first touch afterwards gets a small apology.
// MICRO: peek-a-boo, bored eye roll, squint in bright light - one every MICRO_MIN_S..MICRO_MAX_S while idle.
// SKY_LOOK_PERCENT: share of random idle looks that go to the sun / moon.
#define SLEEP_RAMP_MS 20000
#define SLEEP_FROWN_MS 800
#define SLEEP_STAY_AWAKE_S 180
#define SLEEP_DREAM_MIN_S 40
#define SLEEP_DREAM_MAX_S 90
#define CHIME_LOOK_Y 1.0f
#define PRE_ALARM_S 60
#define SULK_MS 120000UL
#define MICRO_MIN_S 60
#define MICRO_MAX_S 150
#define SKY_LOOK_PERCENT 10

// ---- Idle life (display_persona.cpp, servo_ctrl.cpp) ----
// More small things he does by himself while nothing else is going on (daytime, no reaction showing). They share the
// MICRO_MIN_S..MICRO_MAX_S rhythm with peek-a-boo / eye roll / squint:
//   THINK:  "hmm" - looks up and to the right, three dots bounce, half the time an "oh!" at the end.
//   GLANCE: looks down at the digits for a moment and they glow once, as if checking the time.
//   FLY:    a small fly buzzes in from one side, loops around and leaves on the other. The eyes follow it and, with
//           IDLE_FLY_HEAD, the head turns a little (SERVO_LOOK_DEG at most; SERVO_LOOK_DIR = -1 if it turns the wrong way).
//   FLY_LAND: a variant of FLY (IDLE_FLYLAND_PERCENT % of the fly picks): the fly lands between the eyes, they cross
//           (IDLE_FLYLAND_CROSS = how far each eye moves towards the middle, as a fraction of the eye radius; keep it
//           below ~0.9 or they touch), he shakes his head (IDLE_FLYLAND_SHAKE_DEG degrees each way through servo_look(),
//           0 or IDLE_FLYLAND_HEAD 0 keeps the head still) and the fly is gone. IDLE_FLYLAND_MS is the whole act (the
//           phases scale with it; keep >= 6000 so the head can keep up). Sounds: SOUND_INDEX_FLY (buzz when it arrives
//           and when it takes off) and SOUND_INDEX_FLY_SHAKE (the shake); 0 = silent.
//   YAWN:   in the last IDLE_YAWN_EVENING_MIN minutes before night mode he yawns every IDLE_YAWN_MIN_MIN..MAX_MIN minutes;
//           and if you wake him at night he yawns once IDLE_YAWN_LATE_S seconds after the touch if you keep him up.
//   SNEEZE: "ah ... ah ... choo!": the eyes squint and look up twice, then the burst - eyes shut, a kick, a small spray,
//           the head snaps to one side - and an embarrassed sideways glance. It is a rare pick among the idle acts:
//           IDLE_SNEEZE_PERCENT is the chance (in %) each time one is due, IDLE_SNEEZE_WEATHER_BONUS is added when it is
//           raining / snowing or cold (REACT_COLD_C). IDLE_SNEEZE_MS is the whole act (the phases scale with it).
//           IDLE_SNEEZE_HEAD 0 keeps the head still. Sound: SOUND_INDEX_SNEEZE.
//   HICCUP: 3-4 small hops of the eyes upwards, each with a "hic" beside the face (alternating sides), a tiny jolt of the
//           head and, if you set SOUND_INDEX_HICCUP, a short sound; at the end the eyes look surprised. It is a rare pick:
//           IDLE_HICCUP_PERCENT is the chance (in %) each time an idle act is due. IDLE_HICCUP_HEAD 0 keeps the head still,
//           IDLE_HICCUP_HEAD_DEG is the size of the jolt in degrees (it moves through servo_look(), so it never exceeds
//           SERVO_LOOK_DEG). To see it quickly while testing: IDLE_HICCUP_PERCENT 100 and MICRO_MIN_S / MICRO_MAX_S 5.
// Set a switch to 0 to remove that behaviour.
#define IDLE_THINK_ENABLED 1
#define IDLE_GLANCE_ENABLED 1
#define IDLE_FLY_ENABLED 1
#define IDLE_FLY_MS 6500
#define IDLE_FLY_HEAD 1
#define IDLE_FLYLAND_PERCENT 35 // % of the fly visits where the fly lands between the eyes (0 = never)
#define IDLE_FLYLAND_MS 8200
#define IDLE_FLYLAND_HEAD 1
#define IDLE_FLYLAND_SHAKE_DEG 9
#define IDLE_FLYLAND_CROSS 0.80f
#define SERVO_LOOK_DEG 14
#define SERVO_LOOK_DIR 1
#define IDLE_YAWN_ENABLED 1
#define IDLE_YAWN_EVENING_MIN 0 // 0 = no yawns before EYES_DROWSY_START_HOUR (eyes stay "daytime" until then)
#define IDLE_YAWN_MIN_MIN 12
#define IDLE_YAWN_MAX_MIN 26
#define IDLE_YAWN_LATE_S 25
#define IDLE_SNEEZE_ENABLED 1
#define IDLE_SNEEZE_PERCENT 5
#define IDLE_SNEEZE_WEATHER_BONUS 10
#define IDLE_SNEEZE_MS 2800
#define IDLE_SNEEZE_HEAD 1
#define IDLE_HICCUP_ENABLED 1
#define IDLE_HICCUP_PERCENT 6
#define IDLE_HICCUP_HEAD 1
#define IDLE_HICCUP_HEAD_DEG 3

// ---- Servo motion ----
// Visible movements are eased in SERVO_STEP_MS steps instead of jumping, and start SERVO_FOLLOW_DELAY_MS after
// the eyes reacted (the head follows the eyes). SERVO_TILT_DEG: head tilt for the raised-eyebrow / sorry faces.
#define SERVO_STEP_MS 20
#define SERVO_FOLLOW_DELAY_MS 120
#define SERVO_TILT_DEG 10

// ---- Clock digit effects ----
// DIGIT_ANIM: when a clock digit changes, the old one slides up and fades out while
//             the new one rises from below (only the digits that actually change).
// GLOW:       faint halo around every lit 7-segment digit.
// COLON_PULSE: the colon dots breathe softly instead of blinking on/off.
// Set any of them to 0 to turn that effect off.
#define CLOCK_DIGIT_ANIM 1
#define CLOCK_DIGIT_ANIM_MS 380
#define CLOCK_GLOW 1
#define CLOCK_COLON_PULSE 1
#define CLOCK_COLON_PERIOD_MS 1600 // one full "breath" of the colon

// ---- Eye expressions & reactions ----
// Idle eyes sometimes wink, yawn (mostly at night) or get startled, and they react
// to the situation: worried when WiFi has been gone for a while, sad in rain,
// startled by lightning, sweating when hot, shivering when cold.
// 0 = only the plain blinking/looking-around eyes.
#define EXPR_ENABLED 1
#define EXPR_MIN_GAP_MS 12000 // a random idle expression every MIN..MAX ms
#define EXPR_MAX_GAP_MS 30000
// Temperature faces are graded (weather_mood.h / weather_mood.cpp): the face starts at REACT_HOT_C / REACT_COLD_C with
// a mild version (drooping lids / squeezed eyes) and grows to the full one at REACT_HOT_FULL_C / REACT_COLD_FULL_C
// (sweat drop, stronger shiver). A face that has started only ends REACT_TEMP_HYST_C degrees on the other side, so a
// temperature hovering around the limit does not make it flicker. REACT_TEMP_MIN_K = how strong the mild start is (0..1).
#define REACT_HOT_C 29               // at or above (deg C): the "warm" face starts
#define REACT_HOT_FULL_C 37          // ... and is at its full strength here
#define REACT_COLD_C 6               // at or below (deg C): the "cold" face starts
#define REACT_COLD_FULL_C -5         // ... and is at its full strength here
#define REACT_TEMP_HYST_C 2          // degrees of margin before a started hot / cold face ends again
#define REACT_TEMP_MIN_K 0.25f       // strength at the start of the range
#define REACT_OFFLINE_DELAY_MS 20000 // WiFi down this long -> worried eyes

// Strong wind (weather_mood.h): from REACT_WIND_KMH the face starts to squint and glance sideways (a mild version),
// at REACT_WIND_FULL_KMH it is at full strength (tight eyes, gust streaks). Like heat / cold it has a hysteresis:
// once started it only ends REACT_WIND_HYST_KMH below the limit. 0 = no wind face. (A gale is also what makes the
// weather page arrow / the clouds move fast; this is only the face.)
#define REACT_WIND_KMH 40
#define REACT_WIND_FULL_KMH 75
#define REACT_WIND_HYST_KMH 8

// High UV: the sunglasses need a sky that is bright (no rain, storm or fog on the display, whatever the UV index of
// the model says) and the UV index has a hysteresis of WX_UV_HYST below WX_UV_SHADES_MIN. While the UV is high the
// idle squint in bright light also happens in any bright weather, not only at noon on a cloudless sky.
#define WX_UV_HYST 1.0f

// Pollen: at or above this level (0 none .. 4 very high, see weather.cpp) he sneezes more often (same bonus as in
// rain / cold: IDLE_SNEEZE_WEATHER_BONUS). 5 = never.
#define WX_POLLEN_SNEEZE_LEVEL 3

// Thunder at night (display_persona.cpp): while he sleeps (or is drowsy) every lightning flash of a thunderstorm can
// wake him: a flinch with wide eyes looking up for STARTLE_HOLD_MS, then the lids sink again over STARTLE_SETTLE_MS
// and he is asleep again. Not more often than STARTLE_COOLDOWN_MS (the storm has a flash every 6.5 s). Silent, and
// the head stays still (it is night). 0 = thunder does not wake him.
#define STARTLE_ENABLED 1
#define STARTLE_HOLD_MS 1300
#define STARTLE_SETTLE_MS 2200
#define STARTLE_COOLDOWN_MS 30000UL

// Weather "moments": nobody wears the same face for hours. With WX_MOMENT_ENABLED the weather faces (rain, storm,
// snow, fog, heat, cold) show only now and then: when the weather changes, and after that every GAP_MIN..GAP_MAX ms
// for DUR_MIN..DUR_MAX ms; in between the eyes are the plain idle eyes. A thunderstorm is livelier: its moments
// start at a lightning flash (but not more often than STORM_GAP) and every flash while one runs extends it.
// The worried face of a lost WiFi connection is not a mood but a warning: it stays on. 0 = the old steady faces.
#define WX_MOMENT_ENABLED 1
#define WX_MOMENT_GAP_MIN_MS 20000
#define WX_MOMENT_GAP_MAX_MS 60000
#define WX_MOMENT_DUR_MIN_MS 3000
#define WX_MOMENT_DUR_MAX_MS 5000
#define WX_MOMENT_STORM_GAP_MIN_MS 8000
#define WX_MOMENT_STORM_GAP_MAX_MS 20000
#define WX_MOMENT_STORM_DUR_MIN_MS 4000
#define WX_MOMENT_STORM_DUR_MAX_MS 6000

// The shiver of a cold day comes in bursts, like a real one: the first burst a moment after the cold face appears,
// then BURST_MIN..MAX ms of shivering (it swells and fades, a little different each time, the eyes squeeze a bit),
// a pause of GAP_MIN..MAX ms, the next burst ... until the moment is over.
// The pet reactions in heat and cold keep the same character as the idle weather faces (display_face.cpp): hot =
// relaxed arches, a warm orange blush instead of pink, a slow sweat drop at the right temple, at most one small
// warm heart; cold = the same burst shiver as the idle cold face, a pale blue blush, one heart (not two).
// PET_HOT_HEARTS / PET_COLD_HEARTS = how many hearts rise during the reaction (0 = none).
#define PET_HOT_HEARTS 1
#define PET_COLD_HEARTS 1
#define SHIVER_BURST_MIN_MS 600
#define SHIVER_BURST_MAX_MS 1100
#define SHIVER_GAP_MIN_MS 1200
#define SHIVER_GAP_MAX_MS 2800

// ---- Pet button reactions (pet.cpp decides, display.cpp draws) ----
// The Pet pad no longer always gives the same happy face. In priority order:
//   fast repeated taps ... hearts for the eyes, then dizzy, then annoyed
//   first tap of the morning ... yawn + happy; first tap after a long absence ... "missed you"
//   a rare random one ... wink with tongue / surprise + big heart
//   night ... sleepy contented eyes; rain ... one raised eyebrow, then a smile
//   hot / cold weather ... sweating / shivering happy face; anything else ... the classic happy face
//   holding the button ... purring (closed eyes, the servo trembles gently)
// Everything can be switched off from the settings page (that setting is the default below).
#define PET_REACTIONS_DEFAULT 1
#define OCCASIONS_DEFAULT 1         // yearly occasion animations (Halloween, Easter, Christmas, New Year's Eve, Valentine, Chaharshanbe Suri, Yalda, Nowruz); settings page can switch them off
#define OCC_HALLOWEEN_DAYS_BEFORE 3 // Halloween look from Oct 31 minus this many days (3 = Oct 28 .. 31)
#define OCC_VALENTINE_DAYS_BEFORE 1 // Valentine look on Feb 14 minus this many days (1 = Feb 13 .. 14, 0 = only the 14th)
#define OCC_CHRISTMAS_FROM_DAY 20   // Christmas look Dec 20 .. 26
#define OCC_NYE_FROM_HOUR 18        // New Year's Eve look from Dec 31 at this hour ...
#define OCC_NYE_UNTIL_HOUR 3        // ... until Jan 1 at this hour (the 10..1 countdown and the new year at midnight are automatic)
// Iranian occasions (Persian calendar, display_occasion.cpp + jalali.h). They win over every other occasion.
#define OCC_CHAHARSHANBE_FROM_HOUR 17 // Chaharshanbe Suri look: the Tuesday evening before the last Wednesday of Esfand, from this hour ...
#define OCC_CHAHARSHANBE_UNTIL_HOUR 2 // ... until this hour after midnight (fire, sparks, fireworks, the "jump" and the chant)
#define OCC_YALDA_FROM_HOUR 17        // Yalda (30 Azar -> 1 Dey) normally runs from the real sunset to the real sunrise;
#define OCC_YALDA_UNTIL_HOUR 7        // these hours are only used when the sun times cannot be computed (no location saved)
#define OCC_NOWRUZ_FROM_DAY 29        // Nowruz look from this day of Esfand (29 Esfand) ...
#define OCC_NOWRUZ_UNTIL_DAY 13       // ... until this day of Farvardin (13 = Sizdah Bedar, it gets its own kite / butterfly look)
#define OCC_NOWRUZ_GREETING_MIN 2     // "Nowruz mubarak <year>" plaque (+ fireworks) for this many minutes after midnight of 1 Farvardin
#define UI_SOUNDS_DEFAULT 1           // settings-page feedback beeps (clips 11/12/14); changeable from the settings page
#define PET_STREAK_GAP_MS 3000        // taps closer together than this count as one streak
#define PET_HEART_STREAK 4            // this many taps in a row -> heart eyes
#define PET_DIZZY_STREAK 12           // ... dizzy spiral eyes
#define PET_ANNOYED_STREAK 15         // ... "that's enough!" (until you pause)
#define PET_PURR_HOLD_MS 1000         // keep touching the pad this long -> purring
#define PET_PURR_MAX_MS 8000          // purring stops by itself after this (keeps the servo/supply calm)
#define PET_PURR_SERVO_DEG 3          // trembling amplitude around the rest angle while purring
#define PET_MISSED_HOURS 6            // first tap after this many hours -> "missed you"
#define PET_MORNING_FROM_H 5          // first tap of the day between these local hours -> yawn + happy
#define PET_MORNING_TO_H 11           // (exclusive)
#define PET_RARE_PERCENT 5            // chance (%) of a rare reaction instead of the usual one
#define PET_SAVE_INTERVAL_MS 60000    // pet statistics are written to flash at most this often

// ---- Bond (pet.cpp, display_persona.cpp, display_emotion.cpp) ----
// A lasting "how much does he like you" value, 0..1000 (shown as 0..100 % on the settings page), kept in flash.
//   It grows with taps (PET_BOND_TAP_GAIN each, but not during dizzy-spam), with purring (PET_BOND_PURR_GAIN) and with
//   making up after a sulk (PET_BOND_SORRY_GAIN). Taps and purring together can add at most PET_BOND_DAILY_CAP per day,
//   so one long session cannot max it out. "That's enough!" costs PET_BOND_ANNOYED_LOSS.
//   It fades when nobody pets him: nothing for the first PET_BOND_GRACE_H hours after the last tap, then
//   PET_BOND_DECAY_PER_DAY per day, never below PET_BOND_FLOOR. Needs a clock that is NTP-synced (not a time restored from flash).
//   Four levels: LONELY (< FRIENDLY_AT), FRIENDLY, FOND, DEVOTED. What changes with the level:
//     - taps in a row before dizzy / "that's enough!" (+2 FOND, +4 DEVOTED), hearts one tap sooner (DEVOTED),
//       the chance of a rare reaction (+2 FOND, +5 DEVOTED) and how long a sulk lasts (DEVOTED half, LONELY 1.5x)
//     - every PET_BOND_ACT_MIN_MIN..PET_BOND_ACT_MAX_MIN minutes while idle in daytime: LONELY sighs, FOND smiles by
//       himself, DEVOTED smiles or gets heart eyes by himself (with a little head wiggle)
//     - PET_BOND_TINT: the eyes carry a faint colour of the level all the time (pink for FOND / DEVOTED, washed out for LONELY)
//   Everything follows the "varied reactions" switch on the settings page (off = no bond changes and no effects).
#define PET_BOND_ENABLED 1
#define PET_BOND_START 400        // value of a brand-new clock (FRIENDLY)
#define PET_BOND_FLOOR 50         // it never drops below this
#define PET_BOND_TAP_GAIN 10      // per tap (1 %)
#define PET_BOND_PURR_GAIN 15     // per purring session
#define PET_BOND_SORRY_GAIN 20    // the first touch after a sulk (not limited by the daily cap)
#define PET_BOND_ANNOYED_LOSS 30  // once per "that's enough!"
#define PET_BOND_DAILY_CAP 120    // most that taps + purring can add per local day
#define PET_BOND_GRACE_H 12       // hours after the last tap before it starts to fade
#define PET_BOND_DECAY_PER_DAY 80 // then it loses this much per day (8 %)
#define PET_BOND_FRIENDLY_AT 250  // level borders (0..1000)
#define PET_BOND_FOND_AT 550
#define PET_BOND_DEVOTED_AT 800
#define PET_BOND_TINT 1         // faint eye colour for the level (0 = off)
#define PET_BOND_ACT_MIN_MIN 20 // minutes between the self-started sighs / smiles
#define PET_BOND_ACT_MAX_MIN 50

// ---- Night mode ----
// Between NIGHT_START_HOUR (inclusive) and NIGHT_END_HOUR (exclusive), local
// time, the backlight is dimmed and the pet sound is muted. The alarm
// is NOT affected: it always rings at the saved alarm volume and full brightness.
// A window that crosses midnight works too (e.g. start 23, end 6).
// (The #ifndef guards let a build flag override these, e.g. the
// esp32dev-nighttest env in platformio.ini forces "always night" for testing.)
// NIGHT_FOLLOWS_SUN 1 (needs SUN_ENABLED): night = from sunset to sunrise, and
// NIGHT_START_HOUR / NIGHT_END_HOUR below are only the fallback. Shift the edges
// with the two offsets (hours, may be negative / fractional), e.g. start 2.0 =
// night mode begins 2 h after sunset; end -0.5 = ends 30 min before sunrise.
// 0 = always use the fixed NIGHT_START_HOUR..NIGHT_END_HOUR window.
#ifndef NIGHT_FOLLOWS_SUN
#define NIGHT_FOLLOWS_SUN 1
#endif
#define SUN_NIGHT_START_AFTER_SUNSET_H 0.0f
#define SUN_NIGHT_END_AFTER_SUNRISE_H 0.0f
#ifndef NIGHT_START_HOUR
#define NIGHT_START_HOUR 0 // 00:00
#endif
#ifndef NIGHT_END_HOUR
#define NIGHT_END_HOUR 6 // up to 05:59
#endif

// ---- Eyes sleep schedule (fixed clock hours, NOT tied to sunset) ----
// The eyes behave exactly like in the daytime until EYES_DROWSY_START_HOUR. From then until
// EYES_SLEEP_START_HOUR they are drowsy (lids sink and stay half closed, two yawns). From
// EYES_SLEEP_START_HOUR until EYES_WAKE_HOUR the next morning they are fast asleep.
// (Backlight dimming, muted sound and the sky / colour theme still follow NIGHT_* above.)
#ifndef EYES_DROWSY_START_HOUR
#define EYES_DROWSY_START_HOUR 21 // 21:00
#endif
#ifndef EYES_SLEEP_START_HOUR
#define EYES_SLEEP_START_HOUR 23 // 23:00
#endif
#ifndef EYES_WAKE_HOUR
#define EYES_WAKE_HOUR 6 // 06:00 next morning
#endif
static_assert(EYES_WAKE_HOUR < EYES_DROWSY_START_HOUR && EYES_DROWSY_START_HOUR < EYES_SLEEP_START_HOUR &&
                  EYES_SLEEP_START_HOUR <= 24,
              "need EYES_WAKE_HOUR < EYES_DROWSY_START_HOUR < EYES_SLEEP_START_HOUR <= 24");

// How the backlight is dimmed at night:
//   0 = NO PWM. The pin stays steady HIGH and only its drive strength is
//       lowered (BACKLIGHT_NIGHT_DRIVE_CAP). No switching edges, so no PWM noise
//       on the display. It only dims a module whose LED pin is fed straight from
//       the GPIO; on a module with its own backlight transistor the brightness
//       will NOT change -> use 1 there.
//   1 = PWM with a smooth fade. Dims any module, but the current pulses can
//       show up as random pixels on a direct-wired backlight.
#ifndef BACKLIGHT_NIGHT_PWM
#define BACKLIGHT_NIGHT_PWM 0
#endif

// Pin drive strength: 0 = ~5 mA, 1 = ~10 mA, 2 = ~20 mA (ESP32 default), 3 = ~40 mA.
// Night too dark? raise NIGHT_DRIVE_CAP (mode 0) or BACKLIGHT_NIGHT (mode 1).
#define BACKLIGHT_DAY_DRIVE_CAP 2
#ifndef BACKLIGHT_NIGHT_DRIVE_CAP
#define BACKLIGHT_NIGHT_DRIVE_CAP 0
#endif

// ---- PWM-mode only (BACKLIGHT_NIGHT_PWM 1) ----
#define BACKLIGHT_DAY 255 // 0-255 duty
#ifndef BACKLIGHT_NIGHT
#define BACKLIGHT_NIGHT 20 // 0-255 duty; raise it if the screen is too dark at night
#endif
#define BACKLIGHT_FADE_STEP 4 // duty change per display frame (~30 fps) -> smooth fade

#define BACKLIGHT_PWM_FREQ 5000 // Hz, well above visible flicker
#define BACKLIGHT_PWM_BITS 8
#define BACKLIGHT_PWM_CHANNEL 8 // only used on arduino-esp32 2.x (ledcSetup); 3.x picks its own.
                                // 8 = low-speed group, so it never shares a timer with the servo (50 Hz)

// Pet sound volume at night, 0-30. 0 = completely silent (no command is sent).
// Any other value is capped to the saved volume.
#define AUDIO_NIGHT_PET_VOLUME 0

static inline bool isNightHour(int hour)
{
    if (NIGHT_START_HOUR <= NIGHT_END_HOUR)
        return hour >= NIGHT_START_HOUR && hour < NIGHT_END_HOUR;
    return hour >= NIGHT_START_HOUR || hour < NIGHT_END_HOUR; // crosses midnight
}

// ---- Time persistence (power loss / reset without WiFi) ----
// The last valid time is saved to flash this often. After a reset the clock
// restarts from that saved time (so the alarm still works offline) and is
// corrected by NTP as soon as WiFi is back. While running on the saved time
// the clock is BEHIND by (power-off duration + up to one save interval).
#define TIME_SAVE_INTERVAL_MS (10UL * 60 * 1000) // 10 min
#define TIME_MIN_VALID_EPOCH 1577836800UL        // 2020-01-01: anything older is "no time"

// ---- Task watchdog ----
// The display, touch, servo and alarm tasks each have to report in (every loop
// pass) within TASK_WDT_TIMEOUT_S seconds. If one of them hangs - a deadlocked
// mutex, a stuck SPI/UART call - the chip resets itself instead of sitting there
// with a dead alarm. Time and settings are in flash, so it comes back by itself
// (see the "Time persistence" block below). The WiFi-side tasks (time, weather,
// web, OTA) are deliberately NOT watched: connecting, the setup portal and an OTA
// transfer legitimately block for a long time. 0 = no watchdog.
// After a watchdog reset the Serial log starts with "Reset reason: TASK_WDT".
#ifndef TASK_WDT_ENABLED
#define TASK_WDT_ENABLED 1
#endif
// (can be raised with -D TASK_WDT_TIMEOUT_S=60: the Wokwi simulator runs the TLS handshake of the weather task so
// slowly that the idle task of core 0 is starved for more than 10 s - see env wokwi-small in platformio.ini)
#ifndef TASK_WDT_TIMEOUT_S
#define TASK_WDT_TIMEOUT_S 10
#endif
// Test only: 1 = the alarm task deliberately stops reporting in 20 s after boot, so
// you can see the reset happen. Use the esp32dev-wdttest env in platformio.ini.
#ifndef TASK_WDT_SELFTEST
#define TASK_WDT_SELFTEST 0
#endif

// ---- Servo ----
// After each movement the servo gets this long to reach its position, then it
// is detached (no holding current, no buzzing) until the next movement.
#define SERVO_SETTLE_MS 400

// ---- OTA (wireless firmware update, see ota.h / platformio.ini) ----
// Must equal the --auth=... value of env:esp32dev-ota in platformio.ini.
// CHANGE IT: "" would let anyone on your WiFi flash the clock.
#define OTA_PASSWORD "change-me-ota"

// ---- Time-of-day colour theme ----
// Background + accent colour (clock digits, accent lines, progress bars, eyes)
// follow the time of day and blend smoothly between four looks:
//   night  deep blue + cyan          (the original look)
//   dawn   warm rose + peach
//   day    bright sky blue + sunny yellow
//   dusk   ember + orange sunset
// (a short lilac twilight is blended in between night and dawn / dusk and night)
// With SUN_ENABLED the keys below are OFFSETS (hours) from today's real sunrise /
// sunset, so the dawn glow follows the sun through the seasons. The defaults give
// the old look at an equinox (sunrise ~06:00, sunset ~18:00). With SUN_ENABLED 0
// they are fixed local hours instead (the *_H_FIXED values).
// Before the clock knows the time the night look is used.
#define THEME_ENABLED 1
#define THEME_EYES 1 // 0 = keep the eyes cyan, theme only the rest
// offsets from sunrise (+) / sunset (+), in hours:
#define THEME_NIGHT_END_FROM_SUNRISE_H -1.5f // deep blue until here, then it starts warming up ...
#define THEME_DAWN_FROM_SUNRISE_H 0.5f       // ... full dawn glow ...
#define THEME_DAY_FROM_SUNRISE_H 3.0f        // ... bright day from here ...
#define THEME_DAY_TO_FROM_SUNSET_H -2.0f     // ... until here, then it turns ...
#define THEME_DUSK_FROM_SUNSET_H 0.5f        // ... orange at sunset ...
#define THEME_NIGHT_FROM_SUNSET_H 3.0f       // ... and fully deep blue again from here
// fixed local hours (0-24, increasing) used when SUN_ENABLED is 0 / sun unknown:
#define THEME_NIGHT_END_H 4.5f
#define THEME_DAWN_H 6.5f
#define THEME_DAY_FROM_H 9.0f
#define THEME_DAY_TO_H 16.0f
#define THEME_DUSK_H 18.5f
#define THEME_NIGHT_FROM_H 21.0f

// Preview: 1 = ignore the real time and replay a whole day in THEME_PREVIEW_DAY_MS
// (a colour time-lapse). Use the esp32dev-themetest env in platformio.ini.
#ifndef THEME_PREVIEW
#define THEME_PREVIEW 0
#endif
#define THEME_PREVIEW_DAY_MS 48000UL

// ---- Reminders (reminders.cpp, display_reminder.cpp; added on the settings page) ----
//   REMINDER_GRACE_MIN        a weekly reminder whose minute was missed (reboot, no clock yet) still shows this many minutes late
//   REMINDER_ONESHOT_LATE_MIN a one-time reminder shows up to this late (clock was off); older ones are dropped
//   REMINDER_SHOW_S           a reminder closes by itself after this many seconds without a button press (0 = stays)
//   SOUND_INDEX_REMINDER      clip played when one appears (0 = silent). Goes through audio_play_gentle(): pet volume,
//                             silent at night (AUDIO_NIGHT_PET_VOLUME). Can be switched off on the settings page too.
//   REMINDER_REPEATS / _S     the clip is played again this many times, every REMINDER_REPEAT_S seconds, while unanswered
//   REMINDER_FULL_BRIGHT      1 = full backlight while a reminder is up, also at night
#define REMINDER_GRACE_MIN 5
#define REMINDER_ONESHOT_LATE_MIN 720
#define REMINDER_SHOW_S 180
#define SOUND_INDEX_REMINDER 4
#define REMINDER_REPEATS 2
#define REMINDER_REPEAT_S 25
#define REMINDER_FULL_BRIGHT 1

// ---- Firmware update from GitHub Releases (update_check.cpp, "System" tab of the settings page) ----
// The clock only ever installs a release YOU confirm on the page; see docs/releasing.md.
//   UPDATE_ENABLED               1 = feature on, 0 = removed (the page then hides its update card).
//                                Always off in the Wokwi build.
//   UPDATE_REPO                  "owner/repo" of the GitHub repository whose Releases are checked.
//                                Forks: change this to your own repository.
//   UPDATE_MIN_FREE_HEAP         bytes of free heap needed before a check/install starts (TLS needs a lot)
//   UPDATE_AUTO_CHECK            1 = the clock also checks by itself (never installs by itself)
//   UPDATE_AUTO_FIRST_DELAY_MS   first automatic check this long after boot (WiFi + NTP must be ready)
//   UPDATE_AUTO_CHECK_INTERVAL_MS time between automatic checks (12 h = twice a day)
//   UPDATE_AUTO_RETRY_MS         after an automatic check that did not finish, ask again after this long
#define UPDATE_ENABLED 1
#define UPDATE_REPO "hsmamir/esp32-project"
#define UPDATE_MIN_FREE_HEAP 60000
#define UPDATE_AUTO_CHECK 1
#define UPDATE_AUTO_FIRST_DELAY_MS (5UL * 60 * 1000)
#define UPDATE_AUTO_CHECK_INTERVAL_MS (12UL * 60 * 60 * 1000)
#define UPDATE_AUTO_RETRY_MS (30UL * 60 * 1000)

// ---- Landscape UI (160 x 128, one full-screen page at a time) ----
//   LANDSCAPE_UI 1 = the new landscape design, 0 = the old portrait layout (two stacked cards)
//   DISPLAY_ROTATION  TFT rotation used by the landscape UI (1; use 3 when the panel is mounted upside down)
//   LANDSCAPE_SCENE   1 = the weather / time-of-day scene behind the eyes (the new design is plain navy)
#ifndef LANDSCAPE_UI
#define LANDSCAPE_UI 1
#endif
#ifndef DISPLAY_ROTATION
#define DISPLAY_ROTATION (LANDSCAPE_UI ? 1 : 0)
#endif
#ifndef LANDSCAPE_SCENE
#define LANDSCAPE_SCENE 0
#endif