# Desktopia – standing desk firmware

Two boards, two firmwares, linked by an RJ11 cord (project overview: [../README.md](../README.md)):

- **Motherboard** ([desktopia/](desktopia/README.md)): RP2040 (3.3 V I/O), arduino-pico core, PlatformIO. Drives
  the motor (DIR + PWM) and switches its driver's supply, watches the motor current (INA226), reads the height with a
  VL53L1CB, runs the state machine and decides what the screen shows.
- **HMI board** ([desktopia_HMI/](desktopia_HMI/README.md)): RP2040, arduino-pico core. Draws the round GC9A01 screen,
  reads the 5 buttons and answers the motherboard over RS-485.
- **Shared** (`shared/hmi_link/`): the link protocol and the screen model, compiled into both.

![UI preview](docs/ui_preview.png)

| Up | Down | Long press: save | Going to a preset | Asleep |
|---|---|---|---|---|
| ![Up](docs/anim_up.gif) | ![Down](docs/anim_down.gif) | ![Save](docs/anim_save.gif) | ![Go to preset](docs/anim_goto.gif) | ![Asleep](docs/anim_idle.gif) |

*(Produced by the real display code, rendered pixel by pixel by the emulator in `sim/`. In the "going to a preset" film
the desk moves 3 times faster than the real one.)*

## Operation

| Action | Result |
|---|---|
| **Up / Down** held | the desk moves as long as the button is held; ramped start (*soft start*); green / orange chevrons scroll on screen |
| **Preset 1-3, short press** (< 400 ms) | the desk goes to the saved height, slowing down progressively over the last 80 mm; a gold "ding" on arrival (also when it is there already) |
| **Preset 1-3, long press** | after 400 ms a floppy appears and a ring of 24 segments fills up; at 2 s: saved to EEPROM, then *SAVED* screen |
| release before the gauge is full | nothing is saved, nothing moves |
| **Up + Down** (or any button) during an automatic move | stop (300 ms ramp); nothing starts again until every button is released |
| Up + Down together | nothing moves until both are released |
| RJ11 cord pulled out | the motor stops at once (≈ 40 ms); no message (the HMI board has no power without the cord) |
| no move for 5 min | the motor driver's supply is switched off; the next move switches it on again and starts 0.1 s later |
| motor current above 8 A | PWM and driver supply cut within ~20 ms, **OVERCURRENT** screen |

PWM capped at **60 %**, direction **1 = up / 0 = down** (change in `config.h`).

## Screen

Pixel art: one logical pixel is a 4 × 4 block of the 240 × 240 panel, so the HMI board draws a 60 × 60 frame and
sends only the blocks that changed. The layout never moves:

- the height in the middle, big digits with a drop shadow; a digit that changes during a move rolls in;
- the **ring**: the height between `HEIGHT_MIN_MM` (empty) and `HEIGHT_MAX_MM` (full), filled from 6 o'clock on both
  sides, with a mark for each saved preset;
- the **pills 1-2-3** below the number, one per preset button: dotted = never saved, gold = the desk is on it.

Colours: green going up, orange going down, cyan while saving, gold for the presets, lavender at rest. After 20 s at
rest, "Zz" rise above the height and a shine runs up the ring. Timings and sprites: `desktopia_HMI/src/scene.cpp`.
Boot, notice and fault screens are plain text in the same colours.

## File layout

