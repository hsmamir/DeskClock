#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include <Preferences.h>
#include "esp_sntp.h"
#include "time_sync.h"
#include "config.h"
#include "pins.h"
#include "state.h"
#include "settings.h"

#ifndef USE_WOKWI_WIFI
#include <WiFiManager.h>
#endif

// Fallback NTP servers: with only one name, a single unreachable / filtered pool
// leaves the clock on the (approximate) time restored from flash.
#ifndef NTP_SERVER2
#define NTP_SERVER2 "time.cloudflare.com"
#endif
#ifndef NTP_SERVER3
#define NTP_SERVER3 "time.google.com"
#endif

static uint32_t s_lastSyncMs = 0;
static uint32_t s_lastSaveMs = 0; // 0 = not saved since boot
static volatile bool s_sntpDone = false;

static const char *CLK_NAMESPACE = "clkstate";
static const char *CLK_KEY = "lastT";

// Called by the SNTP client (tcpip thread) each time the system time has been
// set from a server. Only sets a flag.
static void onSntpSync(struct timeval *)
{
    s_sntpDone = true;
}

#ifndef USE_WOKWI_WIFI
static_assert(sizeof(WIFI_PORTAL_PASSWORD) >= 9 && sizeof(WIFI_PORTAL_PASSWORD) <= 64,
              "WIFI_PORTAL_PASSWORD (config.h) must be 8 to 63 characters: a WPA2 access point refuses anything else");
#endif

// ---- WiFi keeper state (see wifi_keeper_tick()) ----
static volatile bool s_bootDone = false;  // the first connect (time_sync_init) is over; the keeper may act now
static volatile uint8_t s_lastReason = 0; // reason code of the last disconnect event (0 = none yet)
static bool s_eventsRegistered = false;
static bool s_up = false;          // keeper's view: connected
static uint32_t s_downSinceMs = 0; // 0 = not offline
static uint32_t s_nextTryMs = 0;
static uint32_t s_lastRadioResetMs = 0;
static uint8_t s_tries = 0;

// Disconnect reasons that mean "the router refused the password" (not "the router is away"):
// 15 = 4-way handshake timeout, 202 = auth fail, 204 = handshake timeout.
__attribute__((unused)) static bool reasonIsBadPassword(uint8_t r) { return r == 15 || r == 202 || r == 204; }

// Runs in the WiFi event task: only remembers why the connection ended.
static void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info)
{
    if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
        s_lastReason = info.wifi_sta_disconnected.reason;
}

// Station mode with the driver's own auto-reconnect on, a hostname (shows up in the router's list) and the
// event hook. Safe to call again (radio reset).
static void prepareStation()
{
    WiFi.setHostname(WEB_HOSTNAME); // must come before mode(STA) to take effect
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    if (!s_eventsRegistered)
    {
        WiFi.onEvent(onWifiEvent);
        s_eventsRegistered = true;
    }
}

static void setPortalActive(bool active)
{
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    g_state.wifiPortalActive = active;
    xSemaphoreGive(g_stateMutex);
}

static bool readTimeSynced()
{
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    bool t = g_state.timeSynced;
    xSemaphoreGive(g_stateMutex);
    return t;
}

static bool readTimeApprox()
{
    xSemaphoreTake(g_stateMutex, portMAX_DELAY);
    bool a = g_state.timeApprox;
    xSemaphoreGive(g_stateMutex);
    return a;
}

// ---- Time persistence ----

void time_save_now()
{
    time_t t = time(nullptr);
    if (t < (time_t)TIME_MIN_VALID_EPOCH)
        return; // never store a bogus time
    Preferences p;
    if (p.begin(CLK_NAMESPACE, false))
    {
        p.putULong(CLK_KEY, (uint32_t)t);
        p.end();
    }
    s_lastSaveMs = millis();
}

static void saveTimeIfDue()
{
    if (!readTimeSynced())
        return;
    if (s_lastSaveMs != 0 && (millis() - s_lastSaveMs) < TIME_SAVE_INTERVAL_MS)
        return;
    time_save_now();
}

void time_restore_from_flash()
{
    bool have = false;

    if (time(nullptr) >= (time_t)TIME_MIN_VALID_EPOCH)
    {
        // The system clock survived the reset (software reset) — keep it.
        have = true;
        Serial.println("Clock: system time kept across reset");
    }
    else
    {
        uint32_t saved = 0;
        Preferences p;
        if (p.begin(CLK_NAMESPACE, false))
        {
            saved = p.getULong(CLK_KEY, 0);
            p.end();
        }
        if (saved >= TIME_MIN_VALID_EPOCH)
        {
            struct timeval tv = {(time_t)saved, 0};
            settimeofday(&tv, nullptr);
            have = true;
            Serial.printf("Clock: restored from flash (epoch %u), waiting for NTP\n", (unsigned)saved);
        }
        else
        {
            Serial.println("Clock: no saved time, waiting for NTP");
        }
    }

    if (have)
    {
        xSemaphoreTake(g_stateMutex, portMAX_DELAY);
        g_state.timeSynced = true; // alarm + display can run right away...
        g_state.timeApprox = true; // ...and NTP still replaces this as soon as possible
        xSemaphoreGive(g_stateMutex);
    }
}

