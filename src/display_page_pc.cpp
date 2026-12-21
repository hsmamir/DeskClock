// display_page_pc.cpp - the PC page of the landscape UI (160 x 128): what the computer on the USB cable reports
// (pc_link.h). It is the last page of the knob cycle  Face -> Clock -> Date -> Weather -> PC -> Face  and exists only
// while the computer's data keeps arriving. Like the Date / Weather pages it draws the whole screen into the one big
// canvas (faceCv); display_tick() pushes it.
//
// The knob steps through seven sub-pages (touch.cpp, pc_ui_sub()); dots at the right edge show which one is up:
//   Overview  CPU / RAM / GPU / disk bars, network speed, uptime, ping
//   CPU       big load, temperature / clock / power / fan, one-minute graph, a bar per core
//   GPU       load, temperature / fan / power / clock, VRAM
//   Memory    RAM, swap, the drives, disk speed
//   Network   connection name, IP, download / upload, graph, ping
//   System    OS, user, uptime, battery, the busiest programs (CPU and RAM take turns)
//   Media     what is playing, volume, microphone
// A value the computer cannot read (-1) is shown as "-". Bars and numbers turn amber / red from PC_WARN_* / PC_CRIT_*.
//
// Text: the page fonts only have the ASCII range, so characters outside it (a Persian song title, ...) show as "?"
// for now.
#include "display_internal.h"
#include "display_style.h"
#include "display_landscape.h"
#include "display_fonts_pages.h"
#include "pc_link.h"
#include <string.h>
#include <stdio.h>

namespace disp
{
    namespace
    {
        // ---- fonts and text ----
        inline const uint8_t *capFont() { return sc >= 1.5f ? PageSm18 : PageSm12; }
        inline int16_t capFontH() { return sc >= 1.5f ? PAGESM18_CAPH : PAGESM12_CAPH; }

        void cap(TFT_eSPI &g, const char *s, int16_t x, int16_t cy, uint8_t datum, uint16_t col)
        {
            smoothText(g, capFont(), capFontH(), s, x, cy, datum, col, C_BG);
        }
        void val(TFT_eSPI &g, const char *s, int16_t x, int16_t cy, uint8_t datum, uint16_t col)
        {
            smoothText(g, PageSm18, PAGESM18_CAPH, s, x, cy, datum, col, C_BG);
        }

        // A big number with a soft glow (the same recipe as the weather temperature / the clock digits).
        void glowBig(TFT_eSPI &g, const char *s, int16_t x, int16_t cy, uint16_t accent, uint16_t core)
        {
            const int16_t r = imax(1, u(1.2f));
            const int16_t off[4][2] = {{(int16_t)-r, 0}, {r, 0}, {0, (int16_t)-r}, {0, r}};
            g.loadFont(PageTemp36);
            g.setTextDatum(L_BASELINE);
            g.setTextColor(tint(accent, 0.26f), C_BG);
            for (const auto &o : off)
                g.drawString(s, x + o[0], cy + PAGETEMP36_CAPH / 2 + o[1]);
            g.setTextColor(core, tint(accent, 0.26f));
            g.drawString(s, x, cy + PAGETEMP36_CAPH / 2);
            g.unloadFont();
        }

        // The page fonts only know ASCII: other bytes become one "?" per run, control characters disappear.
        void asciiOnly(char *s)
        {
            char *w = s;
            for (const char *r = s; *r; r++)
            {
                uint8_t c = (uint8_t)*r;
                if (c >= 0x20 && c < 0x7F)
                    *w++ = (char)c;
                else if (c >= 0x80 && (w == s || w[-1] != '?'))
                    *w++ = '?';
            }
            *w = 0;
        }

        // s cut to maxW pixels in this font, with "..." when it did not fit.
        void fit(TFT_eSPI &g, const uint8_t *font, const char *s, int16_t maxW, char *out, size_t n)
        {
            strlcpy(out, s, n);
            asciiOnly(out);
            if (smoothWidth(g, font, out) <= maxW)
                return;
            size_t l = strlen(out);
            while (l > 1)
            {
                l--;
                out[l] = 0;
                char tmp[40];
                snprintf(tmp, sizeof(tmp), "%s...", out);
                if (smoothWidth(g, font, tmp) <= maxW)
                {
                    strlcpy(out, tmp, n);
                    return;
                }
            }
        }

