#include <FS.h>
#include <SPIFFS.h>
#include <ArduinoJson.h>
#include <map>
#include <algorithm>
#include "storage_binary.h"
#include "logger.h"
#include "constants.h"
#include "utils.h"

const String SERVICE = "storage_binary";

// ============================================================================
// Constants and helpers
// ============================================================================

// File header structure
static const char FAIL_FILE_MAGIC[4] = {'F', 'M', 'B', '1'};
static const uint8_t FAIL_FILE_VERSION = 1;
static const size_t FAIL_BITMASK_SIZE = 180; // 1440 bits / 8
static const size_t FAIL_FILE_HEADER_SIZE = 6; // 4 magic + 1 version + 1 reserved
static const size_t FAIL_FILE_TOTAL_SIZE = FAIL_FILE_HEADER_SIZE + FAIL_BITMASK_SIZE;

// ============================================================================
// Packing/unpacking for 4-byte last_successful_upload
// ============================================================================

uint32_t packDateMinute(const DateMinute &dm) {
  uint32_t packed = 0;
  
  // Pack date into bits 0-15
  packed |= (dm.day & 0x1F);           // bits 0-4
  packed |= ((dm.month & 0x0F) << 5);  // bits 5-8
  packed |= ((dm.yearOffset & 0x7F) << 9); // bits 9-15
  
  // Pack minute into bits 16-31
  packed |= ((dm.minute & 0x7FF) << 16); // bits 16-26
  
  return packed;
}

DateMinute unpackDateMinute(uint32_t packed) {
  DateMinute dm;
  dm.day = packed & 0x1F;
  dm.month = (packed >> 5) & 0x0F;
  dm.yearOffset = (packed >> 9) & 0x7F;
  dm.minute = (packed >> 16) & 0x7FF;
  return dm;
}

DateMinute readLastSuccessfulUpload() {
  File f = SPIFFS.open(LAST_SUCCESS_FILENAME, FILE_READ);
  if (!f) {
    logln("last_successful_upload file not found (first boot?)", LOG_LEVEL_WARNING, SERVICE);
    return {0, 0, 0, 0};
  }
  
  if (f.size() < 4) {
    logln("last_successful_upload file too small", LOG_LEVEL_ERROR, SERVICE);
    f.close();
    return {0, 0, 0, 0};
  }
  
  uint8_t buf[4];
  f.read(buf, 4);
  f.close();
  
  // Little-endian read
  uint32_t packed = buf[0] | (buf[1] << 8) | (buf[2] << 16) | (buf[3] << 24);
  return unpackDateMinute(packed);
}

bool writeLastSuccessfulUpload(const DateMinute &dm) {
  uint32_t packed = packDateMinute(dm);
  
  // Write to temp first
  File ftemp = SPIFFS.open(String(LAST_SUCCESS_FILENAME) + ".tmp", FILE_WRITE);
  if (!ftemp) {
    logln("Failed to open last_successful_upload.tmp for writing", LOG_LEVEL_ERROR, SERVICE);
    return false;
  }
  
  // Little-endian write
  uint8_t buf[4];
  buf[0] = packed & 0xFF;
  buf[1] = (packed >> 8) & 0xFF;
  buf[2] = (packed >> 16) & 0xFF;
  buf[3] = (packed >> 24) & 0xFF;
  
  size_t written = ftemp.write(buf, 4);
  ftemp.close();
  
  if (written != 4) {
    logln("Failed to write last_successful_upload.tmp", LOG_LEVEL_ERROR, SERVICE);
    SPIFFS.remove(String(LAST_SUCCESS_FILENAME) + ".tmp");
    return false;
  }
  
  // Atomic rename
  if (!SPIFFS.rename(String(LAST_SUCCESS_FILENAME) + ".tmp", LAST_SUCCESS_FILENAME)) {
    logln("Failed to rename last_successful_upload.tmp", LOG_LEVEL_ERROR, SERVICE);
    return false;
  }
  
  logf("Updated last_successful_upload: %02d/%02d/%04d %d\n", LOG_LEVEL_INFO, SERVICE,
       dm.day, dm.month, 2025 + dm.yearOffset, dm.minute);
  return true;
}

// ============================================================================
// Per-day bitmask read/write
// ============================================================================

