# Milkjam

**English** | [日本語](README_JA.md) | [Manual (EN)](MANUAL.md) | [マニュアル (JA)](MANUAL_JA.md)

An **Raspberry Pi Pico 2 W (wireless)** version based on IchigoJam BASIC 1.6.1 (4K edition).
A BASIC for IoT starter kits that integrates WiFi, sensors, ThingsBoard telemetry, OLED display and SD card storage on a single Pico 2 W.

📖 **See [MANUAL.md](MANUAL.md) for detailed usage instructions**

## Hardware
- **Raspberry Pi Pico 2 W** (RP2350A + CYW43439 WiFi, 4MB flash)
- On Pico 2 W, **GPIO 23/24/25/29 are used by the on-board WiFi chip (CYW43)** and are not available for other purposes (the on-board LED is driven via the WiFi chip; the GP2 LED mapping still works)
- I2C sensors connect to GP4 (SDA) / GP5 (SCL)
- External temperature sensor DS18B20: GP27 (shared with IN1, toggle with `EJ DS18B20 1`)
- OLED (SSD1306 128x64): shared I2C bus on GP4/GP5 (address 0x3C)
- RTC (DS3231): shared I2C bus on GP4/GP5
- **SD card** (FAT32): GP6/8/10/11 + GP7 (card detect) — time-shared with IN3/IN4/OUT1/OUT3/OUT4 (toggle with `SDON`/`SDOFF`)
- All other pin assignments are identical to IchigoJam_P (GP26-28 usable as ADC)

Supported sensors (all optional; only connected ones are detected):
BME280 (temp/humidity/pressure) / BH1750 (lux) / LTR390 (lux2/UV) / VL53L0X (distance) / DS18B20 ×2 (waterproof temp) / DS3231 (RTC)

## Features