```
firmware/
  desktopia/                     motherboard (RP2040), PlatformIO project
    include/board_pins.h         pinout extracted from the schematic (GPIO numbers)
    include/config.h             ALL motherboard settings, overridable with -DNAME=value in platformio.ini
    src/main.cpp                 setup() / loop()
    src/hmi_link.*               RS-485 master: screen content out, button levels in
    src/buttons.*                debounce + short / long press
    src/tof_sensor.*             VL53L1CB via the ST driver (STM32duino VL53L1X lib) + median filter
    src/motor.*                  DIR + PWM slice, soft start / soft stop, direction-change protection, driver supply
    src/current_monitor.*        INA226: alert threshold, I_ALERT interrupt handler that cuts the motor, current reading
    src/presets.*                EEPROM emulation in flash (magic + version + CRC-8)
    src/desk_controller.*        state machine, speed profile, safety checks
    src/watchdog.*               timer interrupt cuts the PWM at 500 ms, the RP2040 watchdog resets at 1 s
  desktopia_HMI/                 HMI board (RP2040), PlatformIO project
    include/hmi_pins.h           pinout extracted from desktopia_HMI.kicad_sch
    include/hmi_config.h         HMI settings (link timing, debounce, screen)
    src/main.cpp                 core 0: link + buttons, core 1: screen; RP2040 watchdog
    src/hmi_app.*                link slave, A/B polarity detection, NO LINK screen, hand-over to core 1
    src/display.*                picks the screen: pixel art (scene + canvas) or text (boot, notice, fault)
    src/scene.*                  the pixel-art screens and their animations, sprites and fonts
    src/canvas.*                 60 x 60 frame of 4 x 4 blocks, palette, sends only what changed
    src/gc9a01.*                 panel driver
    src/ui_text.*                the strings behind the text numbers sent by the motherboard
  shared/hmi_link/               hmi_protocol.* (frames, CRC, UiModel packing), ui_model.h; found by both projects
                                 through lib_extra_dirs = ../shared
  sim/                           PC simulation bench of BOTH boards (see below)
  docs/                          UI preview and animations above, built by sim/preview.sh
```

## The link (RS-485 over an RJ11 cord)

The 12-pin FFC is replaced by a **6-conductor RJ11 cord (6P6C, sometimes sold as "RJ12")**. The motherboard has an
RJ11 jack, the cord is soldered to the HMI board (it sits at 45° under the desk edge, see its README). Each board has an
RS-485 transceiver: SP3485EN (3.3 V) on both boards, ±15 kV ESD on A/B, a JLCPCB *Basic* part.

| Pin | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Signal | +5V | GND | A | B | GND | +5V |

- **Why RS-485**: the data travel as a differential pair next to a 20 A PWM motor. The common-mode rejection and the
  ±7 V common-mode range of RS-485 make a 2 m cord a non-issue; plain UART levels would pick up the motor noise.
- **The pin-out is symmetric**. Standard telephone cords are *reversed* (pin 1 ↔ 6, 2 ↔ 5, 3 ↔ 4): with this pin-out a
  reversed cord can never swap +5V and GND, it only swaps A and B. The HMI board detects it by itself. When no valid frame
  has arrived for 150 ms, it inverts its UART pads (`gpio_set_inover` / `gpio_set_outover`); the link is up again
  within ~150 ms. Straight or reversed cords both work, with nothing to configure.
- 4-conductor cords (6P4C) do **not** work: they carry neither pin 1 nor pin 6.
- **Never plug the motherboard jack into a telephone wall socket** (ringing voltage).

**Protocol** (`shared/hmi_link/hmi_protocol.h`): 250 000 baud 8N1 (exact on both MCUs), half duplex, the motherboard is
the only master. Every 10 ms it sends a *State* frame (the screen content: screen, arrow, height, gauge, text numbers,
preset heights, ring range; 27 bytes). The HMI board answers within ~0.2 ms with a *Buttons* frame (debounced levels;
8 bytes). Frames: `0xA5 | type | len | payload | CRC-16/CCITT`. A frame with a bad CRC is dropped; the next poll comes
10 ms later. Protocol version 2: flash **both** boards after an update (with different versions the frames do not
match: the HMI board shows NO LINK and nothing moves).

**When the link fails**:

| Situation | Motherboard | HMI board |
|---|---|---|
| cord pulled out | no answer for 40 ms → buttons unknown → motor stopped (≈ 40 ms) | unpowered |
| cord back in | link up after the HMI boot; buttons trusted again after 100 ms of stable link, and only once every button is released | splash screen, then the normal screen |
| data pair broken, power OK | same as cord pulled out | **NO LINK – check the cable** after 0.5 s |
| corrupted bytes | the frame is dropped, the next poll comes 10 ms later | same |

No fault screen is shown for a lost link: without the cord the HMI board has no power, so there is nobody to show it
to, and once the cord is back a message would only state the obvious.

## Pinout

