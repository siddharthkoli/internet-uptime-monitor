#include <Arduino.h>
#include "utils.h"

#include <stdio.h>
#include "constants.h"

// Bitmask helpers moved from storage_binary.cpp
void bitSet(uint8_t buf[180], uint16_t minuteOfDay) {
    if (minuteOfDay >= 1440) return;
    uint16_t byteIndex = minuteOfDay / 8;
    uint8_t bitIndex = minuteOfDay % 8;
    buf[byteIndex] |= (1 << bitIndex);
}

void bitClear(uint8_t buf[180], uint16_t minuteOfDay) {
    if (minuteOfDay >= 1440) return;
    uint16_t byteIndex = minuteOfDay / 8;
    uint8_t bitIndex = minuteOfDay % 8;
    buf[byteIndex] &= ~(1 << bitIndex);
}

bool bitTest(const uint8_t buf[180], uint16_t minuteOfDay) {
    if (minuteOfDay >= 1440) return false;
    uint16_t byteIndex = minuteOfDay / 8;
    uint8_t bitIndex = minuteOfDay % 8;
    return (buf[byteIndex] & (1 << bitIndex)) != 0;
}

uint16_t bitCount(const uint8_t buf[180]) {
    uint16_t count = 0;
    for (size_t i = 0; i < 180; i++) {
        count += __builtin_popcount(buf[i]);
    }
    return count;
}

String makeFailFilenameForDate(uint8_t day, uint8_t month, uint8_t yearOffset) {
    char buf[32];
    uint16_t year = 2025 + yearOffset;
    snprintf(buf, sizeof(buf), "/fail_%04d%02d%02d.bin", year, month, day);
    return String(buf);
}

void blinkLED(int delayMs) {
    digitalWrite(LED_BUILTIN, HIGH);
    ::delay(delayMs);
    digitalWrite(LED_BUILTIN, LOW);
    ::delay(delayMs);
}

void blinkLED(int times, int delayMs) {
    for (int i = 0; i < times; i++) {
        blinkLED(delayMs);
    }
}