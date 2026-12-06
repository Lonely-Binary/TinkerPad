# TinkerPad hardware reference

Everything about the TinkerPad board in one place: what is on it, which pin goes where,
and the traps we have already fallen into. Written so that a person or an AI assistant
can write firmware for the board from this file alone.

Source: the schematic **第四版 (4th revision), updated 2026-06-25**, five sheets: 主控+屏幕
(MCU and display), 按键电路 (keys), WS2812灯珠电路 (LEDs), 音频 (audio), 电源 (power).
Part numbers in this file (U17, R2, ...) are the schematic's. Statements marked
**measured** were checked on real boards; **unverified** means read from the schematic
or from community notes only.

## 1. The board at a glance

| Part | Chip | Talks over | Pins / address |
|---|---|---|---|
| MCU | ESP32-S3-DevKitC-1, **N16R8** (16 MB flash, 8 MB octal PSRAM), plugged into a 44-pin socket (U20) | | |
| 16 keys | 4 × 4 matrix read by a **PCF8574T** (U27) | I²C | `0x20` on SDA **9**, SCL **8** |
| 16 key LEDs | **WS2812B-2020** × 16, one chain | one-wire | data **38** |
| Speaker amp | **NS4168** (U24), class D | I²S | DIN **18**, BCLK **17**, LRCLK **16** |
| Microphone | **LMD2718T261** (U26), PDM | I²S PDM | DATA **39**, CLK **40** |
| Battery charger + 5 V boost | **IP5306-I2C** (U17) | I²C | `0x75`, same bus |
| Battery voltage | 100k / 100k divider (R16, R14) | ADC | **3** (sees Vbat / 2) |
| Power button | SW2 on the IP5306 KEY pin | via IP5306 | register `0x77` bit 6 |
| Display | FPC 15-pin, 1.0 mm (FPC1), SPI | SPI | see section 8 |
| Port A | 4-pin (CN1) | | GND · 3V3 · IO1 · IO15 |
| Port B | 6-pin (U21) | | GND · 3V3 · IO14 · IO48 · IO47 · IO21 |
| Power LED | LED17, red, from +5V through 5.1k (R8) | | always on while +5V is up |

The same pin numbers as constants: `examples/03_Music/Beatbox/pins.h`.

## 2. Arduino settings

| Setting | Value |
|---|---|
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| PSRAM | **OPI PSRAM** |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| USB CDC On Boot | **Disabled** on the UART socket, **Enabled** on the native USB socket |
| USB Mode | USB-OTG (TinyUSB) for sketches that act as a USB device (most games, MidiPad, UkuleleTeacher, ComboPad) |

arduino-cli FQBNs used by `tools/build-web-firmware.sh`:

```
esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=default,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB
esp32:esp32:esp32s3:PSRAM=opi,USBMode=default,CDCOnBoot=cdc,UploadMode=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB   # TinyUSB
```

**Traps**
- `Serial` goes to **one** USB socket only, chosen by *USB CDC On Boot*. On the other
  socket you see nothing, or only the ROM boot log (`ESP-ROM:esp32s3...`, `entry 0x...`).
  A silent Serial Monitor is almost always this setting, not a crash.
- An upload that fails half way leaves the chip in the ROM download mode
  (`waiting for download`). Tap RESET, or pulse RTS on the UART port, to run the program again.
- The UART socket's port is `wchusbserial...` (macOS) / `COMx`; the native one is
  `usbmodem...`. Only one program can own a serial port: a serial monitor or logger left
  open makes uploads fail.

## 3. Mounting the ESP32-S3 board

- U20 is a **socket** for a stock ESP32-S3-DevKitC-1, not a soldered module.
- **Its USB-C ports must face the left edge** ("ALIGN USB TO THE LEFT SIDE" on the back),
  and every pin must sit in its own hole. Reversed or shifted by one pin, it can burn.
- The carrier uses the DevKit's **5V pin (21)** as its +5V rail and 3V3 (pins 1, 2) as
  3V3. USB D+/D- (IO19/IO20) and UART0 (IO43/IO44) are not routed to the carrier.
- The DevKitC-1 (v1.1) has its own RGB LED (WS2812) on **GPIO48**, which is also a Port B
  pin. Using IO48 on Port B also drives that LED.