        // ---- number formatting ("-" = no data) ----
        void fmtPct(char *b, size_t n, int v)
        {
            if (v < 0)
                strlcpy(b, "-", n);
            else
                snprintf(b, n, "%d%%", v > 100 ? 100 : v);
        }
        void fmtRate(char *b, size_t n, int32_t kb)
        {
            if (kb < 0)
                strlcpy(b, "-", n);
            else if (kb < 1000)
                snprintf(b, n, "%d KB/s", (int)kb);
            else if (kb < 10240)
                snprintf(b, n, "%.1f MB/s", kb / 1024.0f);
            else
                snprintf(b, n, "%d MB/s", (int)(kb / 1024));
        }
        void fmtGb(char *b, size_t n, int32_t mb) // a size given in MB
        {
            if (mb < 0)
                strlcpy(b, "-", n);
            else if (mb < 1024)
                snprintf(b, n, "%d MB", (int)mb);
            else
                snprintf(b, n, "%.1f GB", mb / 1024.0f);
        }
        void fmtGbPair(char *b, size_t n, int32_t usedMb, int32_t totalMb) // "9.8/15.6 GB"
        {
            if (usedMb < 0 || totalMb <= 0)
                strlcpy(b, "-", n);
            else
                snprintf(b, n, "%.1f/%.1f GB", usedMb / 1024.0f, totalMb / 1024.0f);
        }
        void fmtUp(char *b, size_t n, uint32_t s)
        {
            if (s == 0xFFFFFFFFu)
                strlcpy(b, "-", n);
            else if (s >= 86400u)
                snprintf(b, n, "%ud %uh", (unsigned)(s / 86400u), (unsigned)(s % 86400u / 3600u));
            else if (s >= 3600u)
                snprintf(b, n, "%uh %um", (unsigned)(s / 3600u), (unsigned)(s % 3600u / 60u));
            else
                snprintf(b, n, "%um", (unsigned)(s / 60u));
        }
        void fmtMhz(char *b, size_t n, int mhz)
        {
            if (mhz < 0)
                strlcpy(b, "-", n);
            else if (mhz >= 1000)
                snprintf(b, n, "%.1f GHz", mhz / 1000.0f);
            else
                snprintf(b, n, "%d MHz", mhz);
        }
        void fmtTemp(char *b, size_t n, int t)
        {
            if (t < 0)
                strlcpy(b, "-", n);
            else
                snprintf(b, n, "%d\xC2\xB0"
                               "C",
                         t);
        }

        // ---- colours ----
        uint16_t loadCol(int pct)
        {
            return pct >= PC_CRIT_PCT ? C_RED : (pct >= PC_WARN_PCT ? C_AMBER : C_ACCENT);
        }
        uint16_t heatCol(int t, uint16_t normal)
        {
            return t >= PC_CRIT_TEMP ? C_RED : (t >= PC_WARN_TEMP ? C_AMBER : normal);
        }

        // ---- little icons ----
        void arrowDown(TFT_eSPI &g, int16_t cx, int16_t cy, uint16_t c)
        {
            g.fillTriangle(cx - u(3), cy - u(2), cx + u(3), cy - u(2), cx, cy + u(3), c);
        }
        void arrowUp(TFT_eSPI &g, int16_t cx, int16_t cy, uint16_t c)
        {
            g.fillTriangle(cx - u(3), cy + u(2), cx + u(3), cy + u(2), cx, cy - u(3), c);
        }
        void iconBattery(TFT_eSPI &g, int16_t x, int16_t cy, int pct, uint16_t c)
        {
            const int16_t w = u(15), h = u(8);
            g.drawRoundRect(x, cy - h / 2, w, h, imax(1, u(2)), c);
            g.fillRect(x + w, cy - u(2), imax(1, u(2)), u(4), c);
            int16_t fw = (int16_t)((w - 4) * (pct < 0 ? 0 : (pct > 100 ? 100 : pct)) / 100);
            if (fw > 0)
                g.fillRect(x + 2, cy - h / 2 + 2, fw, h - 4, pct <= 15 ? C_RED : c);
        }
        void iconSpeaker(TFT_eSPI &g, int16_t x, int16_t cy, bool muted, uint16_t c)
        {
            g.fillRect(x, cy - u(2), u(3), u(4), c);
            g.fillTriangle(x + u(3), cy - u(2), x + u(3), cy + u(2), x + u(7), cy + u(5), c);
            g.fillTriangle(x + u(3), cy - u(2), x + u(7), cy - u(5), x + u(7), cy + u(5), c);
            if (muted)
            {
                g.drawLine(x - u(1), cy + u(5), x + u(9), cy - u(5), C_RED);
                g.drawLine(x, cy + u(5), x + u(10), cy - u(5), C_RED);
            }
            else
            {
                g.drawFastVLine(x + u(9), cy - u(2), u(5), c);
                g.drawFastVLine(x + u(11), cy - u(4), u(9), c);
            }
        }
        void iconMic(TFT_eSPI &g, int16_t cx, int16_t cy, bool muted, uint16_t c)
        {
            g.fillRoundRect(cx - u(2), cy - u(5), u(4), u(7), imax(1, u(2)), c);
            g.drawFastHLine(cx - u(3), cy + u(4), u(7), c);
            g.drawFastVLine(cx, cy + u(2), u(3), c);
            if (muted)
            {
                g.drawLine(cx - u(5), cy + u(5), cx + u(5), cy - u(6), C_RED);
                g.drawLine(cx - u(4), cy + u(5), cx + u(6), cy - u(6), C_RED);
            }
        }

