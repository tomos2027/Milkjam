# Milkjam Manual

[English](README.md) | [日本語](README_JA.md) | **Manual (EN)** | [マニュアル (JA)](MANUAL_JA.md)

User manual for Milkjam (based on IchigoJam BASIC 1.6.1 4K edition / Raspberry Pi Pico 2 W).
For setup instructions, see [README.md](README.md).

## Table of contents
1. [Hardware](#1-hardware)
2. [Boot sequence and diagnostics](#2-boot-sequence-and-diagnostics)
3. [Display output — SWITCH / LCDON / LCDOFF](#3-display-output--switch--lcdon--lcdoff)
4. [SD card — SDON / SDOFF](#4-sd-card--sdon--sdoff)
5. [EJ command reference](#5-ej-command-reference)
6. [PAD.IN — bulk sensor reading](#6-padin--bulk-sensor-reading)
7. [EJ assignment form](#7-ej-assignment-form)
8. [OLED screen reference](#8-oled-screen-reference)
9. [ThingsBoard integration guide](#9-thingsboard-integration-guide)
10. [BASIC program samples](#10-basic-program-samples)
11. [WS2812 LED / NEO.* / PCA9685 / DISTANCE](#11-ws2812-led--neo--pca9685--distance)
12. [Troubleshooting](#12-troubleshooting)

---

## 1. Hardware

### Pin assignment (Raspberry Pi Pico 2 W)

| Function | GP | Notes |
|---|---|---|
| **DVI (HDMI) output** | **GP12-19** | Pico DVI sock (SWITCH 0, 720x480p60) |
| **TFT LCD ILI9341 / ST7789 (2.8" 320x240)** | **GP12-16** | SCK=GP14, MOSI=GP15, CS=GP13, DC=GP16, RESET=GP12 (SWITCH 2, panel type via `SWITCH 2,<flip>,<type>`, **exclusive with HDMI** → managed by LCDON/LCDOFF) |
| NTSC composite output | GP3 | Same as IchigoJam_P (video out via 75Ω+560pF circuit) |
| **SD card (FAT32)** | **GP6/8/10/11 + GP7** | CS=GP6, detect=GP7, MISO=GP8, CLK=GP10, MOSI=GP11 (time-shared with IN3/IN4/OUT1/OUT3/OUT4, toggle with SDON/SDOFF) |
| I2C bus (sensors/OLED/RTC) | GP4 (SDA) / GP5 (SCL) | 3.3V, pull-ups required on module side |
| External temp sensor DS18B20 | GP27 | Shared with IN1 input (toggle with `EJ DS18B20 1`, needs 4.7kΩ pull-up) |
| On-board LED | GP2 | Heartbeat (approx. 1Hz blink = running, approx. 8Hz = hardfault) |
| **WiFi chip (CYW43) reserved** | **GP23/24/25/29** | **Not usable for other purposes** (Pico 2 W hardware constraint) |
| USB keyboard | Type-C port | USB host |
| UART (diagnostics) | GP0 (TX) | 115200bps |

WS.LED (WS2812B): official IchigoJam spec (`WS.LED n{,repeat}`, fixed to OUT1/GP8, GRB 3 bytes/LED from array [0], up to 119 LEDs). Driven by PIO so the display and USB keyboard are not disturbed. OUT1 (GP8) is shared with the SD MISO, so the output is blocked while SDON. Use `NEO.*` for other ports.

### Supported sensors and I2C addresses

All sensors are optional. Detected at boot; `PW: xxx OK/FAIL` is printed on UART.

| Sensor | Address | Measurement | Notes |
|---|---|---|---|
| BME280 | 0x76 | Temperature / humidity / pressure | |
| BH1750 | 0x23 | Lux | |
| LTR390 | 0x53 | Lux2 / UV (cps) | |
| VL53L0X | 0x29 | Distance (cm) | ToF laser ranging |
| DS3231 | 0x68 | RTC (time) | **Battery backup recommended** (keeps time without WiFi after NTP sync) |
| SSD1306 OLED | 0x3C | Display (128x64) | Shared I2C bus |
| DS18B20 ×2 | — (OneWire) | Ext temp 1 / 2 | GP27, waterproof probes, 4.7kΩ pull-up |

### Board-specific notes
- The Pico 2 W on-board LED (GP25) is driven via the WiFi chip; direct GPIO access is forbidden. Use the GP2 IchigoJam-compatible LED.
- WiFi uses CYW43 firmware (~226KB flash) and ~28KB additional RAM.
- The Pico 2 W has 4MB flash. The BASIC storage area (25 slots) and settings are placed at the end of flash.
- GP26-28 can be used as ADC (ANA() command).

---

## 2. Boot sequence and diagnostics

### Boot sequence
1. Title: `Milkjam 1.6.1 (IchigoJam BASIC by jig.jp)`
2. WiFi init (takes 1-2s, display stays alive)
3. Auto-connect if SSID is saved (NTP sync starts ~3s after connect, writes to RTC on success)
4. Sensor/OLED init, periodic reading every 1 second

### UART hardfault diagnostics (GP0 TX, 115200bps)

Normal boot, WiFi, sensor, and PSG diagnostic logs are not printed. Only a hardfault emits the following.

| Message | Meaning |
|---|---|
| `HF core=0 pc=... cfsr=...` | Register dump on hardfault (see Troubleshooting) |

### LED diagnostics
| Behavior | Meaning |
|---|---|
| Blinks at ~1Hz | Running normally (NTSC mode) |
| Fast blink ~8Hz | Hardfault (check the UART dump) |
| No blink | core0 stopped or boot failure |

---

## 3. Display output — SWITCH / LCDON / LCDOFF

### Four display modes (`SWITCH`)

| Command | Output | Connection | Clock |
|---|---|---|---|
| `SWITCH 0` | DVI (HDMI) 720x480p60 (TV-compatible 480p) | GP12-19 (Pico DVI sock) | 270MHz |
| `SWITCH 1` | NTSC composite | GP3 (75Ω series + 560pF to GND) | 157.5MHz |
| `SWITCH 2` | TFT LCD ILI9341 (SPI) | GP12-16 (**exclusive with HDMI**) | 270MHz |
| `SWITCH 3` | **WEB** — NTSC output continues + the same screen in a web browser (keyboard input works) | GP3 + WiFi AP | 157.5MHz |

- `SWITCH` (no argument) — toggles to the next mode (DVI→NTSC→TFT→WEB→DVI; blocked modes are skipped)
- `SWITCH 2,1` — rotates the TFT by 180° (`SWITCH 2,0` restores normal orientation)
- `SWITCH 2,<flip>,<type>` — selects the TFT panel type (3rd argument): `0`=ILI9341 (default), `1`=ST7789 2.8-inch 320x240 (with INVON), `2`=ST7789 (no INVON). **Saved to flash** and used at boot. When changed while in TFT mode the panel is re-initialized immediately. If the display appears black/white inverted, switch between `1` and `2` (e.g. `SWITCH 2,0,1`)
- The mode, rotation and panel type are **saved to flash** and restored on the next boot
- In NTSC mode the CPU runs at 157.5MHz, so BASIC executes slower than in the 270MHz modes
- The TFT uses differential updates; static screens do not touch the SPI bus (monochrome 2-color display, same as DVI)
- **The TFT time-shares SPI1 with the SD card**: while SDON the display keeps updating; it only pauses for the moment an SD transfer is in progress (SDOFF ends the SD session)

### WEB display mode (`SWITCH 3`) — display and input from a browser

The NTSC composite output keeps playing on the TV while the board also becomes a WiFi access point
and starts a web server. Open `http://192.168.4.1` in a browser to see the **same screen as NTSC**;
keyboard input from the browser goes straight into BASIC.

```
SWITCH 3            ... NTSC output continues + AP + web server start
                      -> two lines are shown on screen:
                        WEB AP:Milkjam-xxxx
                        URL http://192.168.4.1
(join the AP Milkjam-xxxx from the PC/phone WiFi settings; default password 12345678)
(open http://192.168.4.1 in the browser)
SWITCH 3 (again)    ... shows the AP name and URL again
SWITCH 0-2          ... stops the AP + web server; auto-reconnects to the home WiFi if saved
```

- Screen transfer is WebSocket (20fps, row-diff). Animations during `RUN` stay live; keys typed in the
  browser act like a USB keyboard (`Enter`/`Backspace`/arrows/`Esc`/`F1-F10`/`Ctrl+X` etc.). `[PASTE]`
  (or `Ctrl+V`) opens a text box to paste a program line by line; the `[－][＋][FIT]` buttons change the
  canvas size, `[再接続]`/`[再読み込み]` reconnect the WebSocket / reload the page
- Supported: `VIDEO 1-4` (monochrome/zoom) and `VIDEO 9`/`VIDEO 10` color (`COLOR`/`PAL`/`ATTR`) —
  reproduced exactly like NTSC
- AP settings: `EJ SETAPSSID` / `EJ SETAPPASS` (flash saved; default SSID `Milkjam-xxxx`, pass `12345678`)
- **If the connection stalls or drops (PC-side setting)**: Linux WiFi power save and NetworkManager
  background scanning can pause the traffic for seconds. Disable power save on the PC:
  ```sh
  iw dev wlan0 set power_save off   # check the interface name with iw dev
  ```
- Only one client can be connected (the **newest browser wins**). Connection status is shown in the
  status line (`connected t=XXs rx=.. f=.. m=.. p=.. r=.. e=.. tx=.. up=..`)
- While the AP is active there is no internet: ThingsBoard send / NTP sync pause
  (`SWITCH 0-2` resumes them). `EJ APC` is refused with `AP Mode Active` while the AP runs

### HDMI/LCD pin exclusivity (`LCDON` / `LCDOFF`)

The TFT LCD (GP12-16) **shares pins** with the DVI HDMI sock (GP12-19), so the two are used **exclusively**
to avoid driving signals into the wrong peripheral. The lock state and display mode are saved to flash and survive reboot.
The factory/unset-flash state is **LCDOFF**, and the board starts in DVI (HDMI) mode.

| Command | Action |
|---|---|
| `LCDON` | **Enables the LCD** and switches to LCD (TFT) mode. `SWITCH 0` (HDMI) is **blocked** afterwards |
| `LCDOFF` | **Disables the LCD** (switches to HDMI/DVI if in LCD mode). `SWITCH 2` (LCD) is **blocked** afterwards |

- A blocked switch prints a message and does nothing (the program continues):
  - `SWITCH 0` while LCDON → `HDMI disabled (LCDOFF to use)`
  - `SWITCH 2` while LCDOFF → `LCD disabled (LCDON to use)`
- **NTSC (GP3) is not a shared pin and can always be selected**
- `LCDON` switches to LCD (TFT) even from NTSC/WEB. Returning to NTSC/WEB with `SWITCH 1`/`SWITCH 3` preserves the LCDON lock state

### TFT LCD (ILI9341) wiring

| TFT pin | GP | Pico 2 W physical pin |
|---|---|---|
| SCK | GP14 | pin 19 |
| MOSI (SDA) | GP15 | pin 20 |
| CS | GP13 | pin 17 |
| DC | GP16 | pin 21 |
| RESET | GP12 | pin 16 |
| VCC / LEDA | 3.3V | 3V3 (OUT) |
| GND | GND | GND |
| SDO (MISO) | optional | — (write-only operation) |

Note: GP12-16 overlap the HDMI sock pins. **Do not connect the LCD and an HDMI adapter at the same time**
(simultaneous display is impossible by design; physically connecting only one of them is recommended).

---

## 4. SD card — SDON / SDOFF

Programs can be saved to an FAT32 SD card (≤32GB recommended; reformat SDXC as FAT32) in slots 200-299.

### Wiring (time-shared with IchigoJam I/O ports — as per IchigoJam-RP2040Zero/GivetakeJam_P)

| SD module pin | GP | Shared I/O |
|---|---|---|
| DAT3 / CS | GP6 | IN3 |
| DAT0 / MISO | GP8 | OUT1 |
| CLK / SCK | GP10 | OUT3 |
| CMD / MOSI | GP11 | OUT4 |
| CD (card detect, LOW=inserted) | GP7 | IN4 (tie GP7 to GND if the module has no CD pin = always inserted) |

- **While SDON, I/O commands on the shared pins (IN3/IN4/OUT1/OUT3/OUT4) are blocked** (`IN`/`OUT`/`PWM`/`WS.LED`/`IR.IN`)
- `SDOFF` releases the card and restores the I/O pins
- Polling driver: the DVI/NTSC/TFT/WEB display stays alive during SD access (the TFT time-shares SPI1; updates pause only for the moment an SD transfer is in progress)

### Commands

| Command | Description |
|---|---|
| `SDON` | Card init + FAT32 mount → `SD ready (FAT32, 1000kHz)` |
| `SDOFF` | Release the SD card (restore I/O pins) |
| `SAVE 200` | P200.IJB (binary, BASIC internal format) |
| `SAVE 200,1` | **P200.BAS (ASCII text, UTF-8)** — view/edit directly on a PC |
| `LOAD 200` / `LRUN 200` | Prefers .IJB, falls back to .BAS automatically (LOAD reads without erasing the current program) |
| `FILES` | Lists the SD card while SDON (200-299; explicit number/range keeps the legacy meaning) |

- `.BAS` files are saved as **UTF-8** (one half-width kana = 3 bytes; watch the 4096-byte limit. **Kanji is not supported — use kana**)
- LOAD auto-detects UTF-8 (half-width/full-width kana → half-width kana, full-width alphanumerics → ASCII, BOM aware) and legacy raw bytes
- Reads are CRC-checked and writes are read-back verified. Failures print detailed `SD read/write error` information
- Root directory only (no subfolders, 8.3 filenames)

---

## 5. EJ command reference

**Standard form**: `EJ CMD [ARG]` — like no15d, no quotes are needed and the command and argument are separated by whitespace. The argument is read through the end of the line, preserving case, spaces, colons, and symbols. Legacy `EJ "CMD"[,"ARG"]` / `EJ CMD,ARG` forms remain supported.

### WiFi / time
| Command | Description |
|---|---|
| `EJ SETSSID <ssid>` | Save SSID (flash) |
| `EJ SETPWD <pass>` | Save password |
| `EJ SETTOKEN <token>` | Save ThingsBoard access token |
| `EJ SETSSIDHEX/SETPWDHEX/SETTOKENHEX <hex>` | Hex input (for mixed-case/symbols: 2 digits × N bytes) |
| `EJ APC` | Connect (waits up to 15s, shows link state). **Refused while the WEB AP runs** |
| `EJ APD` | Disconnect. **While the WEB AP runs: stops the AP → auto-reconnects to the home WiFi** |
| `EJ APS` | Connection state (1/0) |
| `EJ SETAPSSID <ssid>` | **WEB display mode (SWITCH 3) AP SSID** (default `Milkjam-xxxx`) |
| `EJ SETAPPASS <pass>` | **WEB display mode AP password** (8-64 chars, default `12345678`) |
| `EJ GETAPSSID` / `EJ GETAPPASS` | **Show the WEB display mode AP settings** |
| `EJ RECONNECT` / `EJ RECONNECT <min>` | Auto-reconnect interval (0=OFF, minutes) |
| `EJ SYNCTIME` | NTP sync + **write to RTC** → `Synced:<datetime>` |
| `EJ GETTIME` | RTC time as JST `YYYY-MM-DDTHH:MM:SS` |
| `EJ SETTIME 2026-10-14T12:00:00` | Write to RTC (JST input) |
| `EJ GETIP` / `GETSSID` / `GETPWD` / `GETTOKEN` | Show settings |

### Sensor values (GET series)
| Command | Display | Assignment value (x10 series) |
|---|---|---|
| `EJ GETTEMP` | `23.5` | 235 (0.1°C units) |
| `EJ GETEXTTEMP1` / `GETEXTTEMP2` | `22.1` etc. | x10 (DS18B20 #1/#2; must be enabled with `EJ DS18B20 1`, 0 when disabled) |
| `EJ GETHUM` | `45.2` | x10 (0.1%RH) |
| `EJ GETPRESS` | `1013.25` | x10 (**0.1hPa units** = 10132) |
| `EJ GETLUX` | `120` | lux integer (BH1750) |
| `EJ GETLTRLUX` | `45.3` | x10 (LTR390 lux2) |
| `EJ GETLTRUV` | UV index value | x10 |
| `EJ GETLTRUVCPS` | `123` | cps value (LTR390 UV count) |
| `EJ GETDISTANCE` | `45.6` | x10 (0.1cm, 0 if invalid) |

- `GETxxx2` forms return x100 numbers (e.g. `GETTEMP2` → 2350). Function form `?EJ("GETTEMP2")` also works (quotes optional: `?EJ(GETTEMP2)`)
- **Sensor values are 1-second background readings**, also updated while a BASIC program runs (same values as `PAD.IN`, `GETALL` and TB payloads)
- **SET* value cache**: `EJ SETTEMP 25` etc. pins a value (`TEMP Set:25`); `EJ SETCLEAR` releases; `EJ SETALL` caches all current values. **After SET*, GET* returns the pinned value** (the OLED keeps showing live raw values; run `EJ SETCLEAR` to release)
- **Offset calibration**: `EJ OFFSETTEMP 1.5` etc. (5 types, saved to flash, `TmpOfs:1.5`), `EJ GETOFFSET` shows, `EJ OFFSETCLEAR` resets all, `EJ CALIBEXTTEMP` auto-calibrates body temp and ext temp 2 against ext temp 1

### ThingsBoard
| Command | Description |
|---|---|
| `EJ SENDTB` | Send now → `TB Code:200` (SET* cache takes priority; cache cleared after send) |
| `EJ SENDTB <sec>` | Set auto-send interval (flash, `0`=OFF) |
| `EJ GETQUEUE` | `Queue:n/8 (RAM)` offline queue status |
| `EJ FLUSHQUEUE` | Flush queue → `Flushed:n` |
| `EJ CLEARQUEUE` | Clear queue |
| `EJ QUEUESTORE` / `EJ QUEUESTORE RAM` | Show/select RAM storage (`LittleFS not available` for LITTLEFS) |

`SENDTB` while WiFi is disconnected stores JSON with the measurement time into the queue (`Queued(n)`). Max 8 entries; oldest is dropped when full.

### OLED control
| Command | Description |
|---|---|
| `EJ OLEDFONT 0`-`4` / `EJ OLEDFONT 8x13` | Font by number/name: 5x7 / 6x12 / **8x13 (default)** / 9x15 / 10x20 (saved to flash) |
| `EJ GETFONT` | Show current font |
| `EJ OLEDPAGE 1`-`5` / `EJ NEXTSCR` | Switch screens |
| `EJ OLEDON` / `EJ OLEDOFF` | Direct draw mode (stops/resumes the 5-screen display) |
| `EJ OLEDCUR x,y` / `EJ OLEDCLEAR` / `EJ OLEDPRINT Hello world` | Direct drawing in direct mode (baseline coordinates, spaces preserved) |

### Others
| Command | Description |
|---|---|
| `EJ DS18B20 1` / `0` | Enable/disable the DS18B20 sensor (default OFF); switches GP27 between DS18B20 (OneWire) / IN1 (saved to flash). The display may flicker briefly during execution (auto-recovered) |
| `EJ DS18B20` | Status display (rst=bus presence, rom=Read ROM CRC result, n=detected count, ROM addresses; `?` = CRC mismatch, possible clone sensor) |
| `EJ GETALL` | All sensor values as JSON |
| `EJ GETCONF` | Full status (VER/SSID/TOKEN/IP/RTC/queue/Auto/Recon/Font/Reset/offsets) |
| `EJ GETRESET` | Reset cause (`POR`=power-on / `WDT`=watchdog) |
| `EJ CLS` | Returns `Cleared` (no15d history-clear compatibility) |
| `EJ HELP` | Command list |
| `EJ VER` | Version |

---

## 6. PAD.IN — bulk sensor reading

```
PAD.IN [n]
```
Stores all sensor values and the RTC time into a **16-value array** (same style as the standard `ENV.IN`; values are from the 1-second periodic reading).

| Array | Content | Units |
|---|---|---|
| [n+0] | Temperature (BME280) | 0.1°C |
| [n+1] | Humidity (BME280) | 0.1%RH |
| [n+2] | Pressure (BME280) | 0.1hPa |
| [n+3] | Ext temp 1 (DS18B20) | 0.1°C |
| [n+4] | Ext temp 2 (DS18B20) | 0.1°C |
| [n+5] | Lux (BH1750) | lux |
| [n+6] | Lux2 (LTR390) | 0.1lux |
| [n+7] | UV count (LTR390) | cps |
| [n+8] | Distance (VL53L0X) | 0.1cm (0 if invalid) |
| [n+9] | Status flags | bit0:BME280 bit1:BH1750 bit2:LTR390 bit3:VL53L0X bit4:DS18B20 bit5:RTC (1=detected) |
| [n+10]-[n+15] | Year / month / day / hour / min / sec | JST (0 if no RTC) |

Variables and expressions work for the array index: `PAD.IN [100+N]`. Range: [n+15] <= [357].

## 7. EJ assignment form

Writing a **variable or array after `EJ`** assigns the numeric result silently (no quotes needed):

```
EJ GETTEMP,A      → A = temperature x10 (A=235 for 23.5°C)
EJ GETTEMP,[100]  → assigned to [100]
EJ GETTIME,[200]  → [200]-[205] = year/month/day/hour/min/sec (JST)
EJ SYNCTIME,A    → A=1 (synced) / 0
?EJ(GETTEMP)     → function form (usable inside expressions)
```
- Works with numeric-result commands (GET series/SYNCTIME/SENDTB etc.); the variable must be **a single letter at end of line**
- Without a target, the response is printed as usual
- Scaling is identical to PAD.IN (0.1-unit series)

## 8. OLED screen reference

Cycle through the 5 screens with `EJ OLEDPAGE n` / `EJ NEXTSCR`.

| Screen | Content |
|---|---|
| 1 Environment | Date / `JST hh:mm (weekday)` / temp + ext temp / humidity + pressure / lux + UV |
| 2 Experiment | Ext temp 1 / ext temp 2 / lux / lux2 / `CPS:n D:n.n` |
| 3 Calibration | The 5 offset values (change with `EJ OFFSET*`, calibrate while watching) |
| 4 WiFi | Connection / auto-send interval / SSID / IP / queue count |
| 5 Version | Version / sensor detection status |

Top-right WiFi icon: connected = waves, disconnected = X. 5 fonts available (`EJ OLEDFONT 0-4`, 8x13 default).

## 9. ThingsBoard integration guide

1. Create a device in ThingsBoard and copy its **access token**
2. Configure Milkjam:
```
EJ SETTOKEN <access token>
EJ SENDTB          -> TB Code:200
```
3. Endpoint: `http://15sat.jp:8080/api/v1/<token>/telemetry` (same as ichigojam_iotpad_no15e)
4. Payload (ThingsBoard timeseries API; `ts` is the exact UNIX milliseconds from NTP/RTC):
```json
{"ts":1791800000000,"values":{"temperature":23.5,"exttemp1":22.1,"exttemp2":-3.2,
 "humidity":45.2,"pressure":1013.25,"lux":120,"lux2":45.3,"uv_cps":123,"distance":45.6}}
```
5. Auto-send: `EJ SENDTB 60` (every 60s, survives reboot)
6. **Offline queue**: sends while disconnected are queued automatically and flushed with their original `ts` when reconnected (max 8)

## 10. BASIC program samples

### Sensor logger (ThingsBoard every 60s)
```
10 EJ SENDTB 60
20 PAD.IN [100]
30 ? "T:";[100]/10;"C H:";[101]/10;"%"
40 WAIT 300
50 GOTO 20
```

### Clock display (RTC, works without WiFi)
```
10 EJ GETTIME,[200]
20 ? [200];"/";[201];"/";[202];" ";[203];":";[204]
30 WAIT 600
40 GOTO 10
```

### Alert when temperature exceeds a threshold
```
10 EJ GETTEMP,A
20 IF A>300 ? "HOT!":EJ SENDTB
30 WAIT 60
40 GOTO 10
```

## 11. WS2812 LED / NEO.* / PCA9685 / DISTANCE

### WS2812B LEDs (WS.LED — official IchigoJam spec)
```
10 CLV:LET [0],40,0,0  ' green 40, red 0, blue 0
20 WS.LED 1            ' light LED 1 connected to OUT1 (GP8)
```
`WS.LED n{,repeat}` follows the official spec: the output is fixed to OUT1 (GP8) and the color data is GRB 3 bytes/LED starting from array [0] (up to 119 LEDs). With `repeat`, the n-LED pattern is repeated without latching across the tape length. Driven by PIO so the display and USB keyboard are not disturbed. OUT1 is shared with the SD MISO, so the output is blocked while SDON.
Use `NEO.SETUP` for other ports (OUT2-6 / LED/GP2 / OUT9-11) and the Pico 2 W on-board LED (CYW43).

### NeoPixel strips (NEO.*)
```
10 NEO.SETUP 9,8       ' 8 LEDs on port 9
20 NEO.PIXEL 0,NEO.RGB(255,0,0)
30 NEO.STRIP 1,7,0,40,0
```
Rotate/shift: `NEO.ROTATELEFT/RIGHT`, `NEO.SHIFTLEFT/RIGHT`.
`NEOSCROLL.*` drives text scrolling on 8x8 dot matrices, including `NEOSCROLL.TEXT.FONT 6` (IchigoJam 8x8 font) and `NEOSCROLL.CHR x,y,code{,color}` for character-code drawing.
See `docs/NEO_JA.md` (Japanese) for details.

### PCA9685 (servos / PWM)
```
10 PCA9685.SETUP #40
20 PCA9685.SETFREQ 50
30 PCA9685.PWM 0,307   ' CH0 to 90 degrees
```
The I2C bus (GP4=SDA/GP5=SCL) is shared with sensors and the OLED. See `docs/PCA9685_JA.md` (Japanese).

### Ultrasonic distance sensor (DISTANCE)
```
10 D=DISTANCE(5,1)     ' TRIG=OUT5, ECHO=IN1
20 IF D<0 ?"OUT OF RANGE" ELSE ?D;" cm"
```
ECHO is a 5V output — use a voltage divider (1kOhm/2kOhm) to bring it down to 3.3V.

## 12. Troubleshooting

| Symptom | Fix |
|---|---|
| Does not boot / no display | Reflash the UF2. Check the TV input. For HDMI check that the TV supports 480p and switch modes with `SWITCH`. UART prints a register dump only on hardfault |
| Nothing on HDMI | Run `SWITCH 0`. The output is 720x480p60 (TV-compatible 480p) because some TVs reject 640x480 VGA. Check the DVI sock wiring (GP12-19) |
| Nothing on the TFT | Run `LCDON` (`SWITCH 2` is blocked while LCD is disabled). Check the wiring (SCK=GP14/MOSI=GP15/CS=GP13/DC=GP16/RESET=GP12) and 3.3V power. If the screen stays white, lower `TFT_SPI_BAUD` in `src/tft.h` to 15.75MHz |
| `HDMI disabled` / `LCD disabled` is printed | The HDMI/LCD pin exclusivity is active. Use `LCDOFF` to return to HDMI, or `LCDON` to use the LCD |
| `SD init error` / `SD FS error` | Check card insertion and wiring (CS=GP6/MISO=GP8/CLK=GP10/MOSI=GP11/detect=GP7). **FAT32 required** (reformat SDXC/exFAT). Modules without a CD pin: tie GP7 to GND |
| SD save fails | Check the `SD read/write error` details. Poor-quality cards automatically fall back to 100kHz. Avoid cards that fail the write verification |
| WiFi does not connect | Reset SSID/password (`GETSSID`/`GETPWD` to verify). UART `link=-2`=SSID not found, `link=-3`=wrong password. 2.4GHz band only |
| `Sync Failed` | NTP unreachable. Reconnect with `APC` then retry `SYNCTIME`. Check DNS on the router |
| Time off by 9 hours | RTC stores **UTC, displays JST** by design. Update with `SYNCTIME` or set manually with `SETTIME` |
| `TB Code` other than 200 | Check token (`GETTOKEN`) and the device in ThingsBoard. `401`=invalid token |
| OLED blank | Check wiring (SDA=GP4/SCL=GP5) and address 0x3C. Try `EJ OLEDON` for direct drawing |
| LED fast blink (~8Hz) | Hardfault. Record the UART dump (`HF core=... pc=... cfsr=...`) to identify the cause |
| `EJ xxx` returns `Unknown:xxx` | Check the command name (`EJ HELP`). Watch comma separation when omitting quotes |
| Keyboard not working | Connect the keyboard directly to the Type-C port (some PC USB hubs don't work) |
| No DS18B20 values | Run `EJ DS18B20 1` (switches GP27 to OneWire; effective immediately, first value after ~1s). Check the 4.7kΩ pull-up |
| 2nd DS18B20 not detected (n=1) / one reads near 0°C | Likely a clone sensor (unreliable search response/CRC). The responding sensor is kept. Check `n=` and ROMs (duplicate addresses?) with `EJ DS18B20` |
| Browser shows nothing / connection stalls | Check `SWITCH 3` (if the status `up=` resets, the device rebooted). Verify the AP (Milkjam-xxxx) connection and `http://192.168.4.1`. Try the `[再接続]` (reconnect) / `[再読み込み]` (reload) buttons. Disable WiFi power save on the PC (`iw dev wlan0 set power_save off`) |

---

For licenses and trademarks, see [README.md](README.md).