bool readDayBitmask(const String &filename, uint8_t buf[180]) {
  File f = SPIFFS.open(filename, FILE_READ);
  if (!f) {
    logf("Day bitmask file not found: %s\n", LOG_LEVEL_WARNING, SERVICE, filename.c_str());
    memset(buf, 0, 180);
    return false;
  }
  
  if (f.size() != FAIL_FILE_TOTAL_SIZE) {
    logf("Day bitmask file invalid size: %s (expected %d, got %d)\n", LOG_LEVEL_ERROR, SERVICE,
         filename.c_str(), FAIL_FILE_TOTAL_SIZE, f.size());
    f.close();
    memset(buf, 0, 180);
    return false;
  }
  
  // Read and validate header
  uint8_t header[FAIL_FILE_HEADER_SIZE];
  f.read(header, FAIL_FILE_HEADER_SIZE);
  
  if (header[0] != FAIL_FILE_MAGIC[0] || header[1] != FAIL_FILE_MAGIC[1] ||
      header[2] != FAIL_FILE_MAGIC[2] || header[3] != FAIL_FILE_MAGIC[3]) {
    logf("Day bitmask file invalid magic: %s\n", LOG_LEVEL_ERROR, SERVICE, filename.c_str());
    f.close();
    memset(buf, 0, 180);
    return false;
  }
  
  if (header[4] != FAIL_FILE_VERSION) {
    logf("Day bitmask file unsupported version: %s (v%d)\n", LOG_LEVEL_ERROR, SERVICE,
         filename.c_str(), header[4]);
    f.close();
    memset(buf, 0, 180);
    return false;
  }
  
  // Read bitmask
  size_t read = f.read(buf, 180);
  if (read != 180) {
    logf("Day bitmask file read incomplete: %s\n", LOG_LEVEL_ERROR, SERVICE, filename.c_str());
    f.close();
    memset(buf, 0, 180);
    return false;
  }
  f.close();
  return true;
}

bool writeDayBitmaskAtomic(const String &filename, const uint8_t buf[180]) {
  String tmpFilename = filename + ".tmp";
  
  // Write to temp file
  File f = SPIFFS.open(tmpFilename, FILE_WRITE);
  if (!f) {
    logf("Failed to open temp file for writing: %s\n", LOG_LEVEL_ERROR, SERVICE, tmpFilename.c_str());
    return false;
  }
  
  // Write header
  f.write((uint8_t *)FAIL_FILE_MAGIC, 4);
  f.write(FAIL_FILE_VERSION);
  f.write((uint8_t)0); // reserved
  
  // Write bitmask
  f.write(buf, 180);
  
  
  f.close();
  
  // Verify temp file size
  File verify = SPIFFS.open(tmpFilename, FILE_READ);
  if (!verify || verify.size() != FAIL_FILE_TOTAL_SIZE) {
    logf("Temp file write verification failed: %s\n", LOG_LEVEL_ERROR, SERVICE, tmpFilename.c_str());
    if (verify) verify.close();
    SPIFFS.remove(tmpFilename);
    return false;
  }
  verify.close();
  
  // Atomic rename
  if (!SPIFFS.rename(tmpFilename, filename)) {
    logf("Failed to rename temp file to canonical: %s\n", LOG_LEVEL_ERROR, SERVICE, filename.c_str());
    SPIFFS.remove(tmpFilename);
    return false;
  }
  
  return true;
}

// ============================================================================
// FailedMinutesBatchGenerator
// ============================================================================

FailedMinutesBatchGenerator::FailedMinutesBatchGenerator(size_t batchSize)
    : batchSize_(batchSize), currentFileIndex_(0), currentDay_(0), currentMonth_(0),
      currentYearOffset_(0), latestUploaded_({0, 0, 0, 0}), initialized_(false) {
  initializeFileScan();
}