        // ---- shared pieces ----
        // Title, the right-hand note (a name that fits what is left), and the sub-page dots at the right edge.
        void frame(TFT_eSPI &g, const char *title, const char *right, uint8_t sub, uint16_t white)
        {
            drawTopBar(g, 0, C_ACCENT);
            val(g, title, u(8), u(14), L_BASELINE, white);
            if (right && right[0])
            {
                char t[32];
                int16_t room = (int16_t)(W - u(12) - (u(8) + smoothWidth(g, PageSm18, title) + u(8)));
                fit(g, capFont(), right, room, t, sizeof(t));
                cap(g, t, W - u(12), u(14), R_BASELINE, C_SOFT);
            }
            const int16_t x = W - u(4), step = u(8);
            int16_t y = (int16_t)(u(64) - (PC_SUB_COUNT - 1) * step / 2);
            for (uint8_t i = 0; i < PC_SUB_COUNT; i++)
            {
                drawRingDot(g, x, y, i == sub, C_ACCENT);
                y += step;
            }
        }

        // label | neon bar | value, centred on cy
        void barRow(TFT_eSPI &g, const char *label, int pct, const char *text, int16_t cy, uint16_t white)
        {
            cap(g, label, u(8), cy, L_BASELINE, C_SOFT);
            const int16_t bx = u(38), bw = (int16_t)(W - u(38) - u(46));
            drawNeonBar(g, bx, cy - u(3), bw, u(6), pct < 0 ? 0.0f : pct / 100.0f, loadCol(pct), false);
            cap(g, text, W - u(12), cy, R_BASELINE, pct < 0 ? C_SOFT : white);
        }

        // a thin value bar under a text row (drives, swap, VRAM)
        void thinBar(TFT_eSPI &g, int16_t y, int16_t h, int pct)
        {
            drawNeonBar(g, u(8), y, (int16_t)(W - u(8) - u(12)), h, pct < 0 ? 0.0f : pct / 100.0f, loadCol(pct), false);
        }

        // "Label  ........  value" rows of the detail lists
        void infoRow(TFT_eSPI &g, const char *label, const char *text, int16_t cy, int16_t labelX, uint16_t col)
        {
            cap(g, label, labelX, cy, L_BASELINE, C_SOFT);
            cap(g, text, W - u(12), cy, R_BASELINE, col);
        }

        // The last minute of a percentage, as columns (newest at the right edge).
        void graphPct(TFT_eSPI &g, int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t *data, uint8_t n, uint16_t col)
        {
            g.fillRoundRect(x, y, w, h, imax(1, u(2)), tint(col, 0.10f));
            for (uint8_t i = 0; i < n; i++)
            {
                const int16_t slot = (int16_t)(PC_HIST - n + i);
                const int16_t x0 = (int16_t)(x + (int32_t)slot * w / PC_HIST), x1 = (int16_t)(x + (int32_t)(slot + 1) * w / PC_HIST);
                int16_t bh = (int16_t)((int32_t)data[i] * h / 100);
                if (data[i] > 0 && bh < 1)
                    bh = 1;
                if (bh <= 0)
                    continue;
                g.fillRect(x0, y + h - bh, imax(1, x1 - x0), bh, tint(col, 0.5f));
                g.drawFastHLine(x0, y + h - bh, imax(1, x1 - x0), col);
            }
        }

