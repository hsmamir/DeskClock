# DeskClock 3D Models

This folder is the home for community-created, 3D-printable parts for DeskClock.

## What we need

The goal is a practical, attractive enclosure for the existing hardware:

- ESP32 development board (`esp32dev`, 4 MB flash)
- 1.8-inch ST7735 TFT display, 128 × 160 pixels
- JQ6500-16P audio module and small speaker
- Hobby servo (for example, SG90) for the moving head
- TTP223 touch module (Pet + snooze) and KY-040 rotary encoder module (pages)

The current wiring and GPIO assignments are documented in the main README and `include/pins.h`. Please check the actual dimensions of your own modules before finalizing a design: boards and displays sold under the same name can have different PCB outlines, mounting holes, and component clearances.

## The enclosure in this repository

The printable parts of the desktop-robot enclosure (a body with a servo-driven rotating head that carries the display) are in
[`STL_PRINT/`](STL_PRINT/). One print of each file makes one DeskClock; the file names start with the print/assembly order
and end with the suggested colour (`cream`, `dark`, or `any`):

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

Assembly notes are in [`../docs/assembly.md`](../docs/assembly.md). The editable CAD source is not part of this folder yet;
if you have it, please add it next to `STL_PRINT/` (see the folder conventions below).

## Suggested deliverables

For each design, please provide:

- Editable CAD source (native file and/or STEP)
- STL files for each printable part
- A few renders or assembly photos
- Print orientation and recommended settings
- Fastener sizes, inserts, and any extra hardware required
- Notes on fit, cable routing, speaker openings, button access, display visibility, and servo movement

## Folder conventions

The reference enclosure lives in `STL_PRINT/`. Organize each additional design in its own folder, for example:

```text
3d-models/
  README.md
  STL_PRINT/            (reference enclosure, print-ready STL files)
  designs/
    compact-enclosure/
      source/
      stl/
      renders/
      README.md
```

Do not overwrite another contributor's design. Use a descriptive folder name and mention the designer in its README.

## Design considerations

- Keep the TFT display visible and securely mounted.
- Leave access for USB programming and power.
- Provide clearance for the servo's full movement and avoid pinching wires.
- Keep the speaker grille acoustically open.
- Make the three buttons easy to reach and identify.
- Allow the enclosure to be opened for repair and firmware updates.
- Consider printability without excessive supports and use sensible wall thicknesses.
- Avoid assuming that a CAD render proves fit: mark the design as “untested” until a physical test-fit has been completed.

## How to submit a design

Open an Issue using the **3D Design Proposal** template before starting a large design. Once the design is ready, submit a Pull Request and include the files and checklist described in [`CONTRIBUTING.md`](../CONTRIBUTING.md).

## Current status

`STL_PRINT/` is the reference enclosure for the current hardware. Its fit has not been recorded in this repository yet: treat it as **untested** until the designer (or a builder) reports a physical test-fit in an Issue or in [`../docs/assembly.md`](../docs/assembly.md). There are no official dimensioned drawings yet, so keep checking your own modules against [`../docs/hardware-measurements.md`](../docs/hardware-measurements.md). Alternative designs are still welcome; open an Issue first.