void FailedMinutesBatchGenerator::initializeFileScan() {
  dayFilesToProcess_.clear();
  currentFileIndex_ = 0;
  
  // Scan SPIFFS for fail_*.bin files in chronological order
  File root = SPIFFS.open("/");
  if (!root) {
    logln("Failed to open root for file scan", LOG_LEVEL_ERROR, SERVICE);
    return;
  }
  
  std::vector<String> files;
  File file = root.openNextFile();
  while (file) {
    String name = file.name();
    if (name.startsWith("/fail_") && name.endsWith(".bin") && !name.endsWith(".tmp")) {
      files.push_back(name);
    }
    file = root.openNextFile();
  }
  root.close();
  
  // Sort files chronologically
  std::sort(files.begin(), files.end());
  dayFilesToProcess_ = files;
  
  logf("Found %d day file(s) to process\n", LOG_LEVEL_INFO, SERVICE, dayFilesToProcess_.size());
  initialized_ = true;
}

bool FailedMinutesBatchGenerator::loadNextDayFile() {
  if (currentFileIndex_ >= dayFilesToProcess_.size()) {
    return false;
  }
  
  String filename = dayFilesToProcess_[currentFileIndex_];
  
  // Parse date from filename (e.g., /fail_20251130.bin)
  if (filename.length() < 18) {
    logf("Invalid filename format: %s\n", LOG_LEVEL_ERROR, SERVICE, filename.c_str());
    currentFileIndex_++;
    return loadNextDayFile();
  }
  
  // Extract YYYYMMDD
  String dateStr = filename.substring(6, 14); // "20251130"
  int year = dateStr.substring(0, 4).toInt();
  int month = dateStr.substring(4, 6).toInt();
  int day = dateStr.substring(6, 8).toInt();
  
  currentYearOffset_ = year - 2025;
  currentMonth_ = month;
  currentDay_ = day;
  
  if (!readDayBitmask(filename, currentBuffer_)) {
    logf("Failed to read day bitmask: %s\n", LOG_LEVEL_WARNING, SERVICE, filename.c_str());
    currentFileIndex_++;
    return loadNextDayFile();
  }
  
  logf("Loaded day file: %s (%d bits set)\n", LOG_LEVEL_DEBUG, SERVICE, 
       filename.c_str(), bitCount(currentBuffer_));
  
  return true;
}

bool FailedMinutesBatchGenerator::hasNext() {
  if (!initialized_) {
    return false;
  }
  
  if (currentFileIndex_ >= dayFilesToProcess_.size()) {
    return false;
  }
  
  if (bitCount(currentBuffer_) == 0 && currentFileIndex_ < dayFilesToProcess_.size()) {
    // Current day file exhausted, try next
    currentFileIndex_++;
    if (currentFileIndex_ < dayFilesToProcess_.size()) {
      return loadNextDayFile() || hasNext();
    }
    return false;
  }
  
  return true;
}

String FailedMinutesBatchGenerator::nextBatch() {
  minutesInCurrentBatch_.clear();
  
  // Ensure we have a valid day file loaded
  if (currentFileIndex_ >= dayFilesToProcess_.size()) {
    loadNextDayFile();
  }
  
  if (currentFileIndex_ >= dayFilesToProcess_.size()) {
    return "[]"; // No more data
  }
  
  // Build JSON array with up to batchSize_ entries
  String json = "[\n";
  bool first = true;
  
  while (minutesInCurrentBatch_.size() < batchSize_) {
    // Find next set bit
    bool foundBit = false;
    for (uint16_t m = 0; m < 1440; m++) {
      if (bitTest(currentBuffer_, m)) {
        minutesInCurrentBatch_.push_back(m);
        
        // Serialize this entry
        char entry[256];
        snprintf(entry, sizeof(entry),
                 "  {\"device_id\":\"%s\",\"minute\":%d,\"status\":\"DOWN\",\"date\":\"%04d-%02d-%02d\"}",
                 DEVICE_ID, m, 2025 + currentYearOffset_, currentMonth_, currentDay_);
        
        if (!first) json += ",\n";
        json += entry;
        first = false;
        
        foundBit = true;
        break;
      }
    }
    
    if (!foundBit) {
      // Current day exhausted, move to next
      currentFileIndex_++;
      if (!loadNextDayFile()) {
        break;
      }
    }
  }
  
  json += "\n]";
  
  logf("Generated batch with %d entries\n", LOG_LEVEL_DEBUG, SERVICE, minutesInCurrentBatch_.size());
  return json;
}

