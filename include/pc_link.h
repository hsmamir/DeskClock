#pragma once
// pc_link.h - the USB link to a computer: the clock listens on its USB serial port for the companion program
// (deskclock_pc.py) that runs on the computer and reads its CPU / RAM / GPU / disk / network / media data.
//
// While data keeps arriving the "PC" page is part of the knob cycle  Face -> Clock -> Date -> Weather -> PC -> Face;
// a few seconds after the data stops (cable pulled, program closed) the page disappears again. With a plain USB
// charger nothing ever arrives, so the page never shows up.
//
// Protocol (computer -> clock): text lines, ONE LINE PER PACKET, ending with a newline
//
//     @PC|<kind>|<key>=<value>|<key>=<value>|...*<hex checksum>
//
//   kind     one letter (S stats, I info, N network, D disks, P processes, M media, T time); the clock treats all
//            kinds alike: every key is applied wherever it arrives, so the computer may split the data freely
//   checksum two hex digits = XOR of all bytes between the '@' and the '*'; a line with a wrong checksum is dropped
//   values   integers (-1 = "no data"), or text without the characters | = * and without line breaks
//   lists    cc=12,40,...                      per-core load in percent
//            dk=C:,476,230;D:,931,402          drives: name,total GB,used GB
//            tc=name,pct;name,pct;...          top programs by CPU (percent)  tm=...  by memory
//
// Clock -> computer: "@DC|HI|v=1" once when the first packet of a connection arrives (the program shows "connected").
// Everything else on the serial port (the clock's own log lines) is simply ignored by both sides.
//
// The keys the clock knows are in pc_link.cpp (applyKv()).
#include <Arduino.h>

#ifndef PC_LINK_ENABLED
#define PC_LINK_ENABLED 1 // 0 = no USB link (the PC page never shows up)
#endif
#ifndef PC_LINK_TIMEOUT_MS
#define PC_LINK_TIMEOUT_MS 4000 // no valid packet for this long = the computer is gone, the page disappears
#endif
#ifndef PC_PAGE_RETURN_MS
#define PC_PAGE_RETURN_MS 0 // the PC page goes back to the clock after this long without input; 0 = it stays
#endif
#ifndef PC_SCROLL_EDGE_PAUSE_MS
#define PC_SCROLL_EDGE_PAUSE_MS 350 // at the first / last sub-page the knob only moves on to the next page after it was still this long
#endif

// Colour thresholds of the bars and numbers (percent / degrees C)
#ifndef PC_WARN_PCT
#define PC_WARN_PCT 70
#endif
#ifndef PC_CRIT_PCT
#define PC_CRIT_PCT 90
#endif
#ifndef PC_WARN_TEMP
#define PC_WARN_TEMP 75
#endif
#ifndef PC_CRIT_TEMP
#define PC_CRIT_TEMP 88
#endif

constexpr int32_t PC_NA = -1; // "no data" in every numeric field

// The sub-pages of the PC page (the knob steps through them)
enum PcSub : uint8_t
{
    PC_SUB_OVERVIEW = 0, // CPU / RAM / GPU / disk bars, network speed, uptime, ping
    PC_SUB_CPU,          // big load, temperature / clock / power / fan, history graph, per-core bars
    PC_SUB_GPU,          // load, VRAM, temperature / fan / power
    PC_SUB_MEMDISK,      // RAM, swap, drives, disk speed
    PC_SUB_NET,          // network name, IP, download / upload, graph, ping
    PC_SUB_SYSTEM,       // names, uptime, battery, busiest programs
    PC_SUB_MEDIA,        // now playing, volume, microphone
    PC_SUB_COUNT
};

constexpr uint8_t PC_HIST = 60; // history samples (one per second) for the graphs
constexpr uint8_t PC_MAX_CORES = 32;
constexpr uint8_t PC_MAX_DRIVES = 4;

struct PcDrive
{
    char name[10];
    int32_t totalGb, usedGb;
};

struct PcProc
{
    char name[16];
    int16_t pct;
};

struct PcData
{
    // CPU
    int16_t cpu, cpuTemp, cpuMhz, cpuWatt, cpuFan; // % / C / MHz / W / rpm
    uint8_t coreCount;
    uint8_t core[PC_MAX_CORES]; // % per core
    // RAM
    int16_t ram, swap; // %
    int32_t ramUsedMb, ramTotalMb, swapUsedMb, swapTotalMb;
    // GPU
    int16_t gpu, gpuTemp, gpuFan, gpuFanPct, gpuWatt, gpuMhz; // gpuFan in rpm, gpuFanPct in % (a card reports one of them)
    int32_t vramUsedMb, vramTotalMb;
    // disks
    uint8_t driveCount;
    PcDrive drive[PC_MAX_DRIVES];
    int32_t diskReadKb, diskWriteKb; // KB/s
    int16_t diskTemp;
    // network
    int32_t rxKb, txKb; // KB/s
    int16_t pingMs;
    char ip[16];
    char netName[24];
    char netType; // 'W' wifi, 'E' ethernet, 'O' other, 0 unknown
    // system
    uint32_t uptimeS;
    int16_t procCount;
    int16_t battery;  // %, -1 = no battery
    int8_t charging;  // -1 unknown / no battery, 0 no, 1 yes
    int32_t idleS;    // seconds without keyboard / mouse input, -1 unknown
    int8_t locked;    // 1 = the screen is locked, -1 unknown
    uint8_t topCpuN, topMemN;
    PcProc topCpu[3], topMem[3];
    char host[24], os[28], user[20], cpuName[28], gpuName[28];
    // media
    char mTitle[64], mArtist[40];
    int8_t mState; // -1 nothing, 0 stopped, 1 playing, 2 paused
    int16_t volume; // %
    int8_t muted, micMuted; // 1 = muted, 0 = no, -1 unknown
    // history of the last PC_HIST seconds, newest last (hLen = how many are valid)
    uint8_t hLen;
    uint8_t hCpu[PC_HIST], hRam[PC_HIST];
    uint32_t hRx[PC_HIST], hTx[PC_HIST];
};

void pc_link_init();                // once in setup(), before the tasks start
void pc_link_tick();                // from the touch task (every ~10 ms): reads the serial port, parses, tracks the connection
bool pc_link_connected();           // data is arriving (the PC page may be shown)
uint32_t pc_link_rev();             // changes with every valid packet (the display redraws when it changed)
bool pc_link_get(PcData &out);      // a copy of the latest data; false when not connected
uint8_t pc_link_connect_count();    // how many times the computer has connected since boot (a new connection = +1)

// Which sub-page of the PC page is up (set by the knob in touch.cpp, read by the display)
uint8_t pc_ui_sub();
void pc_ui_set_sub(uint8_t sub);