Motherboard (`hardware/desktopia/desktopia.kicad_sch`):

| Function | Schematic label | GPIO (QFN pin) | Firmware |
|---|---|---|---|
| Motor PWM | `Mpwm` (J6-2, JP3 → U7 EN) | GP17 (28) | PWM slice 0 B |
| Motor DIR | `Mdir` (J6-1, JP2 → U7 PH) | GP16 (27) | HIGH = up (`MOTOR_DIR_UP_LEVEL`) |
| Motor driver supply | `MOTOR_PWR` (Q4 → Q5, J5) | GP20 (31) | HIGH = driver powered |
| Motor current alert | `I_ALERT` (U6-3, INA226) | GP27 (39) | falling edge: PWM and driver supply cut |
| Bridge sleep / fault | `nSLEEP` / `nFAULT` (U7) | GP18 (29) / GP19 (30) | not driven yet: the bridge sleeps |
| ToF data ready | `TOF_INT` (U3 GPIO1, through Q3) | GP11 (14) | not used yet (the ToF is polled over I2C) |
| ToF I2C SDA / SCL | `TOF_SDA` / `TOF_SCL` (Q2 / Q1 → U3) | GP12 (15) / GP13 (16) | `TOF_WIRE` = Wire (I2C0) |
| INA226 I2C SDA / SCL | `INA_SDA` / `INA_SCL` (U6) | GP26 (38) / GP23 (35) | `INA_WIRE` = Wire1 (I2C1) |
| RS-485 RO → RX | `RX` (U5-1, RO) | GP9 (12) | `HMI_SERIAL` = Serial2 (UART1) |
| RS-485 DE + /RE | `DE` (U5-2, U5-3) | GP8 (11) | HIGH = drive the bus |
| RS-485 DI ← TX | `TX` (U5-4, DI) | GP4 (6) | `HMI_SERIAL` = Serial2 (UART1) |

Free: GP0-GP3, GP5-GP7, GP10, GP14, GP15, GP21, GP22, GP24, GP25, GP28, GP29. Any GPIO takes an interrupt
(`attachInterrupt()`). The map follows the PCB placement (hardware README, *PCB*); `board_pins.h` checks at compile time
that the I2C and UART pins belong to the controller of `TOF_WIRE`, `INA_WIRE` and `HMI_SERIAL`.
I2C: two buses, one per sensor, so that a ToF holding its bus low cannot blind the current monitor. VL53L1CB at `0x29`
(`0x52` in 8-bit notation) on I2C0, behind the BSS138 level shifters Q1 / Q2 (2.8 V side, pull-ups to its AVDD; R1 / R5
to +3V3 on the RP2040 side); INA226 current monitor U6 at `0x40` (A0 = A1 = GND) on I2C1, pull-ups R33 / R34 to +3V3.
After the ST init, the firmware puts the sensor's I2C and GPIO1 pads in 2V8 mode (bit 0 of 0x2E / 0x2F) and reads them
back. The INA226 measures the motor supply across the 2 mΩ shunt R23 (±41 A full scale,
1.25 mA/bit with a calibration of 2048). The firmware programs its alert threshold and checks its settings every second.
The 5 V sent to the HMI board goes through the PTC F1 (500 mA). R14 / R17 (4.7 kΩ) bias the bus when nobody drives
it; R16 (120 Ω termination) is not fitted (only for cords over ~5 m; then R14 / R17 = 680 Ω).

HMI board (`hardware/desktopia_HMI/desktopia_HMI.kicad_sch`, RP2040):

| Function | Name in `hmi_pins.h` (the schematic wires them, no labels) | GPIO |
|---|---|---|
| RS-485 DI / RO / DE + /RE | `LINK_TX` / `LINK_RX` / `LINK_DE` | GP0 (UART0 TX) / GP1 (UART0 RX) / GP2 |
| SW2 Up / SW3 Down | `BTN_UP` / `BTN_DOWN` | GP11 / GP12 |
| SW4-SW6 Preset 1-3 | `BTN_PRESET1..3` | GP13 / GP14 / GP15 |
| Screen CS / SCK / MOSI / DC / RST | `LCD_*` | GP17 / GP18 / GP19 / GP20 / GP21 (SPI0) |