void FailedMinutesBatchGenerator::markBatchSuccess() {
  if (minutesInCurrentBatch_.empty()) {
    return;
  }
  
  // Clear bits for this batch's minutes
  for (uint16_t minute : minutesInCurrentBatch_) {
    bitClear(currentBuffer_, minute);
  }
  
  // Update latest uploaded minute
  if (!minutesInCurrentBatch_.empty()) {
    uint16_t lastMinute = minutesInCurrentBatch_.back();
    latestUploaded_ = {currentDay_, currentMonth_, (uint8_t)currentYearOffset_, lastMinute};
  }
  
  // Persist the updated buffer
  String filename = makeFailFilenameForDate(currentDay_, currentMonth_, currentYearOffset_);
  if (bitCount(currentBuffer_) == 0) {
    // All bits cleared, delete file
    logf("Deleting empty day file: %s\n", LOG_LEVEL_INFO, SERVICE, filename.c_str());
    SPIFFS.remove(filename);
  } else {
    // Update file with cleared bits
    writeDayBitmaskAtomic(filename, currentBuffer_);
  }
  
  minutesInCurrentBatch_.clear();
  logln("Marked batch as successfully uploaded", LOG_LEVEL_INFO, SERVICE);
}

DateMinute FailedMinutesBatchGenerator::getLatestUploadedMinute() {
  return latestUploaded_;
}

// Migration support removed: we no longer convert `/failed_logs.txt`.
// The device now uses the new per-day bitmask flow exclusively.

// ============================================================================
// Boot recovery
// ============================================================================

void bootRecovery() {
  logln("Running boot recovery for binary storage...", LOG_LEVEL_INFO, SERVICE);
  
  // Scan for .tmp files
  File root = SPIFFS.open("/");
  if (!root) {
    logln("Failed to open root for recovery", LOG_LEVEL_ERROR, SERVICE);
    return;
  }
  
  File file = root.openNextFile();
  int tmpCount = 0;
  while (file) {
    String name = file.name();
    
    if (name.endsWith(".tmp")) {
      logf("Found temp file during recovery: %s\n", LOG_LEVEL_WARNING, SERVICE, name.c_str());
      
      // Check if canonical file exists
      String canonical = name.substring(0, name.length() - 4); // remove .tmp
      File canonicalFile = SPIFFS.open(canonical, FILE_READ);
      
      if (!canonicalFile) {
        // Canonical doesn't exist; try to recover temp
        logf("Canonical missing for %s, attempting recovery...\n", LOG_LEVEL_WARNING, SERVICE, name.c_str());
        if (SPIFFS.rename(name, canonical)) {
          logf("Recovered temp file to canonical: %s\n", LOG_LEVEL_INFO, SERVICE, canonical.c_str());
        } else {
          logf("Failed to recover temp file: %s\n", LOG_LEVEL_ERROR, SERVICE, name.c_str());
          SPIFFS.remove(name);
        }
      } else {
        canonicalFile.close();
        // Canonical exists, discard temp
        logf("Canonical exists, discarding temp: %s\n", LOG_LEVEL_DEBUG, SERVICE, name.c_str());
        SPIFFS.remove(name);
      }
      
      tmpCount++;
    }
    
    file = root.openNextFile();
  }
  root.close();
  
  logf("Boot recovery complete (found and cleaned %d temp files)\n", LOG_LEVEL_INFO, SERVICE, tmpCount);
}

// ============================================================================
// Diagnostics
// ============================================================================

void logStorageInfo() {
  logln("\n=== Storage Info ===", LOG_LEVEL_INFO, SERVICE);
  
  File root = SPIFFS.open("/");
  if (!root) {
    logln("Failed to open root", LOG_LEVEL_ERROR, SERVICE);
    return;
  }
  
  uint32_t totalBytes = 0;
  uint32_t fileCount = 0;
  
  File file = root.openNextFile();
  while (file) {
    String name = file.name();
    uint32_t size = file.size();
    totalBytes += size;
    fileCount++;
    
    if (name.startsWith("/fail_") || name.startsWith("/last_success")) {
      logf("  %s: %u bytes\n", LOG_LEVEL_INFO, SERVICE, name.c_str(), size);
    }
    
    file = root.openNextFile();
  }
  root.close();
  
  logf("Total binary storage files: %u files, %u bytes\n", LOG_LEVEL_INFO, SERVICE, fileCount, totalBytes);
}