## 4. Power (IP5306) — read this before touching power code

### Circuit (sheet 5)

- **Power USB-C** (USB1, 6-pin, CC1/CC2 to GND through 5.1k R5/R6): VBUS only, **no data**.
  VBUS → IP5306 VIN (pin 1), with an RC snubber R4 2Ω + C32 10µF and C33 10µF.
- Battery: PH2.0 2-pin (U28), 1-cell Li-ion, **300 mAh** cell shipped. Battery+ is net `BAT`.
- **Only the power USB-C (USB1) on the carrier charges the battery.** The DevKit's own USB-C
  ports power the ESP32 but never reach the IP5306's VIN: hours on them leave the battery
  exactly as flat as before.
- Boost: SW (pin 7) → L5 1µH → `BAT`. BAT sense (pin 6) through R1 2.2Ω with C3 22µF;
  C4 22µF on `BAT`.
- VOUT (pin 8) → **+5V** rail, C6 10µF + C7 100nF. +5V feeds the DevKit 5V pin, the 16
  WS2812s and the power LED. The audio parts run from 3V3, not +5V (section 7).
- **KEY** (pin 5) → R2 10k → SW2 → GND. SW2 is not connected to any GPIO.
- The IP5306-I2C uses its LED pins as SCL (pin 2), SDA (pin 3) and INT (pin 4). INT is
  labelled on the schematic but not routed to the ESP32.
- `BAT` → R16 100k → `BATTERYMONITOR` → R14 100k → GND. `BATTERYMONITOR` goes to **IO3**
  through solder pads on the back that must be **shorted** for the reading to work.

### How it behaves (measured)

| Situation | What happens |
|---|---|
| Fresh battery plugged in | 5 V off. A **new** battery may need the power USB-C plugged in once before the button works (normal for this chip) |
| Short press of SW2 | 5 V on |
| Long press (~2 s) | 5 V off, **only if "keep 5 V on" (CTL0 bit 1) is clear at that moment** |
| Power USB-C plugged in | 5 V on, charging, and the button **cannot** switch the 5 V off |
| Power USB-C pulled out | keeps running from the battery, no glitch |
| Battery at about 3.1 V | switches itself **off about 5 s after power-on**, when Wi-Fi connects and the current peaks (see trap below) |
| On battery, light load (LEDs dark, no sound), "keep 5 V on" clear | switches itself **off after ~32 s** |
| 5 V off, not charging | the chip **does not answer on I²C at all** (reads fail / NACK) |
| Battery unplugged | every register goes back to factory values |
| 5 V switched off by the chip | registers are **kept** (they are RAM, but stay powered from the battery) |

### Registers

Injoinic does not publish the IP5306-I2C register map. These are the community ones
(the set M5Stack uses), corrected where TinkerPad measured otherwise.

| Reg | Bit | Meaning | Default | What TinkerPad uses |
|---|---|---|---|---|
| `0x00` SYS_CTL0 | 5 | boost enable | 1 | **keep 1, never clear** (see trap below) |
| | 4 | charger enable | 1 | leave |
| | 2 | switch 5 V on when a load appears | 1 | **0**: the board's own draw turns it straight back on |
| | 1 | keep 5 V on at light load | 0 | **1**, except while SW2 is held |
| | 0 | button may switch 5 V off | 1 | 1 |
| `0x01` SYS_CTL1 | 7 | **1 = long press switches off, 0 = double press** (measured; the community notes say the opposite) | 0 (`0x1D`) | **1**, long press |
| `0x24` CHG_CUR | 0–4 | charge current, 50 mA + 100 mA × n | ~2250 mA | **250 mA** for the 300 mAh cell |
| `0x70` READ0 | 3 | charging | | |
| `0x71` READ1 | 3 | battery full | | |
| `0x77` KEY | 6 | **SW2 held right now** (measured: 1 for the whole press) | | read by firmware |
| | 7 | toggles rapidly while SW2 is held; meaning unknown | | ignore |
| | 0, 1 | stay set; never seen to clear | | ignore |

### The power code every example uses

