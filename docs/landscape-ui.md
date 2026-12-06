# Landscape UI

The display is used in landscape (160 x 128). One full-screen page at a time, drawn like the clock character:
navy background, white "neon" strokes with a blue glow, pink blush accents.

| Page | How you get there |
|------|-------------------|
| Face (the eyes, home) | default; turn the knob: Face -> Clock -> Date -> Weather -> Face (counter-clockwise goes back) |
| Clock | turn the knob; style = control shade -> **Style** tile (push to cycle) |
| Date | turn the knob; weekday, big day number, month, year and a month calendar (week start = `CALENDAR_WEEK_START`) |
| Weather | turn the knob; three views, each one screen: **Now** (icon, temperature, condition, feels like / humidity / wind, the next hours with rain chance), **Next days** (7-day forecast) and **Air quality** (US AQI, PM2.5, PM10, pollen, UV, pressure). Turning steps through the views that have data (dots at the right edge show which one is up); after the last one it moves on to the next page |
| Control shade (replaces the quick menu) | push the knob: a panel slides down with the alarm, volumes, reactions, clock style, diagnostics and **System** tiles. The neon edge at the bottom is the handle: it is the last stop of the cursor (push = close) |
| First-boot setup | runs by itself the first time the clock starts and the first time after a factory reset (once WiFi is set up): **Welcome (the real face, with a greeting over it) -> Place (city = weather location + time zone) -> Volume -> Clock style (the real clock, live) -> Alarm -> All set**. Turn = change, push = next, hold = one page back (on *Welcome*: skip the setup). Everything is saved on the last page; it never comes back afterwards. Clocks that were set up before this existed do not see it. Switch it off with `-D SETUP_WIZARD_ENABLED=0` |
| Factory reset | control shade -> **System** tile -> push -> **Factory reset** row (the cursor starts on *Back*, so a push by mistake does nothing) -> push; then **hold the knob for 3 s** (`QUICK_MENU_RESET_HOLD_MS`) while the bar fills. A push or a turn cancels. Also on the settings page: *System* tab -> *Factory reset* (collapsed; the word `RESET` must be typed). It erases the whole NVS (settings, alarm, reminders, pet, boot log, saved WiFi) and restarts; the firmware stays and the WiFi setup portal opens afterwards. To change only the WiFi (nothing else erased): settings page -> *System* tab -> **Change WiFi network**, which forgets the saved network and restarts into the same portal |
| Diagnostics | hold the knob |
| Reminder | appears when one is due |

Clock styles: Simple, Analog, Minimal, Retro, LED (`src/display_clockstyles.cpp`). The chosen style is saved in NVS (`ui_state.cpp`).

Eyes: round white eyes with a dark iris and two highlights, lilac blush, a tiny mouth and neon brows, drawn procedurally (no bitmaps)
from the design sheet: happy, excited (star eyes), wink, sleepy, surprised, love, sad, angry, thinking, suspicious, worried, hot, cold, confused
(`display_face.cpp`, `display_character.cpp`). Plain navy behind them; `-D LANDSCAPE_SCENE=1` brings the weather scene back.

Build flags (platformio.ini `build_flags`):

* `-D LANDSCAPE_UI=0`    the old portrait layout (two stacked cards)
* `-D DISPLAY_ROTATION=3` panel mounted the other way round (default 1)
* `-D LANDSCAPE_SCENE=1`  weather / time-of-day scene behind the eyes
* `-D UI_STYLE=0`, `-D CHARACTER_STYLE=0` the old flat widgets / the old LED eyes

Date and Weather are drawn in `src/display_page_side.cpp` with the fonts of `include/display_fonts_pages.h` (regenerate them with
`python3 tools/make_vlw_pages.py`). They return to the home view after `DISPLAY_RETURN_MS` without input, a tap on the knob goes home at once.
The Weather page scrolls in the portrait layout (`-D LANDSCAPE_UI=0`); in landscape the same parts are separate views (see above).

Credits easter egg: tap the touch pad `EGG_CREDITS_TAPS` times quickly while the diagnostics page is open (a tap during the credits skips them).
