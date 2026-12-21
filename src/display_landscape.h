#pragma once
// display_landscape.h - the pages of the landscape UI (160 x 128, one full-screen page at a time). Each draws the
// whole screen into the one big canvas (faceCv) and pushes it. Used by display.cpp when LANDSCAPE_UI is 1.
#include "display_internal.h"

namespace disp
{
    // The clock page in the style picked in the quick menu (Simple / Analog / Minimal / Retro / LED).
    // Draws into g (the full-screen canvas); the caller pushes it.
    void drawClockScreen(TFT_eSPI &g, bool haveTime, const struct tm &ti, uint32_t now);
    // A cheap number that changes whenever drawClockScreen() would look different (so unchanged frames can be skipped).
    uint32_t clockScreenSig(bool haveTime, const struct tm &ti, uint32_t now);

    // While the alarm rings: the time in big red digits under the angry eyes (over the face).
    void drawAlarmOverlay(TFT_eSPI &g, bool haveTime, const struct tm &ti, bool flashOn);

    // The Date and Weather pages (display_page_side.cpp): the two side pages of the knob cycle
    // Face -> Clock -> Date -> Weather -> Face. mode is DisplayMode::DATE or DisplayMode::WEATHER; day = the sun is up
    // (the weather icon shows the sun or the moon). Draws into g; the caller pushes it.
    void drawSidePage(TFT_eSPI &g, DisplayMode mode, bool haveTime, const struct tm &ti, bool day, uint32_t now);
    // Like clockScreenSig(): changes whenever the page would look different (the Weather page: ten times a second, for the icon).
    uint32_t sidePageSig(DisplayMode mode, bool haveTime, const struct tm &ti, uint32_t now);

    // The PC page (display_page_pc.cpp): what the computer on the USB cable reports, see pc_link.h. It is the last page of
    // the knob cycle and exists only while the computer's data arrives. pcPageSig() changes whenever it would look different.
    void drawPcPage(TFT_eSPI &g, uint32_t now);
    uint32_t pcPageSig(uint32_t now);

    // WiFi state for the pages (display_screens.cpp): wifiLost() is true while the WiFi is down; drawWifiLostMini() draws
    // the crossed-out WiFi icon at (cx, cy) with outer radius r, and nothing while online.
    bool wifiLost();
    void drawWifiLostMini(TFT_eSPI &g, int16_t cx, int16_t cy, int16_t r);
    // The first-boot setup (display_setup.cpp, model: setup_wizard.h): one full-screen page per step.
    void drawSetupScreenL(uint32_t now);
    void setupScreenLeft(); // not shown: the next time it is drawn from scratch
    // The Welcome page is the real face with a greeting over it: while this is true display.cpp draws the face as
    // usual and then calls drawSetupWelcomeOverlay() (text above and below the eyes).
    bool setupShowsFace();
    void drawSetupWelcomeOverlay(TFT_eSPI &g);

    // Quick menu, diagnostics and reminder pages (full screen).
    void drawMenuScreenL(uint32_t now);
    void drawDiagScreenL(uint32_t now);
    void drawReminderScreenL(const ReminderView &rv, uint32_t now);
} // namespace disp
