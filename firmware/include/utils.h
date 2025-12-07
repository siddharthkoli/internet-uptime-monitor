#ifndef UTILS_H
#define UTILS_H

// Blink helpers
void blinkLED(int delayMs);
void blinkLED(int times, int delayMs);

// Bitmask helpers for storage
void bitSet(uint8_t buf[180], uint16_t minuteOfDay);
void bitClear(uint8_t buf[180], uint16_t minuteOfDay);
bool bitTest(const uint8_t buf[180], uint16_t minuteOfDay);
uint16_t bitCount(const uint8_t buf[180]);

// Filename helper
String makeFailFilenameForDate(uint8_t day, uint8_t month, uint8_t yearOffset);

#endif
