// pc_link.cpp - the USB link to a computer, see pc_link.h for the protocol and the idea.
//
// pc_link_tick() runs in the touch task (every ~10 ms): it drains the serial port into a line buffer, and every
// complete line that starts with "@PC|" and has a good checksum is applied to the data below (under a mutex, the
// display task reads a copy). Anything else on the port is ignored, so the clock's own log lines and a person typing
// in a serial monitor do no harm.
#include "pc_link.h"
#include "state.h"
#include <string.h>
#include <stdlib.h>

#if PC_LINK_ENABLED

namespace
{
    SemaphoreHandle_t s_mtx = nullptr;
    PcData s_d;                      // the latest data (guarded by s_mtx)
    bool s_up = false;               // a connection is up: s_d holds its data (guarded by s_mtx)
    volatile bool s_have = false;    // at least one valid packet has ever arrived
    volatile uint32_t s_lastGoodMs = 0;
    volatile uint32_t s_rev = 0;
    volatile uint8_t s_connects = 0;
    volatile uint8_t s_sub = 0;

    char s_buf[704]; // one line (the computer keeps its packets under ~500 bytes)
    uint16_t s_len = 0;
    bool s_over = false; // the current line was too long: dropped at its end

    // ---- small helpers ----
    int hexv(char c)
    {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        return -1;
    }

    // Next token of *p up to the separator (the separator is replaced by 0); nullptr when nothing is left.
    char *tok(char *&p, char sep)
    {
        if (!p || !*p)
            return nullptr;
        char *s = p;
        char *e = strchr(p, sep);
        if (e)
        {
            *e = 0;
            p = e + 1;
        }
        else
            p += strlen(p);
        return s;
    }

    // Cuts a UTF-8 string that was truncated in the middle of a character.
    void trimUtf8(char *s)
    {
        size_t n = strlen(s);
        size_t i = n;
        int back = 0;
        while (i > 0 && back < 4 && ((uint8_t)s[i - 1] & 0xC0) == 0x80) // continuation bytes at the end
        {
            i--;
            back++;
        }
        if (i == 0)
            return;
        uint8_t lead = (uint8_t)s[i - 1];
        if (lead < 0x80)
            return;
        int need = lead >= 0xF0 ? 3 : (lead >= 0xE0 ? 2 : (lead >= 0xC0 ? 1 : 0));
        if (back < need || lead < 0xC0)
            s[i - 1] = 0; // incomplete: drop the lead byte and what follows it
    }

    void setStr(char *dst, size_t n, const char *v)
    {
        size_t l = strlen(v);
        if (l >= n)
            l = n - 1;
        memcpy(dst, v, l);
        dst[l] = 0;
        trimUtf8(dst);
    }

    int32_t toInt(const char *v) { return (int32_t)strtol(v, nullptr, 10); }
    int16_t toI16(const char *v)
    {
        long x = strtol(v, nullptr, 10);
        return (int16_t)(x > 32767 ? 32767 : (x < -1 ? -1 : x));
    }

    // Everything "no data" until the computer says otherwise.
    void clearData(PcData &d)
    {
        memset(&d, 0, sizeof(d));
        d.cpu = d.cpuTemp = d.cpuMhz = d.cpuWatt = d.cpuFan = (int16_t)PC_NA;
        d.ram = d.swap = (int16_t)PC_NA;
        d.ramUsedMb = d.ramTotalMb = d.swapUsedMb = d.swapTotalMb = PC_NA;
        d.gpu = d.gpuTemp = d.gpuFan = d.gpuFanPct = d.gpuWatt = d.gpuMhz = (int16_t)PC_NA;
        d.vramUsedMb = d.vramTotalMb = PC_NA;
        d.diskReadKb = d.diskWriteKb = PC_NA;
        d.diskTemp = (int16_t)PC_NA;
        d.rxKb = d.txKb = PC_NA;
        d.pingMs = (int16_t)PC_NA;
        d.procCount = (int16_t)PC_NA;
        d.battery = (int16_t)PC_NA;
        d.charging = -1;
        d.idleS = PC_NA;
        d.locked = -1;
        d.mState = -1;
        d.volume = (int16_t)PC_NA;
        d.muted = d.micMuted = -1;
        d.uptimeS = 0xFFFFFFFFu; // "unknown"
    }