        // Download as columns, upload as a pink line, scaled to the biggest value of the minute (at least 100 KB/s).
        // Returns the scale (KB/s at the top of the graph).
        uint32_t graphNet(TFT_eSPI &g, int16_t x, int16_t y, int16_t w, int16_t h, const uint32_t *rx, const uint32_t *tx, uint8_t n)
        {
            uint32_t top = 100;
            for (uint8_t i = 0; i < n; i++)
            {
                if (rx[i] > top)
                    top = rx[i];
                if (tx[i] > top)
                    top = tx[i];
            }
            g.fillRoundRect(x, y, w, h, imax(1, u(2)), tint(C_ACCENT, 0.10f));
            int16_t px = 0, py = 0;
            for (uint8_t i = 0; i < n; i++)
            {
                const int16_t slot = (int16_t)(PC_HIST - n + i);
                const int16_t x0 = (int16_t)(x + (int32_t)slot * w / PC_HIST), x1 = (int16_t)(x + (int32_t)(slot + 1) * w / PC_HIST);
                int16_t bh = (int16_t)((uint64_t)rx[i] * h / top);
                if (rx[i] > 0 && bh < 1)
                    bh = 1;
                if (bh > 0)
                {
                    g.fillRect(x0, y + h - bh, imax(1, x1 - x0), bh, tint(C_ACCENT, 0.5f));
                    g.drawFastHLine(x0, y + h - bh, imax(1, x1 - x0), C_ACCENT);
                }
                int16_t ty = (int16_t)(y + h - 1 - (int16_t)((uint64_t)tx[i] * (h - 1) / top));
                int16_t tcx = (int16_t)((x0 + x1) / 2);
                if (i > 0)
                    g.drawLine(px, py, tcx, ty, C_BLUSH);
                px = tcx;
                py = ty;
            }
            return top;
        }

        // one bar per core
        void coreBars(TFT_eSPI &g, int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t *core, uint8_t n)
        {
            if (n == 0)
            {
                cap(g, "-", x + w / 2, y + h / 2, C_BASELINE, C_SOFT);
                return;
            }
            const int16_t gap = n > 16 ? 1 : imax(1, u(2));
            int16_t bw = (int16_t)((w - gap * (n - 1)) / n);
            if (bw < 1)
                bw = 1;
            const int16_t total = (int16_t)(bw * n + gap * (n - 1));
            int16_t bx = (int16_t)(x + (w - total) / 2);
            for (uint8_t i = 0; i < n; i++)
            {
                g.fillRect(bx, y, bw, h, C_GHOST);
                int16_t fh = (int16_t)(core[i] * h / 100);
                if (core[i] > 0 && fh < 1)
                    fh = 1;
                if (fh > 0)
                    g.fillRect(bx, y + h - fh, bw, fh, loadCol(core[i]));
                bx = (int16_t)(bx + bw + gap);
            }
        }

        int drivePct(const PcDrive &r) { return r.totalGb > 0 ? (int)((int64_t)r.usedGb * 100 / r.totalGb) : -1; }

        // ---- the sub-pages ----
        void pageOverview(TFT_eSPI &g, const PcData &d, uint16_t white)
        {
            frame(g, "PC", d.host, PC_SUB_OVERVIEW, white);
            char b[24];
            fmtPct(b, sizeof(b), d.cpu);
            barRow(g, "CPU", d.cpu, b, u(32), white);
            fmtPct(b, sizeof(b), d.ram);
            barRow(g, "RAM", d.ram, b, u(48), white);
            fmtPct(b, sizeof(b), d.gpu);
            barRow(g, "GPU", d.gpu, b, u(64), white);
            const int dp = d.driveCount ? drivePct(d.drive[0]) : -1;
            fmtPct(b, sizeof(b), dp);
            barRow(g, "DISK", dp, b, u(80), white);

            // network speed
            arrowDown(g, u(11), u(99), C_ACCENT);
            fmtRate(b, sizeof(b), d.rxKb);
            cap(g, b, u(18), u(99), L_BASELINE, white);
            arrowUp(g, u(86), u(99), C_BLUSH);
            fmtRate(b, sizeof(b), d.txKb);
            cap(g, b, u(93), u(99), L_BASELINE, white);

            // uptime and ping
            char up[16], pg[16];
            fmtUp(up, sizeof(up), d.uptimeS);
            snprintf(b, sizeof(b), "up %s", up);
            cap(g, b, u(8), u(116), L_BASELINE, C_SOFT);
            if (d.pingMs >= 0)
                snprintf(pg, sizeof(pg), "ping %d ms", d.pingMs);
            else
                strlcpy(pg, "ping -", sizeof(pg));
            cap(g, pg, W - u(12), u(116), R_BASELINE, C_SOFT);
        }