`ip5306.h` (identical copy in every example folder) with `ip5306Service()` called at the
top of `loop()`:

- every 2 s: boost enable on, load auto-on off, long-press off, charge current 250 mA,
  and "keep 5 V on" on;
- every 50 ms: if SW2 is held (`0x77` bit 6), **clear "keep 5 V on"** so the IP5306's own
  long press can switch the board off; set it again on release.

Result: short press on, long press off, never switches itself off. `loop()` must stay
quick (no `delay()` over a few hundred ms) or the held button is seen late.

### Traps (all hit on real boards)

- **"Keep 5 V on" blocks the button.** With CTL0 bit 1 set, neither long nor double press
  switches off. Without it, the board switches itself off after ~32 s at light load.
  You need both, hence the "clear it only while the button is held" trick above.
- **Never switch off by clearing boost enable (CTL0 bit 5).** It does cut the 5 V, but the
  bit is kept while the battery stays in, so afterwards the button cannot switch on again
  (it takes many presses, or unplugging the battery).
- **Load auto-on (CTL0 bit 2) undoes a switch-off.** Leave it cleared.
- **CTL1 bit 7 is inverted** compared with the community register notes: 1 = long press.
- **The chip is invisible on I²C while off.** A missing `0x75` in a scan does not mean it
  is dead. Write settings again every time it wakes, not only in `setup()`: running from
  the DevKit's USB, the ESP32 starts long before the IP5306 is switched on.
- **Settings reset when the battery is unplugged**, so firmware must re-apply them.
- **Default charge current (~2.25 A) is far too high** for the 300 mAh cell. Always set it.
- **Charge on the power USB-C, not the DevKit's.** Developing with only the DevKit's USB
  plugged in, the battery is never charged, and every session on battery runs it further
  down. A full charge of the 300 mAh cell at 250 mA takes about 1.5 h.
- **A battery at about 3.1 V switches the board off a few seconds after power-on** (measured:
  IO3 read 3.11 V; on battery alone the board ran 5-6 s, until Wi-Fi connected, then the 5 V
  went off). The current peak at Wi-Fi start pulls the cell below the IP5306's low-voltage
  cut-off. It looks like a firmware or power-button fault; it is a flat battery. Charge it on
  the power USB-C. Firmware should read IO3 and warn below about 3.4 V.
- **Testing power with the DevKit's USB plugged in is misleading**: the ESP32 keeps
  running from the computer, so "the LED stayed on" says nothing about the 5 V. Test power
  on the battery alone, and measure +5V (across C6 or C7) with a meter.
- R2 (10k in series with KEY) is fine: 0Ω and 10k behave the same on several boards.
- With the 5 V off and nothing plugged in, +5V floats at about 1.x V through the chip
  when the DevKit is removed, and 0 V with it in. That is leakage, not a fault.
- **Battery voltage on IO3**: ADC1 channel 2, 12 dB attenuation, times 2 for the divider.
  Measured 3.11 V on a board with the pads shorted, which matched its behaviour (above).
  **Unverified:** an early session read only ~0.1 V on IO3 while the IP5306 was on and
  ~2.0 V while it was off, probably with the pads open: check the solder pads on the back are
  shorted before trusting the reading, and compare with a meter across the battery once.

## 5. Keys (sheet 2)

- 16 mechanical switches in a 4 × 4 matrix, **no diodes**.
- PCF8574T at `0x20` (A0–A2 to GND). **P0–P3 = rows R1–R4** (driven), **P4–P7 = columns
  C1–C4** (read). Scan: write `0xF0 | (0x0F & ~(1 << row))`, wait ~1 ms, read; a column
  bit that is **0** means pressed. Key number = `row * 4 + col`. See
  `examples/01_HardwareTest/KeyMatrix`.
- Key 0 is top-left, 3 top-right, 15 bottom-right. The LED under key *n* is LED *n*.
- SDA/SCL pulled up to 3V3 by **R17, R18 10k** on the carrier.

**Traps**
- **No anti-ghosting diodes**: only two-key combinations are guaranteed. Three keys in an
  L shape show a fourth "ghost" key. Design gestures around two keys at most.
- **INT (pin 13) is not routed**, so keys must be polled; there is no key interrupt.
- The IP5306 shares this bus. While it is asleep it simply does not answer; it does not
  hold the bus.