    void parseCores(PcData &d, char *v)
    {
        d.coreCount = 0;
        char *p = v;
        while (char *t = tok(p, ','))
        {
            if (d.coreCount >= PC_MAX_CORES)
                break;
            long x = strtol(t, nullptr, 10);
            d.core[d.coreCount++] = (uint8_t)(x < 0 ? 0 : (x > 100 ? 100 : x));
        }
    }

    void parseDrives(PcData &d, char *v)
    {
        d.driveCount = 0;
        char *p = v;
        while (char *ent = tok(p, ';'))
        {
            if (d.driveCount >= PC_MAX_DRIVES)
                break;
            char *q = ent;
            char *n = tok(q, ',');
            char *t = tok(q, ',');
            char *u = tok(q, ',');
            if (!n || !t || !u)
                continue;
            PcDrive &r = d.drive[d.driveCount++];
            setStr(r.name, sizeof(r.name), n);
            r.totalGb = toInt(t);
            r.usedGb = toInt(u);
        }
    }

    void parseProcs(PcProc *out, uint8_t &count, char *v)
    {
        count = 0;
        char *p = v;
        while (char *ent = tok(p, ';'))
        {
            if (count >= 3)
                break;
            char *q = ent;
            char *n = tok(q, ',');
            char *pc = tok(q, ',');
            if (!n || !pc)
                continue;
            setStr(out[count].name, sizeof(out[count].name), n);
            out[count].pct = toI16(pc);
            count++;
        }
    }

