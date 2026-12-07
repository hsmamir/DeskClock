#pragma once

// Battery monitor: reads the battery voltage through a resistor divider on one ADC pin (BATTERY_ADC_PIN in pins.h).
// Wiring:   battery +  --[ R1 ]--+--[ R2 ]-- GND
//                                |
//                              ADC pin  (+ 100 nF capacitor from this point to GND)
// Voltage divider rule:  Vpin = Vbat * R2 / (R1 + R2)   ->   Vbat = Vpin * (R1 + R2) / R2
//
// Also decides WHEN the robot reacts to a low battery (battery_tick() injects the LOW_BATTERY pet reaction).

#ifndef BATTERY_TICK_S
#define BATTERY_TICK_S 2 // seconds between readings (main.cpp: batteryTask)
#endif

void battery_init();      // sets up the ADC pin and takes the first reading
void battery_tick();      // call every BATTERY_TICK_S seconds (about 16 samples, a few ms)
bool battery_present();   // false when the pin reads ~0 V (no battery connected / divider missing)
float battery_voltage();  // whole pack voltage in volts, smoothed (0 when not present)
float battery_voltage_now(); // the last single reading, not smoothed (0 when not present)
float battery_cell_voltage(); // smoothed voltage of one cell (pack / BATTERY_CELLS)
float battery_min_voltage();  // lowest / highest smoothed pack voltage since boot (0 when none yet)
float battery_max_voltage();
int battery_cells();      // BATTERY_CELLS
int battery_percent();    // 0..100 from the Li-ion curve (per cell), -1 when not present
bool battery_low();       // present and at or below BATTERY_LOW_PERCENT (20)
bool battery_critical();  // present and at or below BATTERY_CRITICAL_PERCENT (10)
// 0 = no battery, 1 = good, 2 = low, 3 = critical (for the screens and the web page)
int battery_level();