static void syncTime()
{
    // POSIX TZ rule (incl. DST) from settings; configTzTime sets TZ and starts SNTP.
    // Success = the SNTP callback fired, NOT "getLocalTime() works": after a
    // restore from flash the time is already valid but not yet confirmed.
    Settings cfg = settings_get();
    s_sntpDone = false;
    configTzTime(cfg.tzPosix, NTP_SERVER, NTP_SERVER2, NTP_SERVER3);

    uint32_t start = millis();
    while (!s_sntpDone && (millis() - start) < 10000)
        delay(100);

    if (s_sntpDone)
    {
        xSemaphoreTake(g_stateMutex, portMAX_DELAY);
        g_state.timeSynced = true;
        g_state.timeApprox = false;
        g_state.ntpSyncEpoch = (uint32_t)time(nullptr);
        g_state.ntpSyncMs = millis();
        xSemaphoreGive(g_stateMutex);
        s_lastSyncMs = millis();
        time_save_now(); // fresh baseline right after a real sync
    }
}

// Lower radio transmit power = lower current peaks (brownout, see config.h). Needs the WiFi driver to be
// started, so it is called after WiFi.mode() and again after WiFiManager is done: the portal switches
// the mode (AP+STA) and may restart the driver. The simulator has no such setting.
static void applyWifiTxPower()
{
#ifndef USE_WOKWI_WIFI
    bool ok = WiFi.setTxPower(WIFI_TX_POWER);
    Serial.printf("WiFi: TX power %s, now %.1f dBm\n", ok ? "set" : "NOT set", WiFi.getTxPower() / 4.0f);
#endif
}

#ifdef USE_WOKWI_WIFI

// Simulator: no phone to join a portal, so connect to the fixed open network.
static void connectWifi()
{
    prepareStation();
    WiFi.begin(WOKWI_WIFI_SSID, WOKWI_WIFI_PASSWORD);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_CONNECT_TIMEOUT_MS)
    {
        delay(250);
    }
    s_bootDone = true;
}

#else

// Real hardware.
//  - A network is saved: try it WIFI_BOOT_ATTEMPTS times. If the router is just slow (power came back to both at
//    once) it usually answers within a minute. If it still fails the portal is NOT opened - it would only block
//    this task for minutes, switch the station off and leave the clock without WiFi even after the router is
//    back. The clock starts offline and wifi_keeper_tick() keeps reconnecting. The one exception: the router
//    answered but refused the password (it was changed) - then the portal opens so it can be entered again.
//  - Nothing is saved (first boot, or the knob was held at power-on): the setup portal opens (WPA2, see
//    WIFI_PORTAL_PASSWORD) and waits up to WIFI_PORTAL_TIMEOUT_SEC.
static void connectWifi()
{
    prepareStation();
    applyWifiTxPower();

    // Holding the rotary knob's push button while powering on forgets the saved
    // network, which forces the portal to open - the way to switch WiFi without
    // reflashing. (touch_init() sets this pin up too, but that task may not
    // have run yet, so set it here before reading.)
    pinMode(ROTARY_SW_PIN, INPUT_PULLUP);
    delay(50);
    const bool forget = digitalRead(ROTARY_SW_PIN) == LOW;

    WiFiManager wm;
    wm.setConnectTimeout(WIFI_BOOT_ATTEMPT_TIMEOUT_SEC);
    wm.setConnectRetries(WIFI_BOOT_ATTEMPTS);
    wm.setCleanConnect(true); // disconnect before every try: without it try 2 hit "sta is connecting, return error 0x3007"
    wm.setConfigPortalTimeout(WIFI_PORTAL_TIMEOUT_SEC);
    wm.setAPCallback([](WiFiManager *)
                     { setPortalActive(true); });
    if (forget)
        wm.resetSettings();

    const bool saved = wm.getWiFiIsSaved();
    wm.setEnableConfigPortal(!saved); // saved network: only try it; nothing saved: portal
    s_lastReason = 0;
    bool ok = wm.autoConnect(WIFI_PORTAL_AP_NAME, WIFI_PORTAL_PASSWORD);

    if (!ok && saved && reasonIsBadPassword(s_lastReason))
    {
        Serial.printf("WiFi: the saved network refused the password (reason %u) - opening the setup portal\n", (unsigned)s_lastReason);
        wm.setEnableConfigPortal(true);
        wm.startConfigPortal(WIFI_PORTAL_AP_NAME, WIFI_PORTAL_PASSWORD);
    }
    setPortalActive(false);

    // The portal leaves the radio in AP / AP+STA mode and with the station possibly switched off.
    prepareStation();
    applyWifiTxPower();
    if (WiFi.status() != WL_CONNECTED && WiFi.SSID().length() > 0)
        WiFi.begin(); // saved network, driver's stored config: start one more try right away
    s_bootDone = true;
}