Buttons switch to GND, with the RP2040 internal pull-ups, and are debounced on the HMI board (15 ms). The screen is still
powered from the 5 V (the module regulates its own 3.3 V); its logic is now 3.3 V from the RP2040.
Power: the 5 V comes from the cord, a 3.3 V LDO (XC6206P332) feeds the RP2040, the flash (W25Q128JV, 16 MB; the firmware uses 2 MB) and the
transceiver. The USB-C (through Schottky D1) only powers the board while it is flashed on the bench.

## Build and flash

Motherboard (from `desktopia/`):

```bash
pio run                                   # build (env desktopia): .pio/build/desktopia/firmware.uf2
pio run -t upload                         # USB (picotool), the board resets into its bootloader by itself
pio run -e desktopia_debug -t upload      # same + logs on the USB serial port (115200 baud, TX only)
pio run -e desktopia_motor_test -t upload # motor bench test, height sensor bypassed (see below)
pio device monitor
```

First flash of a new motherboard: hold **BOOT1**, press **RST1** (or plug the USB-C cable), release BOOT1. The board
shows up as a USB drive (RPI-RP2): run `pio run -t upload` or copy `firmware.uf2` onto it. The USB-C port powers the
+5V rail through D5 (the logic, the sensor and the HMI board through the cord, not the motor): no 24 V is needed to
flash or to work on the firmware. With 24 V present the TPS5430 takes over. SWD is not
brought out on either board.

HMI board (from `desktopia_HMI/`, the RP2040 platform and toolchain are downloaded on the first build):

```bash
pio run                                   # build (env hmi): .pio/build/hmi/firmware.uf2
pio run -t upload                         # board in bootloader mode, see below
```

First flash of a new HMI board: hold **BOOT** (SW1), plug the USB-C cable, release BOOT. The board shows up as a USB
drive (RPI-RP2), then run `pio run -t upload` or copy `firmware.uf2` onto the drive. Later updates: the same.

Dependencies: the ST driver (`stm32duino/VL53L1X` 2.0.1, ULD), pinned to its tag; Max Gerhardt's
`platform-raspberrypi` with Earle Philhower's arduino-pico core for both boards.
Size: motherboard ≈ 53 KB of flash, ≈ 10 KB of RAM; HMI board ≈ 54 KB of flash, ≈ 19 KB of RAM.

## Main settings

Motherboard (`desktopia/include/config.h`):

| Parameter | Default | Purpose |
|---|---|---|
| `MOTOR_DIR_UP_LEVEL` / `MOTOR_DIR_DOWN_LEVEL` | HIGH / LOW | DIR level to go up / down |
| `MOTOR_PWM_MAX_PERCENT` | 60 | absolute duty-cycle ceiling |
| `MOTOR_PWM_MIN_PERCENT` | 10 | smallest PWM that still moves the desk (end of approach) – **to be tuned** |
| `MOTOR_PWM_FREQ_HZ` | 4000 | PWM frequency, 20 kHz max (MD10C R3); lower = cooler driver, more whine (see below) |
| `MOTOR_SOFT_START_MS` / `MOTOR_SOFT_STOP_MS` | 1500 / 300 | 0→max and max→0 ramps |
| `APPROACH_DISTANCE_MM` / `TARGET_TOLERANCE_MM` | 80 / 2 | start of slowdown / stop within ± |
| `TOF_HEIGHT_SIGN` / `TOF_HEIGHT_OFFSET_MM` | +1 / 0 | height = OFFSET + SIGN × measured distance |
| `HEIGHT_MIN_MM` / `HEIGHT_MAX_MM` | 640 / 1200 | software end stops: **must be set inside the real travel** |
| `PRESET_SHORT_PRESS_MAX_MS` / `PRESET_LONG_PRESS_MS` | 400 / 2000 | press thresholds |
| `MOTOR_CURRENT_LIMIT_MA` | 8000 | INA226 alert: PWM and driver supply cut above it – **to be tuned** (see *First power-up*) |
| `MOTOR_POWER_IDLE_OFF_MS` | 300000 | driver supply switched off after this long without a move (5 min) |
| `MOTOR_POWER_SETTLE_MS` | 100 | driver supply switched on → first PWM |
| `CURRENT_MONITOR_REQUIRED` | 1 | 1 = no move while the INA226 does not answer |
| `HMI_POLL_PERIOD_MS` | 10 | one exchange with the HMI board every 10 ms |
| `HMI_LINK_TIMEOUT_MS` / `HMI_LINK_SETTLE_MS` | 40 / 100 | link declared down / trusted again |
| `TOF_BYPASS` | 0 | 1 = height sensor ignored for motor control, **bench test only** (see below) |

