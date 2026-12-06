// ip5306.h - talks to the IP5306 battery chip over I2C
//
// The IP5306 charges the battery and boosts it to 5 V for the board.
// Injoinic does not publish its I2C registers; the ones used here are the
// ones the maker community has worked out (the same set M5Stack uses), checked
// on TinkerPad itself where they disagreed.
//
// Things to know:
//   - The chip only answers on I2C while its 5 V is on or it is charging.
//     Otherwise every read fails (returns -1).
//   - Settings live in RAM inside the chip. They survive the chip switching
//     its 5 V off, but unplug the battery and they go back to the factory
//     values, so a program has to write them again: ip5306Service() does.
//   - The power button (SW2) is on the IP5306's KEY pin, not on a GPIO.
//     Short press: 5 V on. Long press (about 2 s): 5 V off. The ESP32 can
//     still see it held, in register 0x77 bit 6.

#pragma once
#include <Wire.h>

#define IP5306_ADDR  0x75

// Registers
#define IP5306_SYS_CTL0  0x00   // bit5: boost on, bit2: switch on when a load appears,
                                // bit1: keep 5 V on at light load, bit0: button may switch off
#define IP5306_SYS_CTL1  0x01   // bit7: 1 = long press switches off, 0 = double press
#define IP5306_CHG_CUR   0x24   // bits 0-4: charge current, 50 mA + 100 mA steps
#define IP5306_READ0     0x70   // bit3: charger plugged in and charging
#define IP5306_READ1     0x71   // bit3: battery full
#define IP5306_KEY       0x77   // bit6: power button held right now

// Read one register. Returns 0-255, or -1 if the chip did not answer.
inline int ip5306Read(uint8_t reg) {
    Wire.beginTransmission(IP5306_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom(IP5306_ADDR, 1) != 1) return -1;
    return Wire.read();
}

// Write one register. Returns true if the chip answered.
inline bool ip5306Write(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(IP5306_ADDR);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

// Is the chip awake and answering?
inline bool ip5306Awake() {
    return ip5306Read(IP5306_SYS_CTL0) >= 0;
}

// Is the power USB-C plugged in and charging the battery?
inline bool ip5306Charging() {
    int v = ip5306Read(IP5306_READ0);
    return v >= 0 && (v & 0x08);
}

// Has charging finished?
inline bool ip5306Full() {
    int v = ip5306Read(IP5306_READ1);
    return v >= 0 && (v & 0x08);
}

// Is the power button held down right now?
inline bool ip5306ButtonHeld() {
    int v = ip5306Read(IP5306_KEY);
    return v >= 0 && (v & 0x40);
}

// By default the IP5306 switches its 5 V off after 32 s when the board draws
// very little (LEDs off, no sound). Call this with true to stop that.
// Note: while this is on, the button cannot switch the 5 V off either.
// ip5306Service() handles that for you by dropping it while the button is held.
inline bool ip5306KeepPowerOn(bool on) {
    int v = ip5306Read(IP5306_SYS_CTL0);
    if (v < 0) return false;
    v = on ? (v | 0x02) : (v & ~0x02);
    return ip5306Write(IP5306_SYS_CTL0, v);
}

// Set the charge current, 50 to 3150 mA in 100 mA steps (50, 150, 250, ...).
// The chip starts at about 2250 mA, far too much for a small cell. Keep it at
// or below the cell's capacity: 250 mA for TinkerPad's 300 mAh battery.
inline bool ip5306SetChargeCurrent(int mA) {
    int v = ip5306Read(IP5306_CHG_CUR);
    if (v < 0) return false;
    int steps = (mA - 50) / 100;
    if (steps < 0)  steps = 0;
    if (steps > 31) steps = 31;
    return ip5306Write(IP5306_CHG_CUR, (v & 0xE0) | steps);
}

// The charge current the chip is set to, in mA, or -1 if it is asleep.
inline int ip5306ChargeCurrent() {
    int v = ip5306Read(IP5306_CHG_CUR);
    return v < 0 ? -1 : 50 + (v & 0x1F) * 100;
}

// Call this at the top of loop(), and keep loop() quick: no delay() longer
// than a few hundred ms, or a long press may not switch the board off.
//
// Every 50 ms it checks the power button. Every 2 s it checks that the IP5306
// charges at chargeMa and, with keepPowerOn, keeps its 5 V on at light load.
// It writes only when something has to change.
//
// "Keep 5 V on" also stops the button from switching the 5 V off, so while
// the button is held it is dropped, and the IP5306's own long press can switch
// the board off. Let go early and it is set again.
inline void ip5306Service(int chargeMa = 250, bool keepPowerOn = true) {
    static uint32_t lastKey = 0, lastAll = 0;
    static bool first = true;
    uint32_t now = millis();
    bool all = first || now - lastAll >= 2000;
    if (!all && now - lastKey < 50) return;
    first = false;
    lastKey = now;

    int ctl = ip5306Read(IP5306_SYS_CTL0);
    if (ctl < 0) return;                       // asleep: nothing to set

    bool held = ip5306ButtonHeld();
    int want = ctl | 0x20 | 0x01;              // boost on; the button may switch it off
    want &= ~0x04;                             // no switch-on from load: the board's own draw would turn it straight back on
    want = (keepPowerOn && !held) ? (want | 0x02) : (want & ~0x02);
    if (want != ctl) ip5306Write(IP5306_SYS_CTL0, want);

    if (!all) return;
    lastAll = now;

    int c1 = ip5306Read(IP5306_SYS_CTL1);
    if (c1 >= 0 && !(c1 & 0x80)) ip5306Write(IP5306_SYS_CTL1, c1 | 0x80);   // long press switches off

    int steps = (chargeMa - 50) / 100;
    if (steps < 0)  steps = 0;
    if (steps > 31) steps = 31;
    int cur = ip5306Read(IP5306_CHG_CUR);
    if (cur >= 0 && (cur & 0x1F) != steps) {
        ip5306Write(IP5306_CHG_CUR, (cur & 0xE0) | steps);
    }
}