        void pageCpu(TFT_eSPI &g, const PcData &d, uint16_t white)
        {
            frame(g, "CPU", d.cpuName, PC_SUB_CPU, white);
            char b[24];
            // big load
            if (d.cpu >= 0)
                snprintf(b, sizeof(b), "%d", d.cpu > 100 ? 100 : d.cpu);
            else
                strlcpy(b, "-", sizeof(b));
            const uint16_t lc = loadCol(d.cpu);
            glowBig(g, b, u(8), u(42), lc, d.cpu >= PC_WARN_PCT ? lc : white);
            if (d.cpu >= 0)
                val(g, "%", u(8) + smoothWidth(g, PageTemp36, b) + u(3), u(50), L_BASELINE, lc);
            // details
            const int16_t lx = u(88);
            fmtTemp(b, sizeof(b), d.cpuTemp);
            infoRow(g, "Temp", b, u(27), lx, heatCol(d.cpuTemp, white));
            fmtMhz(b, sizeof(b), d.cpuMhz);
            infoRow(g, "Clock", b, u(39), lx, white);
            if (d.cpuWatt >= 0)
                snprintf(b, sizeof(b), "%d W", d.cpuWatt);
            else
                strlcpy(b, "-", sizeof(b));
            infoRow(g, "Power", b, u(51), lx, white);
            if (d.cpuFan >= 0)
                snprintf(b, sizeof(b), "%d rpm", d.cpuFan);
            else
                strlcpy(b, "-", sizeof(b));
            infoRow(g, "Fan", b, u(63), lx, white);
            // the last minute and the cores
            graphPct(g, u(8), u(72), (int16_t)(W - u(8) - u(12)), u(18), d.hCpu, d.hLen, lc);
            snprintf(b, sizeof(b), "%d cores", (int)d.coreCount);
            if (d.coreCount)
                cap(g, b, u(8), u(97), L_BASELINE, C_SOFT);
            coreBars(g, u(8), u(102), (int16_t)(W - u(8) - u(12)), u(20), d.core, d.coreCount);
        }

        void pageGpu(TFT_eSPI &g, const PcData &d, uint16_t white)
        {
            frame(g, "GPU", d.gpuName, PC_SUB_GPU, white);
            if (d.gpu < 0 && d.vramTotalMb < 0 && d.gpuTemp < 0)
            {
                val(g, "No GPU data", W / 2, u(62), C_BASELINE, C_SOFT);
                cap(g, "needs NVIDIA / AMD sensors", W / 2, u(80), C_BASELINE, tint(C_SOFT, 0.7f));
                return;
            }
            char b[24];
            if (d.gpu >= 0)
                snprintf(b, sizeof(b), "%d", d.gpu > 100 ? 100 : d.gpu);
            else
                strlcpy(b, "-", sizeof(b));
            const uint16_t lc = loadCol(d.gpu);
            glowBig(g, b, u(8), u(42), lc, d.gpu >= PC_WARN_PCT ? lc : white);
            if (d.gpu >= 0)
                val(g, "%", u(8) + smoothWidth(g, PageTemp36, b) + u(3), u(50), L_BASELINE, lc);
            const int16_t lx = u(88);
            fmtTemp(b, sizeof(b), d.gpuTemp);
            infoRow(g, "Temp", b, u(27), lx, heatCol(d.gpuTemp, white));
            if (d.gpuFan >= 0)
                snprintf(b, sizeof(b), "%d rpm", d.gpuFan);
            else if (d.gpuFanPct >= 0)
                snprintf(b, sizeof(b), "%d%%", d.gpuFanPct);
            else
                strlcpy(b, "-", sizeof(b));
            infoRow(g, "Fan", b, u(39), lx, white);
            if (d.gpuWatt >= 0)
                snprintf(b, sizeof(b), "%d W", d.gpuWatt);
            else
                strlcpy(b, "-", sizeof(b));
            infoRow(g, "Power", b, u(51), lx, white);
            fmtMhz(b, sizeof(b), d.gpuMhz);
            infoRow(g, "Clock", b, u(63), lx, white);
            // video memory
            const int vp = (d.vramTotalMb > 0 && d.vramUsedMb >= 0) ? (int)((int64_t)d.vramUsedMb * 100 / d.vramTotalMb) : -1;
            cap(g, "VRAM", u(8), u(88), L_BASELINE, C_SOFT);
            fmtGbPair(b, sizeof(b), d.vramUsedMb, d.vramTotalMb);
            cap(g, b, W - u(12), u(88), R_BASELINE, vp < 0 ? C_SOFT : white);
            thinBar(g, u(95), u(7), vp);
            if (vp >= 0)
            {
                snprintf(b, sizeof(b), "%d%% used", vp);
                cap(g, b, u(8), u(113), L_BASELINE, C_SOFT);
            }
        }