    // One key=value of a packet. Returns true when it was the CPU load (a new history sample is due).
    bool applyKv(PcData &d, const char *key, char *val)
    {
#define K(name) (strcmp(key, name) == 0)
        if (K("cpu"))
        {
            d.cpu = toI16(val);
            return true;
        }
        else if (K("ct"))
            d.cpuTemp = toI16(val);
        else if (K("cf"))
            d.cpuMhz = toI16(val);
        else if (K("cw"))
            d.cpuWatt = toI16(val);
        else if (K("cfan"))
            d.cpuFan = toI16(val);
        else if (K("cc"))
            parseCores(d, val);
        else if (K("ram"))
            d.ram = toI16(val);
        else if (K("ru"))
            d.ramUsedMb = toInt(val);
        else if (K("rt"))
            d.ramTotalMb = toInt(val);
        else if (K("swp"))
            d.swap = toI16(val);
        else if (K("su"))
            d.swapUsedMb = toInt(val);
        else if (K("st"))
            d.swapTotalMb = toInt(val);
        else if (K("gpu"))
            d.gpu = toI16(val);
        else if (K("gt"))
            d.gpuTemp = toI16(val);
        else if (K("gfan"))
            d.gpuFan = toI16(val);
        else if (K("gfp"))
            d.gpuFanPct = toI16(val);
        else if (K("gw"))
            d.gpuWatt = toI16(val);
        else if (K("gf"))
            d.gpuMhz = toI16(val);
        else if (K("vu"))
            d.vramUsedMb = toInt(val);
        else if (K("vt"))
            d.vramTotalMb = toInt(val);
        else if (K("dk"))
            parseDrives(d, val);
        else if (K("dr"))
            d.diskReadKb = toInt(val);
        else if (K("dw"))
            d.diskWriteKb = toInt(val);
        else if (K("dt"))
            d.diskTemp = toI16(val);
        else if (K("rx"))
            d.rxKb = toInt(val);
        else if (K("tx"))
            d.txKb = toInt(val);
        else if (K("ping"))
            d.pingMs = toI16(val);
        else if (K("ip"))
            setStr(d.ip, sizeof(d.ip), val);
        else if (K("nn"))
            setStr(d.netName, sizeof(d.netName), val);
        else if (K("nt"))
            d.netType = (val[0] == 'W' || val[0] == 'E' || val[0] == 'O') ? val[0] : 0;
        else if (K("up"))
            d.uptimeS = (uint32_t)strtoul(val, nullptr, 10);
        else if (K("procs"))
            d.procCount = toI16(val);
        else if (K("bat"))
            d.battery = toI16(val);
        else if (K("chg"))
            d.charging = (int8_t)(val[0] == '1' ? 1 : (val[0] == '0' ? 0 : -1));
        else if (K("idle"))
            d.idleS = toInt(val);
        else if (K("lock"))
            d.locked = (int8_t)(val[0] == '1' ? 1 : (val[0] == '0' ? 0 : -1));
        else if (K("tc"))
            parseProcs(d.topCpu, d.topCpuN, val);
        else if (K("tm"))
            parseProcs(d.topMem, d.topMemN, val);
        else if (K("host"))
            setStr(d.host, sizeof(d.host), val);
        else if (K("os"))
            setStr(d.os, sizeof(d.os), val);
        else if (K("user"))
            setStr(d.user, sizeof(d.user), val);
        else if (K("cpun"))
            setStr(d.cpuName, sizeof(d.cpuName), val);
        else if (K("gpun"))
            setStr(d.gpuName, sizeof(d.gpuName), val);
        else if (K("mt"))
            setStr(d.mTitle, sizeof(d.mTitle), val);
        else if (K("ma"))
            setStr(d.mArtist, sizeof(d.mArtist), val);
        else if (K("ms"))
            d.mState = (int8_t)(val[0] >= '0' && val[0] <= '2' ? val[0] - '0' : -1);
        else if (K("vol"))
            d.volume = toI16(val);
        else if (K("mute"))
            d.muted = (int8_t)(val[0] == '1' ? 1 : (val[0] == '0' ? 0 : -1));
        else if (K("mic"))
            d.micMuted = (int8_t)(val[0] == '1' ? 1 : (val[0] == '0' ? 0 : -1));
        // unknown keys (from a newer program version) are ignored
#undef K
        return false;
    }

    void pushHistory(PcData &d)
    {
        uint8_t i;
        if (d.hLen < PC_HIST)
            i = d.hLen++;
        else
        {
            memmove(d.hCpu, d.hCpu + 1, PC_HIST - 1);
            memmove(d.hRam, d.hRam + 1, PC_HIST - 1);
            memmove(d.hRx, d.hRx + 1, (PC_HIST - 1) * sizeof(uint32_t));
            memmove(d.hTx, d.hTx + 1, (PC_HIST - 1) * sizeof(uint32_t));
            i = PC_HIST - 1;
        }
        d.hCpu[i] = (uint8_t)(d.cpu < 0 ? 0 : (d.cpu > 100 ? 100 : d.cpu));
        d.hRam[i] = (uint8_t)(d.ram < 0 ? 0 : (d.ram > 100 ? 100 : d.ram));
        d.hRx[i] = (uint32_t)(d.rxKb < 0 ? 0 : d.rxKb);
        d.hTx[i] = (uint32_t)(d.txKb < 0 ? 0 : d.txKb);
    }

    // The page must not stay up when nobody feeds it.
    void leavePcPage()
    {
        xSemaphoreTake(g_stateMutex, portMAX_DELAY);
        if (g_state.displayMode == DisplayMode::PC)
            g_state.displayMode = DisplayMode::CLOCK;
        xSemaphoreGive(g_stateMutex);
    }