#endif

// Radio off and on again: the cure for a driver that is stuck (no events, status never changes).
static void resetRadio()
{
    Serial.println("WiFi: switching the radio off and on again");
    WiFi.disconnect(true, false); // station off, saved network kept
    vTaskDelay(pdMS_TO_TICKS(300));
    prepareStation();
    applyWifiTxPower();
}

void wifi_keeper_tick()
{
    if (!s_bootDone)
        return; // time_sync_init() is still connecting (and may be showing the portal)

    const uint32_t now = millis();

    if (WiFi.status() == WL_CONNECTED)
    {
        if (!s_up)
        {
            s_up = true;
            if (s_downSinceMs)
                Serial.printf("WiFi: connected again after %u s (%u tries)\n", (unsigned)((now - s_downSinceMs) / 1000UL), (unsigned)s_tries);
            s_downSinceMs = 0;
            s_tries = 0;
        }
        return;
    }

    // ---- offline ----
    if (s_up || s_downSinceMs == 0)
    {
        if (s_up)
            Serial.printf("WiFi: connection lost (reason %u)\n", (unsigned)s_lastReason);
        s_up = false;
        s_downSinceMs = now ? now : 1;
        s_lastRadioResetMs = now;
        s_tries = 0;
        s_nextTryMs = now + WIFI_RECONNECT_FIRST_MS; // the driver's own auto-reconnect gets the first moment
        return;
    }
    if ((int32_t)(now - s_nextTryMs) < 0)
        return;

    // Nothing saved (first boot, portal not finished): nothing to reconnect to.
    if (WiFi.SSID().length() == 0)
    {
        s_nextTryMs = now + 30000UL;
        return;
    }

    if ((uint32_t)(now - s_lastRadioResetMs) >= WIFI_RADIO_RESET_MS)
    {
        s_lastRadioResetMs = now;
        resetRadio();
    }
    else if (WiFi.getMode() != WIFI_STA)
    {
        prepareStation(); // something left the radio in another mode
        applyWifiTxPower();
    }

    if (s_tries < 3 || s_tries % 10 == 0)
        Serial.printf("WiFi: reconnect try %u (last reason %u)\n", (unsigned)(s_tries + 1), (unsigned)s_lastReason);

    // Two ways in turn: reconnect() asks the driver to connect again, disconnect() + begin() starts from a clean
    // state. Neither one is given the password again, so nothing is written to flash on every try.
    if (s_tries % 3 == 2)
    {
        WiFi.disconnect(false, false);
        vTaskDelay(pdMS_TO_TICKS(150));
        WiFi.begin();
    }
    else
        WiFi.reconnect();

    // Wait twice as long after every failed try: 2 s, 4 s, 8 s ... up to WIFI_RECONNECT_MAX_MS.
    uint32_t wait = WIFI_RECONNECT_FIRST_MS;
    for (uint8_t i = 0; i < s_tries && wait < WIFI_RECONNECT_MAX_MS; i++)
        wait *= 2;
    if (wait > WIFI_RECONNECT_MAX_MS)
        wait = WIFI_RECONNECT_MAX_MS;
    if (s_tries < 250)
        s_tries++;
    s_nextTryMs = now + wait;
}

void time_sync_init()
{
    sntp_set_time_sync_notification_cb(onSntpSync);
    connectWifi();

    if (WiFi.status() == WL_CONNECTED)
    {
        syncTime();
    }
    // NOTE: if WiFi/NTP fails here, g_state.timeSynced stays false and the
    // TFT shows "--:--"; time_sync_tick() keeps retrying in the background.
}

void time_sync_tick()
{
    saveTimeIfDue(); // before the WiFi check, so it also works offline

    // Reconnecting is wifi_keeper_tick()'s job (own task, once a second): this task is often busy for a long time
    // (NTP wait, update check), which is why the clock used to stay offline after a drop.
    if (WiFi.status() != WL_CONNECTED)
        return;

    if (!readTimeSynced() || readTimeApprox() || (millis() - s_lastSyncMs) > NTP_RESYNC_INTERVAL_MS)
    {
        syncTime();
    }
}

void wifi_forget_and_restart()
{
    Serial.println("WiFi: forgetting the saved network, restarting into the setup portal");
    time_save_now(); // the clock keeps its time across the restart
#ifdef USE_WOKWI_WIFI
    WiFi.disconnect(true, true);
#else
    WiFiManager wm;
    wm.resetSettings(); // same call the power-on knob hold uses: station off, stored network erased
#endif
    delay(300);
    Serial.flush();
    ESP.restart();
    for (;;)
        delay(1000);
}