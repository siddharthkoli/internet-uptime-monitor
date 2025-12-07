#ifndef STORAGE_BINARY_H
#define STORAGE_BINARY_H

#include <Arduino.h>
#include <vector>

// ============================================================================
// Per-day bitmask binary storage for failed minute records
// ============================================================================
//
// File format: `/fail_YYYYMMDD.bin` (e.g., `/fail_20251130.bin`)
// - Header: 4 bytes magic "FMB1" + 1 byte version + 1 byte reserved
// - Body: 180 bytes (1440 bits, one per minute of day)
// - Total: ~186 bytes per day (header + 180-byte bitmask)
//
// Bit indexing: bit N represents minute N (0..1439)
// Byte layout within 180-byte buffer: LSB within each byte = smaller minute
//

// ============================================================================
// 4-byte last_successful_upload packing (little-endian)
// ============================================================================
//
// Byte 0–1 (16 bits): packed date
//   - bits 0–4 (5 bits):   day [1–31]
//   - bits 5–8 (4 bits):   month [1–12]
//   - bits 9–15 (7 bits):  year offset from 2025 [0–127]
//
// Byte 2–3 (16 bits): minute-of-day [0–1439]
//   - 11 bits used, 5 bits reserved for future use
//
// Enables safe backfill and minute-resolution tracking of last confirmed upload.

// Structured date+minute for convenience
struct DateMinute {
  uint8_t day;      // 1-31
  uint8_t month;    // 1-12
  uint8_t yearOffset; // offset from 2025
  uint16_t minute;  // 0-1439
};

// ============================================================================
// Core functions: per-day bitmask I/O
// ============================================================================

/**
 * Read a per-day bitmask file into a 180-byte buffer.
 * Returns true on success (file found and valid header).
 * If file missing or corrupted, logs error and returns false.
 */
bool readDayBitmask(const String &filename, uint8_t buf[180]);

/**
 * Write a 180-byte bitmask to a per-day file atomically.
 * Writes to temp file, validates, then renames to canonical filename.
 * Returns true on success.
 */
bool writeDayBitmaskAtomic(const String &filename, const uint8_t buf[180]);

/**
 * Generate filename for a given date: `/fail_YYYYMMDD.bin`
 */
String makeFailFilenameForDate(uint8_t day, uint8_t month, uint8_t yearOffset);

/**
 * Set bit in a 180-byte buffer for the given minute-of-day.
 */
void bitSet(uint8_t buf[180], uint16_t minuteOfDay);

/**
 * Clear bit in a 180-byte buffer for the given minute-of-day.
 */
void bitClear(uint8_t buf[180], uint16_t minuteOfDay);

/**
 * Test bit in a 180-byte buffer for the given minute-of-day.
 * Returns true if bit is set (failure recorded).
 */
bool bitTest(const uint8_t buf[180], uint16_t minuteOfDay);

/**
 * Count set bits in a 180-byte buffer.
 */
uint16_t bitCount(const uint8_t buf[180]);

// ============================================================================
// last_successful_upload helpers (4-byte packed date+minute)
// ============================================================================

/**
 * Read 4-byte packed last_successful_upload from file.
 * Returns DateMinute struct with unpacked values.
 * On file missing or read failure, returns sentinel (day=0, month=0, yearOffset=0, minute=0).
 */
DateMinute readLastSuccessfulUpload();

/**
 * Write DateMinute as 4-byte packed format to /last_successful_upload.dat.
 * Writes atomically (temp + rename).
 * Returns true on success.
 */
bool writeLastSuccessfulUpload(const DateMinute &dm);

/**
 * Pack DateMinute to uint32_t little-endian representation.
 */
uint32_t packDateMinute(const DateMinute &dm);

/**
 * Unpack uint32_t little-endian representation to DateMinute.
 */
DateMinute unpackDateMinute(uint32_t packed);

// ============================================================================
// Batch JSON generation (for upload)
// ============================================================================

/**
 * Generator state for iterating failed minutes as JSON batches.
 * Usage:
 *   FailedMinutesBatchGenerator gen(batchSize);
 *   while (gen.hasNext()) {
 *     String batchJson = gen.nextBatch();
 *     // POST batchJson
 *     // On success: gen.markBatchSuccess();
 *   }
 */
class FailedMinutesBatchGenerator {
 public:
  /**
   * Initialize generator. Will scan day files and prepare batches of given size.
   */
  explicit FailedMinutesBatchGenerator(size_t batchSize);

  /**
   * Check if more batches available.
   */
  bool hasNext();

  /**
   * Generate and return next batch as JSON array string.
   * Example: "[\n  {\"device_id\":\"ABC\",\"minute\":123,\"status\":\"DOWN\",\"date\":\"2025-11-30\"},\n  ...\n]"
   */
  String nextBatch();

  /**
   * Mark the most recently returned batch as successfully uploaded.
   * Clears corresponding bits and deletes/updates day files as needed.
   * Must be called after successful HTTP POST of nextBatch().
   */
  void markBatchSuccess();

  /**
   * Get the latest minute confirmed uploaded across all successful batches.
   * Useful for updating last_successful_upload.
   */
  DateMinute getLatestUploadedMinute();

 private:
  size_t batchSize_;
  std::vector<String> dayFilesToProcess_; // filenames to scan in order
  size_t currentFileIndex_;
  uint8_t currentBuffer_[180];
  int currentDay_, currentMonth_, currentYearOffset_; // tracking current file's date
  std::vector<uint16_t> minutesInCurrentBatch_; // minutes included in last nextBatch() call
  DateMinute latestUploaded_; // tracks newest confirmed minute
  bool initialized_;

  void initializeFileScan();
  bool loadNextDayFile();
};

// ============================================================================
// Migration and boot recovery
// ============================================================================

/**
 * Migrate from old newline-delimited JSON format (/failed_logs.txt) to new binary format.
 * Idempotent: safe to call multiple times.
 * On success, renames old file to .bak.
 * If migration fails partially, keeps both formats; safe to retry next boot.
 */
void migrateOldLogs();

/**
 * Boot-time recovery: detect and clean up temporary files.
 * Looks for /fail_*.bin.tmp and /last_successful_upload.dat.tmp files.
 * If temp file exists and canonical file missing, tries to validate and complete rename.
 * Logs any issues but does not abort.
 */
void bootRecovery();

// ============================================================================
// Utility: SPIFFS diagnostics
// ============================================================================

/**
 * Log all binary storage files currently on SPIFFS (for debugging).
 */
void logStorageInfo();

#endif // STORAGE_BINARY_H