### Display (4 modes, switch with the `SWITCH` command)
| Mode | Output | Pins | Clock |
|---|---|---|---|
| `SWITCH 0` | **DVI (HDMI)** 720x480p60 (TV-compatible 480p) | GP12-19 (Pico DVI sock) | 270MHz |
| `SWITCH 1` | **NTSC composite** | GP3 (75Ω+560pF external circuit) | 157.5MHz |
| `SWITCH 2` | **TFT LCD ILI9341 / ST7789 (2.8" 320x240)** | GP12-16 (**exclusive with HDMI**) | 270MHz |
| `SWITCH 3` | **WEB** — NTSC output continues + the same screen is shown in a web browser via the built-in WiFi AP (with keyboard input) | GP3 + WiFi | 157.5MHz |

- `SWITCH 2,1` rotates the TFT by 180°. `SWITCH 2,<flip>,<type>` also selects the panel type (3rd argument): `0`=ILI9341, `1`=ST7789 2.8-inch 320x240 (with INVON), `2`=ST7789 (no INVON) — switch between `1` and `2` if the display appears black/white inverted. The mode, rotation and panel type are saved to flash and restored on the next boot
- **WEB display mode** (`SWITCH 3`): while the NTSC composite output keeps running locally, the board becomes a WiFi access point (default SSID `Milkjam-xxxx` / pass `12345678`, change with `EJ SETAPSSID` / `EJ SETAPPASS`) and serves `http://192.168.4.1`, which shows the **same screen as NTSC in a web browser** and accepts **keyboard input from the browser** (WebSocket, 20fps row-diff updates — animations during RUN stay live; monochrome/zoom VIDEO 1-4 and color VIDEO 9/10 `COLOR`/`PAL`/`ATTR` are reproduced exactly like NTSC). Switching to `SWITCH 0-2` stops the AP and reconnects to the home WiFi if configured (ThingsBoard/NTP pause while the AP is active — see MANUAL.md chapter 3 / MANUAL_JA.md chapter 3)
- **LCDON / LCDOFF commands** (new): the TFT LCD (GP12-16) shares pins with the HDMI sock (GP12-19), so they are used **exclusively**
  - `LCDON` — enable the LCD and switch to LCD mode. `SWITCH 0` (HDMI) is blocked afterwards (message only)
  - `LCDOFF` — disable the LCD (switches to HDMI if in LCD mode). `SWITCH 2` (LCD) is blocked afterwards
  - NTSC (GP3) is always switchable (not a shared pin). The default is LCDOFF (DVI/HDMI); the lock state and display mode are saved to flash and restored on reboot
- **WS.LED** (WS2812B): **official IchigoJam spec** — `WS.LED n{,repeat}` sends n LEDs of GRB data from array [0] (up to 119 LEDs), fixed to **OUT1 (GP8)**. **Driven by PIO**, so long LED tapes do not disturb the display or USB keyboard. Blocked while SDON (OUT1 is shared with the SD MISO). Other ports (OUT2-6, LED/GP2, OUT9-11) and the Pico 2 W on-board LED (CYW43) are available via `NEO.SETUP` (NEO port 0=on-board LED)
- **WS2812 extended commands** (ported from IchigoJam-RP2040Zero-NTSC): `NEO.BRIGHTNESS` (global brightness 0-255 for NEO.* / NEOSCROLL.* output), `NEO.*` (strip control with RGB555 packed colors and color symbols), `NEOSCROLL.*` (dot-matrix text scrolling, IchigoJam 8x8 font and `NEOSCROLL.CHR`), `RGB()` (RGB332 conversion). See `docs/NEO_JA.md` (Japanese)
- **PCA9685 / DISTANCE**: `PCA9685.SETUP/SETFREQ/PWM` (I2C 16ch PWM/servo, `docs/PCA9685_JA.md` in Japanese), `DISTANCE(trig,echo)` (HC-SR04 ultrasonic distance in cm)

### SD card (`SDON` / `SDOFF`, slots 200-299)
- `SDON` — initialize the card (FAT32). I/O commands on the shared pins (IN3/IN4/OUT1/OUT3/OUT4) are blocked
- `SDOFF` — release the card and restore the I/O pins
- `SAVE 200` → P200.IJB (binary) / `SAVE 200,1` → **P200.BAS (ASCII text, UTF-8, PC-friendly)**
- `LOAD 200` / `LRUN 200` — prefers .IJB, falls back to .BAS automatically
- `FILES` — lists the SD card while SDON
- Shares SPI1 with the TFT LCD; the display update pauses only during SD read/write
- Card detect: GP7 (CD pin of the SD module, or tie to GND for "always inserted")

### BASIC (based on the IchigoJam_P 4K edition)
- 4096-byte program area, extended array variables [0]-[357], `IR.IN` / `ENV.IN`, etc.
- Storage: internal flash 25 slots (0-24) / external EEPROM (100-131) / **SD card (200-299)**
- `VER()` = 16130 / `VER(1)` = 9 (RP2350)

### IOTPAD features (`EJ` commands)
- **WiFi**: `EJ SETSSID SSID` / `EJ SETPWD PASS` / `EJ APC` (connect) / `EJ SYNCTIME` (NTP sync + write to RTC)
- **Sensor values**: `EJ GETTEMP` etc. (no15d-style unquoted form is standard; legacy quoted/comma forms remain supported)
- **Assignment to variables/arrays**: `EJ GETTEMP,A` (A=235 for 23.5°C) / `EJ GETTIME,[200]` ([200]-[205]=year/month/day/hour/min/sec)
- **PAD.IN**: `PAD.IN [100]` — stores all sensor values + RTC time into a 16-value array
- **ThingsBoard**: `EJ SETTOKEN <token>` then `EJ SENDTB` (immediate) / `EJ SENDTB 60` (auto every 60s). Queued in RAM while WiFi is disconnected
- **OLED**: 5 screens (environment/experiment/calibration/WiFi/version) × 5 fonts (`EJ OLEDFONT 0`-`4`), switch screens with `EJ NEXTSCR`
- **Calibration**: `EJ OFFSETTEMP 1.5` etc. (saved to flash) / `EJ CALIBEXTTEMP` (auto calibration)
- **Others**: `EJ HELP` (command list) / `EJ GETCONF` (status) / `EJ GETALL` (JSON) / `EJ GETTIME` / `EJ SETTIME 2026-10-14T12:00:00` (JST)

### Quick start
```
EJ SETSSID <SSID>
EJ SETPWD <password>
EJ APC            ... connect (IP address shown)
EJ SYNCTIME       ... NTP sync + RTC (time kept even without WiFi)
EJ SETTOKEN <ThingsBoard device access token>
EJ SENDTB         ... send telemetry -> TB Code:200
EJ SENDTB 60      ... auto send every 60s (0=OFF)
PAD.IN [100]
? [100],[101],[102],[110],[113]   ... temp/humidity pressure/year/hour
```

## Setup
- Install **CMake** and **GCC** (arm-none-eabi)
- **IchigoJam_BASIC** is already included (no copy needed)
- Place the following libraries directly under the `Milkjam` directory
    - **pico-sdk**: https://github.com/raspberrypi/pico-sdk.git 2.3.1 (commit `079c6f3`), update submodules with `git submodule update --init --recursive`
    - **pico-extras**: https://github.com/raspberrypi/pico-extras.git master (commit `52fd7a7`)
    - **PicoDVI**: https://github.com/mlorenzati/PicoDVI.git master (tested: commit `9eca921`)
- Apply the PicoDVI patch (required for stable DVI/NTSC/TFT/WEB switching with the SWITCH command)
    ```sh
    cd PicoDVI
    git apply ../patches/picodvi_dvi_stop_race_fix.patch
    ```
- Apply the TinyUSB patch (required for USB keyboards): replace `osal_task_delay()` in `pico-sdk/lib/tinyusb/src/osal/osal_pico.h` with a busy loop
    ```c
    TU_ATTR_ALWAYS_INLINE static inline void osal_task_delay(uint32_t msec) {
        // sleep_ms(msec);
        uint64_t start = time_us_64();
        while (time_us_64() - start < msec * 1000) {
            ;
        }
    }
    ```
- Set the following paths
    ```sh
    PICO_SDK_PATH=foo/Milkjam/pico-sdk
    PICO_EXTRAS_PATH=foo/Milkjam/pico-extras
    ```

## Build
```sh
cd Milkjam
mkdir build
cd build
cmake ..
make
```

Write the `milkjam.uf2` file to the Pico 2 W (hold BOOT while plugging in, then drag & drop onto the RPI-RP2 drive).

## MachiKania BASIC (phyllosoma port)

The repository also includes `phyllosoma/`: [MachiKania Phyllosoma](https://github.com/machikania/phyllosoma) (a BASIC compiler by Katsumi + LCD/SD/keyboard systems by KenKen) ported to the **Milkjam wiring (ILI9341 LCD + SD card sharing SPI1 + USB keyboard)**. MachiKania BASIC with floating point, classes, a full-screen editor and FatFs runs on the same hardware as Milkjam.

UF2 files (`dist/`):
| File | Board | Keyboard |
|---|---|---|
| `machikania-pico2w-kb.uf2` | Pico 2 W | USB keyboard directly attached |
| `machikania-pico2w.uf2` | Pico 2 W | PC serial console (USB CDC) |
| `machikania-picow-kb.uf2` | Pico W | USB keyboard directly attached |
| `machikania-picow.uf2` | Pico W | PC serial console (USB CDC) |

- Pin assignment is shared with the Milkjam (IchigoJam) firmware: ILI9341 LCD (GP12-16), SD card (GP6/8/10/11, detect GP7), sound output GP20, I2C sensor bus GP4/5
- **The SD card is always mounted** (no SDON/SDOFF concept); `C.LOAD`/`C.SAVE`/`FILES` etc. are available right after boot
- **16-bit IN()/OUT() bit assignment** (follows the Milkjam IoTPad ports; free pins substitute for the pins permanently used by the SD card):

| bit | Pin | Note | bit | Pin | Note |
|---|---|---|---|---|---|
| 0 | GP27 | IN1 (ADC1) | 8 | GP22 | OUT5 |
| 1 | GP26 | IN2 (ADC0) | 9 | GP21 | OUT6 |
| 2 | GP3 | (IN3 substitute, shared with USESPI CS) | 10 | GP28 | BTN (ADC2) |
| 3 | GP4 | (IN4 substitute, shared with I2C SDA) | 11 | GP2 | LED |
| 4 | GP0 | (OUT1 substitute, shared with UART TX) | 12 | GP20 | shared with sound output |
| 5 | GP9 | OUT2 | 13 | GP27 | same as bit0 |
| 6 | GP1 | (OUT3 substitute, shared with UART RX) | 14 | GP26 | same as bit1 |
| 7 | GP5 | (OUT4 substitute, shared with I2C SCL) | 15 | GP9 | same as bit5 |

- Buttons (`KEYS()`): UP=GP26 / LEFT=GP21 / RIGHT=GP22 / DOWN=GP27 / START=GP9 / FIRE=GP28 (BTN) — connect tact switches to GND
- WiFi (same WiFi features as upstream MachiKania) works on both Pico 2 W and Pico W

### Limitations
- The LCD has no MISO line on the Milkjam wiring, so reading screen colors (`G_COLOR()` etc.) is not available
- GP6/7/8/10/11 are permanently used by the SD card (no release command equivalent to `SDOFF`)
- `ANA(3)` reads GP28 (ADC2), since GP29 belongs to the CYW43 WiFi chip. bit12 (GP20) is exclusive with `PLAY`/`BEEP`
- `USESPI` (the SPI class) operates on the same SPI1 bus as the SD card and LCD (connect an external SPI device to the same bus lines, with its CS on GP3)
- The BASIC object area is 176KB (shared RAM with the WiFi stack)

### Build
```sh
cd phyllosoma
# Pico 2 W (RP2350)
mkdir -p build-pico2w && cd build-pico2w
PICO_SDK_PATH=../pico-sdk cmake -DPICO_BOARD=pico2_w -DPICO_PLATFORM=rp2350-arm-s .. && make
# Pico W (RP2040)
mkdir -p build-picow && cd build-picow
PICO_SDK_PATH=../pico-sdk cmake -DPICO_BOARD=pico_w -DPICO_PLATFORM=rp2040 .. && make
```
The LCD orientation etc. can be configured by a `MACHIKAP.INI` file in the SD card root (sample: `phyllosoma/RP2350LCD2/MACHIKAP.INI`; `HORIZONTAL`/`VERTICAL`/`LCD180TURN`/`LCD90TURN`/`LCDINVERT`).

## License

### IchigoJam core (IchigoJam_BASIC, src/)
Copyright 2014-2025 the IchigoJam authors. All rights reserved. MIT license.

### 4K version extensions (based on GivetakeJam_P)
The 4K edition extensions (4096-byte program area, extended array variables, `IR.IN`, `ENV.IN`, etc.) are implemented with reference to [GivetakeJam_P](https://github.com/Canon-boy4/ichigojam-firm) and follow the same license as GivetakeJam_P (MIT license, Copyright 2014-2025 the IchigoJam authors).

### SD card driver (`src/sd_card.h`)
Adapted from [Canon-boy4's GivetakeJam_P](https://github.com/Canon-boy4/ichigojam-firm/tree/rp2350-16130) (rp2350-16130 branch, MIT license), via [IchigoJam-RP2040Zero](../IchigoJam-RP2040Zero).

### NTSC output code (`src/video/`, `src/ntsc/ntsc_compat.h`)
The NTSC composite video output library **ntscv** (`src/video/`) is an original clean-room implementation written from public specifications (NTSC / SMPTE 170M) and pico-sdk (BSD-3-Clause) documentation only (the PWM+DMA technique idea is credited to @lovyan03). MIT license, Copyright (c) 2026 the IchigoJam-RP2040Zero authors. See `docs/ntsc_video_spec.md` for the specification.

### OLED font data (`src/oled_fonts.h`)
The OLED font data (`src/oled_fonts.h`) is converted from the [U8g2](https://github.com/olikraus/u8g2) library (olikraus, BSD-3-Clause license) fonts using `tools/gen_oled_fonts.py`.

### WS2812 PIO program (`src/ws2812.pio`)
Includes the ws2812 program from pico-examples (Copyright Raspberry Pi Ltd, BSD-3-Clause license).

### MachiKania Phyllosoma (`phyllosoma/`)
A snapshot of [machikania/phyllosoma](https://github.com/machikania/phyllosoma) adapted for the Milkjam wiring. Most of the code is under the LGPL-2.1 license (Katsumi/KenKen); some files are under KenKen's own license (non-commercial use). See `phyllosoma/LICENSE` / `phyllosoma/LICENSE.txt` and the header comment of each file for details.

### Notice
- When using this code, check each license and follow each respective license.
- The contents of this repository are provided "AS IS", without warranty of any kind. The authors are not liable for any damages or disadvantages arising from the use of them.

## Trademark
- IchigoJam is a registered trademark of jig.jp co., ltd.
- Raspberry Pi is a registered trademark of the Raspberry Pi Foundation
