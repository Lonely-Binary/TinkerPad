# BatteryTest

Shows the battery voltage, roughly how full it is, and whether it is charging.

## What you should see

Open the Serial Monitor at 115200 baud. Every two seconds a line such as:

```
Battery 4.12 V  about 92%  | charging
```

The voltage comes from GPIO3 and works all the time. The last part comes from the
IP5306 battery chip: `charging`, `charging done, battery full`, `on battery`, or
`IP5306 asleep`. While charging, the voltage reads a little high.

> [!IMPORTANT]
> **The IP5306 may be asleep.** Asleep, it does not answer on I²C at all: it is missing
> from an I²C scan and this sketch prints `IP5306 asleep`. That happens when the
> ESP32-S3 runs from its own USB port while the battery's 5 V is off. **Press the power
> button**, or plug a cable into TinkerPad's own Type-C charging port (not the ports on
> the ESP32-S3 board), and it wakes up.

**Pins:** battery voltage on GPIO3 (through a 100k/100k divider, so the pin sees half).
IP5306 on I²C at 0x75 (SDA 9, SCL 8).

## The power button

The button by the battery (SW2) goes straight to the IP5306's KEY pin. It is not
connected to a GPIO, but the ESP32 can still see it held: IP5306 register `0x77`, bit 6.

- **Short press:** turns the 5 V output on, to run the board from the battery.
- **Long press (about 2 s):** turns the 5 V output off. With the charging port plugged
  in, the output stays on.

A new battery may need the charging port plugged in once before the button works.

## Keeping the power on

On battery the IP5306 switches its 5 V off after about 32 seconds when the board draws
very little: LEDs dark and no sound. `KEEP_POWER_ON` (on by default) tells it not to.

That setting has a side effect: it also stops the power button from switching the 5 V
off. So `ip5306Service()` drops it while the button is held, which lets the long press
work, and sets it again when you let go. For that it has to run often: call it at the
top of `loop()` and keep `loop()` free of long `delay()`s.

The IP5306 forgets its settings whenever the battery is unplugged, so a program has to
set them again: `ip5306Service()` checks every two seconds and puts them back. `ip5306.h`
has the code to copy into your own sketch. Every TinkerPad example (games, music, apps)
already does.

## Charge current

TinkerPad comes with a **300 mAh** battery, but the IP5306 starts up set to charge at
about 2250 mA, far too fast for a cell that small. `CHARGE_MA` (250 by default) sets it
lower. With a bigger battery you can raise it, but keep it at or below the battery's
capacity in mAh. Like the power setting, the IP5306 forgets this when the battery is
unplugged, so `ip5306Service()` sets it again too.

## Run it

Open `BatteryTest.ino` in the Arduino IDE and upload it. The board settings and the full setup steps
are in the [hardware test README](../README.md). Library needed: none.
