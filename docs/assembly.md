# DeskClock Assembly Notes

Notes for building the reference enclosure in [`3d-models/STL_PRINT/`](../3d-models/README.md). Things that have not been written down yet are listed under "Still to be documented"; please add them when you build one.

## General requirements (apply to any enclosure)

- The enclosure must be serviceable; the ESP32 should remain accessible for USB programming.
- Wires must not be trapped between enclosure halves.
- The display PCB must be supported without pressure on the LCD glass.
- The SG90 horn must move through its required range without contacting the case.
- The speaker must be secured while leaving its sound outlet unobstructed.
- The touch pad must have no metal or thick material over its sensing pad, and the knob must turn freely and its push button must not be permanently pressed by the case.

## Parts to print

One of each, 11 files. The colour is the suggestion from the file name: **cream** for the outer shells, **dark** for the plates and covers
around the display and the knob, **any** for the internal parts.

| #  | File                                   | Part                | Suggested colour |
| -- | -------------------------------------- | ------------------- | ---------------- |
| 01 | `01_A_BODY_body-shell_cream.stl`       | Body shell          | cream            |
| 02 | `02_A3_TOPCAP_top-cap_cream.stl`       | Top cap             | cream            |
| 03 | `03_B_BOTTOM_bottom-cover_dark.stl`    | Bottom cover        | dark             |
| 04 | `04_C_FRONT_front-module_dark.stl`     | Front module        | dark             |
| 05 | `05_D_SHELF_electronics-shelf_any.stl` | Electronics shelf   | any              |
| 06 | `06_E_SERVO_servo-bracket_any.stl`     | Servo bracket       | any              |
| 07 | `07_F_NECK_neck-plate_dark.stl`        | Neck plate          | dark             |
| 08 | `08_G_HEAD_head-shell_cream.stl`       | Head shell          | cream            |
| 09 | `09_H_DISPLAY_display-plate_dark.stl`  | Display plate       | dark             |
| 10 | `10_I_REAR_rear-dome_cream.stl`        | Rear dome           | cream            |
| 11 | `11_J_KNOB_knob_dark.stl`              | Knob (rotary cap)   | dark             |

Judging by the part names (not yet confirmed by an assembly guide): the **body** group is 01-05 (shell, top cap, bottom cover, front module, electronics shelf), the **servo bracket** (06) and **neck plate** (07) connect it to the **head** (08-10: head shell, display plate, rear dome), and the **knob** (11) is the rotary encoder cap.

## Electronics that go in

ESP32 DevKit, ST7735 display, JQ6500 + speaker, SG90 servo, TTP223 touch pad and KY-040 knob. Pins: [`include/pins.h`](../include/pins.h) and the main README.
Wire the electronics and flash the firmware **before** closing the case, and test the display, sound, servo and knob on the bench first.

## Network after assembly

With the case closed you do not need a USB cable to change the WiFi:

- Settings page (`http://deskclock.local/`) -> *System* tab -> **Change WiFi network**: forgets the saved network and restarts; join the `DeskClock` access point and pick the new network. Settings, alarm and reminders are kept.
- Or hold the knob pushed in while powering on.
- **Factory reset** (the same tab, or Control shade -> System) erases everything, including the WiFi.

## Still to be documented

- Screw sizes and lengths, heat-set inserts or nuts, if used
- Print orientation and slicer settings (layer height, walls, infill, supports)
- Exact assembly order and cable routing
- Photos of the finished assembly
- Validation status (printed, test-fitted, fully tested) and known limitations