## 6. Key LEDs (sheet 3)

- 16 × WS2812B-2020 in one chain, data on **IO38**, powered from **+5V**. LED16's DO is
  not connected.
- Colour order GRB (`FastLED.addLeds<WS2812B, 38, GRB>`), or `rgbLedWrite(38, r, g, b)`
  to set the first LED without a library.

**Traps**
- The data line is 3.3 V with no level shifter while the LEDs run at 5 V: VIH is about
  3.5 V, so this is out of spec on paper. It works in practice.
- **Brightness and USB power:** 16 LEDs at full white draw more than a laptop USB port
  gives, and the port disconnects. The hardware tests keep brightness around 40/255.

## 7. Audio (sheet 4)

- **Speaker:** NS4168 (U24), standard I²S (Philips), 16-bit; the examples send stereo
  frames at 16 kHz (`Speaker.ino`). Inputs through 22Ω series resistors. Output to a
  1.25 mm 2-pin connector (CN2) through ferrite beads L1/L2.
- **CTRL is tied to A3V3**, so the amp is always on: **there is no hardware mute**. Send
  zeros to be quiet.
- The amp and the microphone are powered from **3V3** (A3V3 through ferrite L3, mic
  through L4), not from +5V (confirmed). AGND and GND are joined by net ties.
- **Microphone:** LMD2718 PDM, **L/R tied to GND → LEFT slot only**. Use the ESP-IDF PDM RX
  driver (`i2s_channel_init_pdm_rx_mode`, `slot_mask = I2S_PDM_SLOT_LEFT`), 16 kHz mono
  in `Microphone.ino`. DATA/CLK through 22Ω.

**Traps**
- Reading the right slot of the mic gives silence.
- Speaking close and loud clips (a kick turns into a flat "pfft"). Beatbox prints a warning
  with the number of clipped samples.
- Wi-Fi traffic on the same core as audio can click the speaker; the larger examples run
  audio on core 1 and Wi-Fi on core 0.

## 8. Display connector, ports and free pins (sheet 1)

FPC1, 15-pin 1.0 mm: 1 GND · 2 3V3 · 3 BL · 4 RESET · 5 DC · 6 MISO · 7 SCK · 8 MOSI ·
9 CS · 10 D2 · 11 D3 · 12 D4 · 13 D5 · 14 D6 · 15 D7.

| Signal | GPIO |
|---|---|
| BL | 41 |
| RESET | 42 |
| DC | 2 |
| CS | 10 |
| MOSI | 11 |
| MISO | 13 |
| SCK | 12 |
| D2 / D3 | **not connected** |
| D4 / D5 / D6 / D7 | 7 / 4 / 6 / 5 |

**Traps**
- Display D2 and D3 (FPC pins 10, 11) are **not connected** to the ESP32 (checked on the
  board). Port A's IO1 and IO15 are free for Port A only.
- Port B's IO48 is also the DevKit's status LED.
- Tested with the Lonely Binary 2.79 inch LCD (`LB_NARROW_279`, NV3007, 428 × 142) at
  20 MHz, SPI mode 0: TinkerPhone's firmware drives it with the Lonely Binary Display
  library's driver (`main/display.cpp` there).
- That panel does **not** answer on MISO: reading the display ID (04h) gives whatever the
  pull-up or pull-down says. To tell whether a screen is fitted, read BL (IO41) as an
  input with the internal pull-up: the module's backlight switch holds it low; with nothing
  on the connector it reads high. (Measured on two boards, one with the screen.)
- BL is active low on that panel: a module plugged in lights its backlight as soon as IO41
  is an input or low, before any firmware sets it.
- GPIO0, 3, 45 and 46 are ESP32-S3 strapping pins. IO3 carries the battery divider
  (about 2 V at boot); it only matters if the JTAG-source eFuse has been changed.

## 9. Things not tested yet

- What `0x77` bits 0, 1 and 7 mean.
- Whether the IP5306 times the long press from the moment the button goes down, or from
  the moment firmware clears "keep 5 V on". If the latter, examples with long `delay()`s
  need a slightly longer press to switch off.
