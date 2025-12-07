#ifndef STORAGE_H
#define STORAGE_H

// ============================================================================
// Storage API (wraps binary format)
// ============================================================================
//
// SPIFFS-based binary storage for failed minute records using per-day bitmask files.
// 
// Format: Each calendar day gets a file `/fail_YYYYMMDD.bin` containing:
//   - Header: 4-byte magic "FMB1" + version + reserved
//   - Body: 180 bytes (1440 bits, one per minute)
//   - Footer: 2-byte CRC16
// 
// Total per-day: ~187 bytes (vs ~1-2 KB per day with JSON format)
//
// For upload: use FailedMinutesBatchGenerator (from storage_binary.h) to iterate
// failed minutes in bounded batches (16 KB default payload cap).
//

/**
 * Initialize storage system.
 * - Mounts SPIFFS
 * - Runs boot recovery (cleans up temp files)
 * - Migrates old JSON format to binary if needed
 * - Optionally clears all failed logs if clearBeforeBegin=true
 * - Logs storage diagnostics
 */
void storageInit(bool clearBeforeBegin = false);

/**
 * Record a failed minute.
 * Called from main loop when HTTP POST fails.
 * Uses current NTP time to extract date+minute, sets bit in that day's bitmask file.
 * Note: jsonStr parameter is kept for API compatibility but not used (uses time_utils instead).
 */
void saveFailedLog(String jsonStr);

/**
 * [Deprecated in binary format] Read failed logs as JSON array.
 * Only used for legacy diagnostics or fallback. For actual upload, use:
 *   FailedMinutesBatchGenerator gen(BATCH_SIZE);
 *   while (gen.hasNext()) { String batch = gen.nextBatch(); ... }
 * 
 * This function now scans old /failed_logs.txt if it exists; otherwise returns "[]".
 */
String readFailedLogs();

/**
 * Clear all failed logs.
 * Removes all `/fail_*.bin` files from SPIFFS.
 * Safe retry logic: attempts each file removal up to 3 times.
 */
void clearFailedLogs();

#endif