HMI board (`desktopia_HMI/include/hmi_config.h`): `DISPLAY_ROTATION` (3: screen module mounted with its pin header
towards the buttons), `DISPLAY_SPI_HZ` (20 MHz),
`HMI_DEBOUNCE_MS` (15), `HMI_POLARITY_SWAP_MS` (150), `HMI_NO_LINK_MS` (500), `DISPLAY_SLEEP_AFTER_MS` (20 s at rest
before the "Zz"), `DISPLAY_PRESET_MATCH_MM` (± 10 mm: the desk is "on" a preset), `DISPLAY_ANIM_STEP_MS` (80 ms per
animation frame).

## Motor bench test without the sensor (`TOF_BYPASS`)

To test the motor commands (DIR, PWM, ramps) **without the mechanism coupled to the desk** and without needing a
working distance sensor, build with `-DTOF_BYPASS=1`. A ready-made environment does it, with the PWM limited to 25 %:

```bash
pio run -e desktopia_motor_test -t upload
```

Behaviour in this mode:

- After a reset the screen shows **DESKTOPIA – SENSOR BYPASS** for 3 s, and the compiler prints a warning.
- **Up / Down** held: the motor runs at `MOTOR_PWM_MAX_PERCENT` (with soft start / soft stop) as long as the button is
  held, whatever the height. Releasing the button, or pressing both, stops it.
- **No end stops, no stall / wrong-way / sensor-loss detection**: only the 60 s move timeout, the link loss, the
  current limit and the watchdog remain. The INA226 must answer, as in the normal firmware.
- Presets are disabled (short and long press show *BYPASS – presets off*); the EEPROM is not touched.
- The ToF keeps running: if it is connected, its reading is still displayed (`--.-` otherwise), which helps check
  `TOF_HEIGHT_SIGN` by hand.

> ⚠️ Never use this firmware with the motor coupled to the desk: nothing stops the motor at the mechanical end stops.
> Flash the normal `desktopia` environment again once the test is done.

## Motor driver heating (Cytron MD10C R3)

Ratings: 13 A continuous, 30 A peak (10 s), PWM up to 20 kHz. The board has no heatsink and no current limit.

The driver's losses come from two sources:

