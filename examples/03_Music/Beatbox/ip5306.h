// ip5306.h - talks to the IP5306 battery chip over I2C
//
// The IP5306 charges the battery and boosts it to 5 V for the board.
// Injoinic does not publish its I2C registers; the ones used here are the
// ones the maker community has worked out (the same set M5Stack uses).
//
// Two things to know:
//   - The chip only answers on I2C while it is awake. Asleep, every read
//     fails (returns -1). Plugging a cable into TinkerPad's Type-C charging
//     port wakes it, and it stays awake while it charges.
//   - Settings live in RAM inside the chip. Unplug the battery and they go
//     back to the factory values, so write them again in every setup().

#pragma once
#include <Wire.h>

#define IP5306_ADDR  0x75

// Registers
#define IP5306_SYS_CTL0  0x00   // bit1: keep 5 V on even with a tiny load
#define IP5306_CHG_CUR   0x24   // bits 0-4: charge current, 50 mA + 100 mA steps
#define IP5306_READ0     0x70   // bit3: charger plugged in and charging
#define IP5306_READ1     0x71   // bit3: battery full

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

// By default the IP5306 switches its 5 V off after 32 s when the board draws
// very little (LEDs off, no sound). Call this with true to stop that.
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

// Call this at the top of loop(). Every 2 seconds it checks that the IP5306
// keeps its 5 V on and charges at chargeMa, and fixes it if not. Checking
// again and again matters: the chip forgets both whenever it goes to sleep,
// and it may only wake up after setup() has run, when the charging port is
// plugged in. It writes only when something has to change.
inline void ip5306Service(int chargeMa = 250, bool keepPowerOn = true) {
    static uint32_t last = 0;
    static bool first = true;
    if (!first && millis() - last < 2000) return;
    first = false;
    last = millis();

    int ctl = ip5306Read(IP5306_SYS_CTL0);
    if (ctl < 0) return;                       // asleep: nothing to set
    int want = keepPowerOn ? (ctl | 0x02) : (ctl & ~0x02);
    if (want != ctl) ip5306Write(IP5306_SYS_CTL0, want);

    int steps = (chargeMa - 50) / 100;
    if (steps < 0)  steps = 0;
    if (steps > 31) steps = 31;
    int cur = ip5306Read(IP5306_CHG_CUR);
    if (cur >= 0 && (cur & 0x1F) != steps) {
        ip5306Write(IP5306_CHG_CUR, (cur & 0xE0) | steps);
    }
}