        void pageMemDisk(TFT_eSPI &g, const PcData &d, uint16_t white)
        {
            frame(g, "MEMORY", nullptr, PC_SUB_MEMDISK, white);
            char b[32];
            cap(g, "RAM", u(8), u(28), L_BASELINE, C_SOFT);
            fmtGbPair(b, sizeof(b), d.ramUsedMb, d.ramTotalMb);
            cap(g, b, W - u(12), u(28), R_BASELINE, d.ram < 0 ? C_SOFT : white);
            thinBar(g, u(34), u(7), d.ram);

            cap(g, "SWAP", u(8), u(50), L_BASELINE, C_SOFT);
            if (d.swapTotalMb > 0)
                fmtGbPair(b, sizeof(b), d.swapUsedMb, d.swapTotalMb);
            else
                strlcpy(b, "-", sizeof(b));
            cap(g, b, W - u(12), u(50), R_BASELINE, d.swap < 0 ? C_SOFT : white);
            thinBar(g, u(56), u(4), d.swap);

            const uint8_t shown = d.driveCount > 3 ? 3 : d.driveCount;
            for (uint8_t i = 0; i < shown; i++)
            {
                const PcDrive &r = d.drive[i];
                const int16_t cy = (int16_t)(u(72) + i * u(14));
                char nm[12];
                fit(g, capFont(), r.name, u(50), nm, sizeof(nm));
                cap(g, nm, u(8), cy, L_BASELINE, C_SOFT);
                snprintf(b, sizeof(b), "%d/%d GB", (int)r.usedGb, (int)r.totalGb);
                cap(g, b, W - u(12), cy, R_BASELINE, white);
                thinBar(g, (int16_t)(cy + u(4)), u(3), drivePct(r));
            }
            if (!shown)
                cap(g, "No drives", W / 2, u(84), C_BASELINE, C_SOFT);

            // disk speed and temperature
            char rd[16], wr[16];
            fmtRate(rd, sizeof(rd), d.diskReadKb);
            fmtRate(wr, sizeof(wr), d.diskWriteKb);
            snprintf(b, sizeof(b), "R %s  W %s", rd, wr);
            cap(g, b, u(8), u(120), L_BASELINE, C_SOFT);
            if (d.diskTemp >= 0)
            {
                char t[12];
                fmtTemp(t, sizeof(t), d.diskTemp);
                cap(g, t, W - u(12), u(120), R_BASELINE, heatCol(d.diskTemp, C_SOFT));
            }
        }

