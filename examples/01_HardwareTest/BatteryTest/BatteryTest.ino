// Battery Test - battery voltage and charging state
// Board: ESP32-S3 N16R8 (16 MB flash, 8 MB PSRAM)
// Setup guide: see ../README.md
//
// Two ways to look at the battery:
//   - GPIO3 reads the battery voltage through two 100k resistors, so the pin
//     sees half of it. This works all the time and is the best way to tell
//     how full the battery is.
//   - The IP5306 battery chip (I2C address 0x75) says whether it is
//     charging and whether the battery is full.
//
// The IP5306 may be asleep, and asleep it does not answer on I2C at all.
// That happens when the ESP32-S3 runs from its own USB port and the battery
// 5 V is off. To wake it, press the power button, or plug a cable into
// TinkerPad's own Type-C charging port (not the ports on the ESP32-S3 board).
//
// The power button (SW2) is wired to the IP5306 KEY pin, not to a GPIO:
// a short press turns the 5 V output on, a long press (about 2 s) turns it
// off. ip5306Service() has to run often for the long press to work.

#include <Wire.h>
#include "ip5306.h"

#define PIN_SDA        9
#define PIN_SCL        8
#define PIN_BATT_ADC   3

// true: tell the IP5306 to keep the 5 V on even when the board draws very
// little, so it does not switch off by itself on battery.
#define KEEP_POWER_ON  true

// Charge current in mA. TinkerPad comes with a 300 mAh battery, and the
// IP5306 starts at about 2250 mA, so this matters. Bigger battery? Raise it,
// but never above the battery's mAh.
#define CHARGE_MA      250

// Battery voltage in volts (average of 16 readings, times 2 for the resistors)
float batteryVolts() {
    uint32_t mv = 0;
    for (int i = 0; i < 16; i++) {
        mv += analogReadMilliVolts(PIN_BATT_ADC);
    }
    return mv / 16 * 2 / 1000.0;
}

// Rough charge level of a lithium battery from its voltage
int batteryPercent(float v) {
    const float volts[]   = {3.30, 3.60, 3.70, 3.75, 3.80, 3.90, 4.00, 4.10, 4.20};
    const int   percent[] = {   0,   10,   20,   30,   40,   60,   75,   90,  100};
    if (v <= volts[0]) return 0;
    for (int i = 1; i < 9; i++) {
        if (v <= volts[i]) {
            float f = (v - volts[i - 1]) / (volts[i] - volts[i - 1]);
            return percent[i - 1] + f * (percent[i] - percent[i - 1]);
        }
    }
    return 100;
}

void setup() {
    Serial.begin(115200);
    delay(600);
    Wire.begin(PIN_SDA, PIN_SCL);

    if (KEEP_POWER_ON) {
        if (ip5306KeepPowerOn(true)) {
            Serial.println("IP5306: 5 V set to stay on");
        } else {
            Serial.println("IP5306: asleep, could not set it (press the power button, or plug in the Type-C charging port)");
        }
    }

    if (ip5306SetChargeCurrent(CHARGE_MA)) {
        Serial.printf("IP5306: charge current set to %d mA\n", ip5306ChargeCurrent());
    }
}

void loop() {
    // Set them again whenever the IP5306 has forgotten them (the battery may
    // have been swapped, or the chip may only wake after setup() has run), and
    // watch the power button. Runs every pass, so loop() must stay quick.
    ip5306Service(CHARGE_MA, KEEP_POWER_ON);

    static uint32_t lastPrint = 0;
    if (millis() - lastPrint < 2000) return;
    lastPrint = millis();

    float v = batteryVolts();
    Serial.printf("Battery %.2f V  ", v);
    if (v < 2.5) {
        Serial.print("(no battery?)  ");
    } else {
        Serial.printf("about %d%%  ", batteryPercent(v));
    }

    if (!ip5306Awake()) {
        Serial.println("| IP5306 asleep (press the power button, or plug in the Type-C charging port)");
    } else if (ip5306Full()) {
        Serial.println("| charging done, battery full");
    } else if (ip5306Charging()) {
        Serial.println("| charging");
    } else {
        Serial.println("| on battery");
    }
}