- **Switching losses**: at every PWM edge the MOSFETs briefly carry the current and the voltage at the same time. They
  grow **linearly with the PWM frequency**. At 20 kHz (the board's maximum) they are the main source of heat, so the
  default is **4 kHz** (≈ 5× fewer switching losses).
- **Conduction losses**: R<sub>DS(on)</sub> × I². They depend on the motor current, i.e. on the load (lifting the
  desk takes the same torque, so about the same current, whatever the duty). Only a shorter run time reduces them.

Firmware levers, in order of effect:

1. `MOTOR_PWM_FREQ_HZ`: 4000 by default (audible whine). Raising it makes the motor quieter and the driver hotter;
   do not go above 20000 (a `static_assert` refuses it).
2. `MOTOR_PWM_MAX_PERCENT`: counter-intuitively, **a higher duty heats the driver less** for the same lift. The current
   is set by the load, not by the duty, but a higher duty finishes the climb sooner, and at 100 % there is no switching at
   all. Keep it as high as the motor and the desired speed allow.
3. `MOTOR_SOFT_START_MS` / `APPROACH_DISTANCE_MM` / `MOTOR_PWM_MIN_PERCENT`: the soft start and the final approach run
   the motor slowly under full load; keep them short / the minimum duty just high enough.

Hardware levers: a stick-on heatsink on the MOSFETs and some air flow, and short, thick motor and supply wires.

**Measuring the current with a multimeter**: on a PWM drive, a DC ammeter shows an *average*.
In the **motor** wire it is the average motor current. In the **supply** wire it is about *duty × motor current*: at 40 %,
8 A on the supply side means ≈ 20 A in the motor, well above the 13 A continuous rating.

## First power-up (do it in this order)

1. Flash the HMI board on the bench (USB-C, see above): it shows **DESKTOPIA – starting...**, then **NO LINK** after
   0.5 s since there is no motherboard. That proves the screen and the RP2040.
2. **Motor decoupled** from the mechanism (or crank disengaged). First flash of the motherboard with a reduced PWM:
   `build_flags = -DMOTOR_PWM_MAX_PERCENT=25` in the environment being used. Connect the two boards with the RJ11 cord.
3. The screen should show a plausible height that changes when a target is moved in front of the sensor.
   Otherwise: `--.-` = silent sensor (check the 2.8 V sensor rail and the level shifters Q1 / Q2), absurd value = adjust `TOF_HEIGHT_OFFSET_MM`.
4. Press **Up**: the motor must turn in the "up" direction **and** the displayed height must increase.
   A mismatch is detected after 15 mm of travel: **WRONG WAY** screen. Then fix
   `MOTOR_DIR_UP_LEVEL`/`MOTOR_DIR_DOWN_LEVEL` (motor reversed) or `TOF_HEIGHT_SIGN` (height reversed).
5. Pull the cord out while holding Up: the motor must stop at once.
   TP13 (`MOTOR_SW`) must be at 24 V from the first move on, and back at 0 V 5 minutes after the last one.
6. Set `HEIGHT_MIN_MM` / `HEIGHT_MAX_MM` **inside** the mechanical end stops (the firmware slows down before them).
7. Set `MOTOR_PWM_MAX_PERCENT` back to 60, couple the mechanism. If **STALLED** appears at the end of a preset approach,
   the minimum PWM is too low to get the desk moving: increase `MOTOR_PWM_MIN_PERCENT` by 3-5 points.
8. Test saving a preset (long press) then recalling it from another height, in both directions.
9. Tune the current limit: with `desktopia_debug`, the serial port logs `motor mA` every 250 ms while the driver is
   powered. Climb with the usual load on the desk, note the peak, and set `MOTOR_CURRENT_LIMIT_MA` to about 1.5 × that
   peak. **OVERCURRENT** during normal moves means the limit is too low.

## Built-in protections

- Motor current: the INA226 compares each averaged sample (every 8.8 ms) with `MOTOR_CURRENT_LIMIT_MA` by itself
  and pulls `I_ALERT` low. The `I_ALERT` interrupt then cuts the PWM and the driver supply at once, with register writes
  only, without waiting for the loop. The loop cannot switch them back on before it has seen the alert. Then
  **OVERCURRENT** screen, back to normal after 2.5 s once every button is released. Simulated: cut 12 ms after the
  current crosses the limit.
- No INA226: nothing moves (**NO CURRENT SENSE** notice). Lost while moving: stop within 1 s, fault screen. Its
  settings are checked every second and written again if it has reset.
- Motor driver supply (Q5): on with the first move, PWM 100 ms later; off after 5 minutes without a move, always with
  the PWM at 0. Off while the MCU is in reset or in the bootloader (pull-down R22).
- Loss of the ToF (no valid measurement for 400 ms) or of the HMI link (buttons unknown) → immediate stop, no ramp.
- Wrong direction (15 mm the opposite way), stall (3 mm of progress in 1.5 s while the PWM is above the minimum),
  movement longer than 60 s → immediate stop and fault screen; back to normal after 2.5 s if the cause is gone.
- Software end stops `HEIGHT_MIN/MAX_MM` with slowdown; a button held at the end stop does not restart the motor.
- The direction (DIR) only changes when the PWM is at 0, after 400 ms stopped.
- Two-stage watchdog on the motherboard: if the loop freezes for 500 ms, a timer interrupt cuts the PWM and the driver
  supply; at 1 s the RP2040 hardware watchdog resets the chip (every pin back to an input with its pull-down).
- 2 s watchdog on the HMI board, fed only while both cores make progress. A frozen HMI board stops answering, so the
  motherboard stops the motor.
- A button held while the HMI board powers up is reported as pressed from its first answer, so a reconnection can never
  look like a new press.
- I2C bus with timeout (25 ms). The ST driver loops forever on a NACK: it is only called after a successful address ping.
- No pinch or obstacle detection other than the "no more progress" stall.

## Hardware notes

The boards have their own READMEs: [motherboard](../hardware/desktopia/README.md) and
[HMI board](../hardware/desktopia_HMI/README.md). They cover the blocks, the connectors, the JLCPCB parts, the PCB work
still to do and the known issues (TPS5430 ENA, 5 V loop to measure).

## Assumptions to confirm

- The screen is a **GC9A01 240×240** (7-pin connector: VCC, GND, SCK, MOSI, DC, CS, RST). Otherwise, only `gc9a01.cpp` changes.
- The screen module accepts 3.3 V logic with a 5 V supply (true of the usual modules, which regulate their own 3.3 V).
- The sensor is a **VL53L1CB** (not "VL51"): ST describes it as a superset of the VL53L1X and the ULD driver is used as is.
  The ID read at startup is not enforced (it is shown in debug mode): to be confirmed on the board.
- Height and end stops are expressed in the quantity your setup measures (direction and offset adjustable, see above).

## What has been verified, and what has not

- **Motherboard build** with PlatformIO (platform-raspberrypi, arduino-pico core), all environments, `-Wall -Wextra`
  with no warnings.
- **HMI board build** with PlatformIO (platform-raspberrypi, arduino-pico core), `-Wall -Wextra` with no warnings.
- **PC simulation** (`sim/run.sh`, 923 checks passed) of the real sources of **both** boards against a simulated desk,
  mocks of the RP2040 SDK (GPIO override, PWM slice, repeating timer, watchdog),
  a noisy ToF (outliers and invalid values included), an INA226 with its alert line, two I2C buses (each sensor answers only on its own), the switched driver
  supply, a simulated RS-485 bus and cord, buttons with bounce and an emulated GC9A01 screen. Covered: PWM ramps and ceiling, DIR direction, presets (short / long press, EEPROM, gauge), recall accuracy
  (standard deviation ≈ 2.3 mm with 1-3 mm sensor noise), end stops, faults, `millis()` rollover, screen rendering,
  VL53L1CB pads in 2V8 mode after the init.
  Screen: every pixel-art state read back from the emulated panel (ring colour, chevrons, preset pills and marks,
  floppy and gauge, SAVED, flag and travel left, arrival "ding", Zz), arrival overlay length, "already there" press.
  Link scenarios: frame codec (every single-bit error caught), cord pulled out while moving (motor cut after 36 ms), cord back
  in with a button still held (no movement), boot without the cord, reversed cord (link found in ~150 ms), data pair cut
  (NO LINK on the HMI board), 1 corrupted byte in 500 (no false stop), 20 ms motherboard loop.
  Power scenarios: driver supply on before the first PWM and off 300 s after the last move, never cut with the PWM
  running and never PWM without supply; jammed desk drawing 15 A (cut 12 ms after the 8 A crossing); alert hitting in
  the middle of the loop; INA226 absent at boot, lost while moving, reset; loop stuck while moving (cut at 500 ms by
  the timer interrupt, watchdog reset at 1 s).
- **Schematics**: ERC of both projects, and the exported netlists checked pin by pin by script (for each change, every
  pin outside it keeps exactly its previous connections).
- **Not tested**: on real boards. No trials with the motor driver, the VL53L1CB, the screen module, the transceivers or an
  RJ11 cord. The PCBs are not laid out (see the board READMEs).

## Simulation bench (optional)

```bash
cd sim && ./run.sh     # Linux / WSL, g++; writes emulated screenshots to sim/shots/ (PPM)
SIM_FILM=1 ./run.sh    # the same, and films the animations into sim/shots/anim_*/ (one picture per 80 ms)
./preview.sh           # rebuilds docs/ui_preview.png and docs/anim_*.gif from those pictures (ImageMagick)
```