        void pageNet(TFT_eSPI &g, const PcData &d, uint16_t white)
        {
            frame(g, "NETWORK", nullptr, PC_SUB_NET, white);
            char b[40];
            const char *kind = d.netType == 'W' ? "Wi-Fi" : (d.netType == 'E' ? "LAN" : "");
            if (d.netName[0] || kind[0])
            {
                char nm[28];
                const int16_t kw = kind[0] ? (int16_t)(smoothWidth(g, capFont(), kind) + u(6)) : (int16_t)0;
                if (kind[0])
                    cap(g, kind, u(8), u(30), L_BASELINE, C_ACCENT);
                fit(g, capFont(), d.netName, (int16_t)(W - u(8) - u(12) - kw), nm, sizeof(nm));
                cap(g, nm, (int16_t)(u(8) + kw), u(30), L_BASELINE, white);
            }
            else
                cap(g, "-", u(8), u(30), L_BASELINE, C_SOFT);
            cap(g, d.ip[0] ? d.ip : "-", u(8), u(42), L_BASELINE, C_SOFT);

            arrowDown(g, u(11), u(58), C_ACCENT);
            cap(g, "Down", u(18), u(58), L_BASELINE, C_SOFT);
            fmtRate(b, sizeof(b), d.rxKb);
            val(g, b, W - u(12), u(58), R_BASELINE, white);
            arrowUp(g, u(11), u(74), C_BLUSH);
            cap(g, "Up", u(18), u(74), L_BASELINE, C_SOFT);
            fmtRate(b, sizeof(b), d.txKb);
            val(g, b, W - u(12), u(74), R_BASELINE, white);

            const uint32_t top = graphNet(g, u(8), u(84), (int16_t)(W - u(8) - u(12)), u(24), d.hRx, d.hTx, d.hLen);
            if (d.pingMs >= 0)
                snprintf(b, sizeof(b), "ping %d ms", d.pingMs);
            else
                strlcpy(b, "ping -", sizeof(b));
            cap(g, b, u(8), u(120), L_BASELINE, d.pingMs >= 150 ? C_AMBER : C_SOFT);
            char sc2[20];
            fmtRate(sc2, sizeof(sc2), (int32_t)top);
            snprintf(b, sizeof(b), "max %s", sc2);
            cap(g, b, W - u(12), u(120), R_BASELINE, C_SOFT);
        }

        void pageSystem(TFT_eSPI &g, const PcData &d, uint16_t white, uint32_t now)
        {
            frame(g, "SYSTEM", nullptr, PC_SUB_SYSTEM, white);
            char b[48], t[40];
            fit(g, capFont(), d.os[0] ? d.os : "-", (int16_t)(W - u(8) - u(12)), t, sizeof(t));
            cap(g, t, u(8), u(28), L_BASELINE, white);
            snprintf(b, sizeof(b), "%s@%s", d.user[0] ? d.user : "-", d.host[0] ? d.host : "-");
            fit(g, capFont(), b, (int16_t)(W - u(8) - u(12)), t, sizeof(t));
            cap(g, t, u(8), u(40), L_BASELINE, C_SOFT);

            char up[16];
            fmtUp(up, sizeof(up), d.uptimeS);
            snprintf(b, sizeof(b), "Up %s", up);
            cap(g, b, u(8), u(54), L_BASELINE, white);
            if (d.procCount >= 0)
            {
                snprintf(b, sizeof(b), "%d procs", d.procCount);
                cap(g, b, W - u(12), u(54), R_BASELINE, C_SOFT);
            }

            if (d.battery >= 0)
            {
                iconBattery(g, u(8), u(68), d.battery, d.charging == 1 ? C_ACCENT : white);
                snprintf(b, sizeof(b), "%d%%%s", d.battery, d.charging == 1 ? "  charging" : "");
                cap(g, b, u(28), u(68), L_BASELINE, d.battery <= 15 && d.charging != 1 ? C_RED : white);
            }
            else
                cap(g, "No battery", u(8), u(68), L_BASELINE, C_SOFT);

            drawDivider(g, u(8), (int16_t)(W - u(12)), u(78));

            // the busiest programs: by CPU and by memory, taking turns every 4 s
            const bool byCpu = ((now / 4000u) & 1u) == 0;
            const PcProc *list = byCpu ? d.topCpu : d.topMem;
            const uint8_t cnt = byCpu ? d.topCpuN : d.topMemN;
            cap(g, byCpu ? "TOP - CPU" : "TOP - MEMORY", u(8), u(88), L_BASELINE, C_ACCENT);
            for (uint8_t i = 0; i < 3; i++)
            {
                const int16_t cy = (int16_t)(u(100) + i * u(11));
                if (i < cnt)
                {
                    fit(g, capFont(), list[i].name, u(100), t, sizeof(t));
                    cap(g, t, u(8), cy, L_BASELINE, white);
                    snprintf(b, sizeof(b), "%d%%", list[i].pct);
                    cap(g, b, W - u(12), cy, R_BASELINE, loadCol(byCpu ? list[i].pct : 0));
                }
                else if (i == 0)
                    cap(g, "-", u(8), cy, L_BASELINE, C_SOFT);
            }
        }

