#include <FS.h>
#include <SPIFFS.h>

#include "storage.h"
#include "storage_binary.h"
#include "logger.h"
#include "time_utils.h"

const String SERVICE = "storage";

void storageInit(bool clearBeforeBegin) {
  if (!SPIFFS.begin(true)) {
    logln("SPIFFS init failed!", LOG_LEVEL_ERROR, SERVICE);
    return;
  }
  
  // Run boot recovery for temp files
  bootRecovery();
  
  // Migration from old newline JSON disabled: use new per-day bitmask flow only
  
  if (clearBeforeBegin) {
    clearFailedLogs();
  }
  
  // Log storage info for diagnostics
  logStorageInfo();
}

void saveFailedLog(String jsonStr) {
  // Extract minute from JSON if available, or use current minute
  // For simplicity, we'll use current minute from getMinuteOfDay()
  int minuteOfDay = getMinuteOfDay();
  
  // Get current date from time
  struct tm *timeinfo = localtime(&now);
  uint8_t day = timeinfo->tm_mday;
  uint8_t month = timeinfo->tm_mon + 1;
  uint8_t yearOffset = timeinfo->tm_year + 1900 - 2025;
  
  // Generate filename for today
  String filename = makeFailFilenameForDate(day, month, yearOffset);
  
  // Load or create the day's bitmask
  uint8_t buf[180];
  readDayBitmask(filename, buf);
  
  // Set the bit for this failed minute
  bitSet(buf, minuteOfDay);
  
  // Write atomically
  if (!writeDayBitmaskAtomic(filename, buf)) {
    logln("Failed to save failed log to binary storage", LOG_LEVEL_ERROR, SERVICE);
  }
}

String readFailedLogs() {
  // [Deprecated] This function is kept for API compatibility but no longer used.
  // For actual upload, use FailedMinutesBatchGenerator instead.
  // Returns empty array since we no longer store logs in newline JSON format.
  return "[]";
}

void clearFailedLogs() {
  logln("\nClearing all failed logs (binary format)", LOG_LEVEL_INFO, SERVICE);
  
  // Scan and remove all /fail_*.bin files
  File root = SPIFFS.open("/");
  if (!root) {
    logln("Failed to open root for clearing", LOG_LEVEL_ERROR, SERVICE);
    return;
  }
  
  File file = root.openNextFile();
  int removedCount = 0;
  while (file) {
    String name = file.name();
    if (name.startsWith("/fail_") && name.endsWith(".bin") && !name.endsWith(".tmp")) {
      for (int i = 0; i < 3; i++) {
        if (SPIFFS.remove(name)) {
          logf("Removed: %s\n", LOG_LEVEL_DEBUG, SERVICE, name.c_str());
          removedCount++;
          break;
        }
        delay(500);
      }
    }
    file = root.openNextFile();
  }
  root.close();
  
  logf("Cleared %d failed log file(s)\n", LOG_LEVEL_INFO, SERVICE, removedCount);
}
