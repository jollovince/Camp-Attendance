# Prototype enclosure (3D print), version 2

Parametric OpenSCAD model: [camp_terminal.scad](camp_terminal.scad). Version 2 (2026-12-06) fits the hardware as built: Arduino Mega 2560, a full-size breadboard with the ESP32 plugged into it, 4.0" SPI TFT (ILI9488), RC522 RFID, AS608 fingerprint sensor, microSD module and buzzer. The RTC was removed from the project. The model has not been rendered or printed yet: check it with the steps below first.

## Export STL files

1. Install OpenSCAD (free): https://openscad.org/downloads.html
2. Open `camp_terminal.scad` and press **F5** for a preview. `part = "assembly"` shows the case tilted in its desk stand with placeholder boards.
3. Set `part` to `shell`, `lid` or `stand`, press **F6** (Render), then File → Export → Export as STL.

| Part | Size (mm) | Print orientation |
|---|---|---|
| `shell`: back box | 200 × 200 × 69 | Open side up |
| `lid`: front panel (TFT, RFID, fingerprint) | 200 × 200 × ~7 | Face down |
| `stand`: desk stand, 20° tilt | 140 × ~140 | Flat base down |

All parts fit a 220 × 220 mm bed and need no supports. Suggested settings: PLA or PETG, 0.2 mm layers, 3 walls, 20 % infill.

## Layout

Front panel: engraved **CAMP OF COFFEE** label, laid out like a time clock: TFT window top-left, upright recessed fingerprint pocket to the right of the screen, lower than it (the sensor sits 9 mm behind the face, like a time clock), with a **PLACE FINGER** label below it, and the **TAP CARD** zone under the screen (RC522 behind 1.2 mm of plastic).

Inside the back box:

| Part | Place | Mounting |
|---|---|---|
| Arduino Mega 2560 | Bottom-left | 6 standoffs (M3 × 6). USB-B and DC jack openings on the left wall |
| Breadboard (163 × 55 × 10 mm) with ESP32 | Top, full width | Low frame plus the breadboard's own adhesive back. Put the ESP32 at the right end with its USB facing the right wall: a long slot there fits the cable |
| microSD module | Bottom-right | Guide rails; card slot reached through the right wall |
| Buzzer | Top wall | Locating ring behind a round grill; hot glue |
| TFT | Back of the front panel | 4 standoffs, M2.5 or M3 × 6 screws |
| RC522 | Back of the front panel, under the screen | Pocket; flat back side to the panel; hot glue |
| AS608 (45 × 23.5 × 20.5 mm, no ears) | Back of the front panel, right of the screen, standing up | Socket at the back of a 6 mm well; sloped glass end DOWN, seen through the 19 × 28 mm upright opening; cable exits at the top; hot glue |

Extra: spare 10 mm cable hole and vents on the left wall, vents on the top wall, two keyholes on the back for wall mounting.

## Measure before printing

Values marked `MEASURE` in the file are estimates: TFT glass height and screen offset, RC522 board, AS608 glass position inside the opening, microSD board, buzzer diameter, and the height of the ESP32's USB plug above the case floor. A small test print of the front panel (TFT window and pockets) saves filament before printing the full case.

## Hardware

- 4 × M3 × 10 countersunk self-tapping screws (lid to shell)
- 6 × M3 × 6 self-tapping screws (Mega)
- 4 × M2.5 or M3 × 6 screws (TFT)
- Hot glue or double-sided foam tape