        void pageMedia(TFT_eSPI &g, const PcData &d, uint16_t white)
        {
            frame(g, "MEDIA", nullptr, PC_SUB_MEDIA, white);
            char t[72];
            if (d.mState >= 0 && d.mTitle[0])
            {
                fit(g, PageSm18, d.mTitle, (int16_t)(W - u(8) - u(12)), t, sizeof(t));
                val(g, t, u(8), u(36), L_BASELINE, white);
                if (d.mArtist[0])
                {
                    fit(g, capFont(), d.mArtist, (int16_t)(W - u(8) - u(12)), t, sizeof(t));
                    cap(g, t, u(8), u(52), L_BASELINE, C_SOFT);
                }
                // state: a play triangle or two pause bars, and the word
                const int16_t sy = u(68);
                if (d.mState == 1)
                    g.fillTriangle(u(8), sy - u(4), u(8), sy + u(4), u(14), sy, C_ACCENT);
                else
                {
                    g.fillRect(u(8), sy - u(4), u(2), u(8), C_SOFT);
                    g.fillRect(u(12), sy - u(4), u(2), u(8), C_SOFT);
                }
                cap(g, d.mState == 1 ? "playing" : (d.mState == 2 ? "paused" : "stopped"), u(19), sy, L_BASELINE, d.mState == 1 ? C_ACCENT : C_SOFT);
            }
            else
                cap(g, "Nothing playing", u(8), u(40), L_BASELINE, C_SOFT);

            // volume
            const bool muted = d.muted == 1;
            iconSpeaker(g, u(8), u(92), muted, muted ? C_SOFT : white);
            const int16_t bx = u(26), bw = (int16_t)(W - u(26) - u(46));
            drawNeonBar(g, bx, u(89), bw, u(6), d.volume < 0 ? 0.0f : d.volume / 100.0f, muted ? C_SOFT : C_ACCENT, false);
            if (d.volume < 0)
                strlcpy(t, "-", sizeof(t));
            else if (muted)
                strlcpy(t, "muted", sizeof(t));
            else
                snprintf(t, sizeof(t), "%d%%", d.volume);
            cap(g, t, W - u(12), u(92), R_BASELINE, muted ? C_RED : white);

            // microphone
            iconMic(g, u(11), u(110), d.micMuted == 1, d.micMuted == 1 ? C_SOFT : white);
            cap(g, d.micMuted == 1 ? "Microphone muted" : (d.micMuted == 0 ? "Microphone on" : "Microphone -"), u(26), u(110), L_BASELINE,
                d.micMuted == 1 ? C_RED : C_SOFT);
        }
    } // namespace

    uint32_t pcPageSig(uint32_t now)
    {
        // new data (about once a second), another sub-page, the top-programs turn
        return (pc_link_rev() * 0x9E3779B1u) ^ ((uint32_t)pc_ui_sub() << 24) ^ (((now / 4000u) & 1u) << 20) ^ (pc_link_connected() ? 0u : 0x5A5A5A5Au);
    }

    void drawPcPage(TFT_eSPI &g, uint32_t now)
    {
        g.fillRect(0, 0, W, H, C_BG);
        const uint16_t white = neonCore(C_ACCENT, 0.9f);
        static PcData d; // (about 1.5 KB: not on the display task's stack)
        if (!pc_link_get(d))
        {
            drawTopBar(g, 0, C_ACCENT);
            smoothText(g, PageSm18, PAGESM18_CAPH, "Waiting for the PC", W / 2, H / 2, C_BASELINE, tint(C_ACCENT, 0.7f), C_BG);
            return;
        }
        switch (pc_ui_sub())
        {
        case PC_SUB_CPU:
            pageCpu(g, d, white);
            break;
        case PC_SUB_GPU:
            pageGpu(g, d, white);
            break;
        case PC_SUB_MEMDISK:
            pageMemDisk(g, d, white);
            break;
        case PC_SUB_NET:
            pageNet(g, d, white);
            break;
        case PC_SUB_SYSTEM:
            pageSystem(g, d, white, now);
            break;
        case PC_SUB_MEDIA:
            pageMedia(g, d, white);
            break;
        default:
            pageOverview(g, d, white);
            break;
        }
    }
} // namespace disp