    // A complete line (without the newline) from the serial port.
    void handleLine(char *line, size_t n)
    {
        if (n < 9 || memcmp(line, "@PC|", 4) != 0)
            return;
        char *star = strrchr(line, '*');
        if (!star || strlen(star) < 3)
            return;
        uint8_t x = 0;
        for (const char *p = line + 1; p < star; p++)
            x ^= (uint8_t)*p;
        int hi = hexv(star[1]), lo = hexv(star[2]);
        if (hi < 0 || lo < 0 || (uint8_t)((hi << 4) | lo) != x)
            return; // damaged line
        *star = 0;

        char *p = line + 4; // kind letter, then the key=value fields
        if (*p)
            p++;            // (the kind makes no difference to the clock)
        if (*p == '|')
            p++;

        bool first = false;
        xSemaphoreTake(s_mtx, portMAX_DELAY);
        if (!s_up)
        {
            clearData(s_d);
            s_up = true;
            s_connects++;
            first = true;
        }
        bool gotCpu = false;
        while (char *field = tok(p, '|'))
        {
            char *eq = strchr(field, '=');
            if (!eq)
                continue;
            *eq = 0;
            if (applyKv(s_d, field, eq + 1))
                gotCpu = true;
        }
        if (gotCpu)
            pushHistory(s_d);
        s_rev++;
        xSemaphoreGive(s_mtx);

        s_lastGoodMs = millis();
        s_have = true;
        if (first)
        {
            Serial.println("PC link: the computer is connected");
            Serial.print("@DC|HI|v=1\n"); // the program answers with its "connected" message
        }
    }
} // namespace

void pc_link_init()
{
    s_mtx = xSemaphoreCreateMutex();
    clearData(s_d);
}

bool pc_link_connected()
{
    return s_have && (uint32_t)(millis() - s_lastGoodMs) < (uint32_t)PC_LINK_TIMEOUT_MS;
}

uint32_t pc_link_rev() { return s_rev; }

uint8_t pc_link_connect_count() { return s_connects; }

bool pc_link_get(PcData &out)
{
    if (!s_mtx || !pc_link_connected())
        return false;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    bool ok = s_up;
    if (ok)
        out = s_d;
    xSemaphoreGive(s_mtx);
    return ok;
}

uint8_t pc_ui_sub() { return s_sub; }

void pc_ui_set_sub(uint8_t sub)
{
    s_sub = sub < PC_SUB_COUNT ? sub : (uint8_t)(PC_SUB_COUNT - 1);
}

void pc_link_tick()
{
    if (!s_mtx)
        return;

    // read what has arrived (the port has a 2 KB buffer, see Serial.setRxBufferSize in setup())
    for (int guard = 0; guard < 700 && Serial.available(); guard++)
    {
        int c = Serial.read();
        if (c < 0)
            break;
        if (c == '\n')
        {
            if (!s_over && s_len > 0)
            {
                s_buf[s_len] = 0;
                handleLine(s_buf, s_len);
            }
            s_len = 0;
            s_over = false;
        }
        else if (c != '\r')
        {
            if (s_len < sizeof(s_buf) - 1)
                s_buf[s_len++] = (char)c;
            else
                s_over = true;
        }
    }

    // the connection is gone when no valid packet came for PC_LINK_TIMEOUT_MS
    if (s_up && !pc_link_connected())
    {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
        s_up = false;
        clearData(s_d);
        xSemaphoreGive(s_mtx);
        Serial.println("PC link: the computer is gone");
        leavePcPage();
    }
    else if (!s_up)
        leavePcPage(); // (a page nobody feeds is never left up)
}

#else // PC_LINK_ENABLED == 0: the page never shows up

void pc_link_init() {}
void pc_link_tick() {}
bool pc_link_connected() { return false; }
uint32_t pc_link_rev() { return 0; }
bool pc_link_get(PcData &) { return false; }
uint8_t pc_link_connect_count() { return 0; }
uint8_t pc_ui_sub() { return 0; }
void pc_ui_set_sub(uint8_t) {}

#endif
