#include <WiFi.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "time.h"

#include "utils.h"
#include "time_utils.h"
#include "storage.h"
#include "storage_binary.h"
#include "networking.h"
#include "logger.h"
#include "constants.h"


// ==== Globals ====
Preferences prefs;

const String SERVICE = "main";

// ==== SETUP ====
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.println("\n\n=== Device Booting ===");

  loggerInit();
  
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }
  
  prefs.begin("netmon", false);
  syncTime();

  logln("Connected to Wifi!", LOG_LEVEL_INFO, SERVICE);
  
  networkingInit();
  storageInit(STORAGE_CLEAR_BEFORE_BEGIN);


  // Align to the next real minute before starting loop
  waitUntilNextFullMinute();
}

void loop() {
  int minuteCounter = getMinuteOfDay();
  saveMinute(minuteCounter);

  // Prepare current log
  JsonDocument doc;
  doc["device_id"] = DEVICE_ID;
  doc["minute"] = minuteCounter;
  doc["status"] = "UP";
  String jsonStr;
  serializeJson(doc, jsonStr);

  logf("Minute %d -> sending log...\n", LOG_LEVEL_INFO, SERVICE, minuteCounter);

  // Try sending to Supabase with retries
  auto sendOp = [&]() {
    return httpPost(jsonStr, EDGE_FUNCTION_URL, EDGE_FUNCTION_JWT);
  };
  
  if (retryWithBackoff(sendOp)) {
    logln(" Sent successfully.", LOG_LEVEL_INFO, SERVICE);
    blinkLED(LED_BLINK_SUCCESS, DEFAULT_BLINK_DELAY_MS);
    
    // Update last_successful_upload with current minute
    time_t now = time(nullptr);
    struct tm *timeinfo = localtime(&now);
    DateMinute dm = {
      (uint8_t)timeinfo->tm_mday,
      (uint8_t)(timeinfo->tm_mon + 1),
      (uint8_t)(timeinfo->tm_year + 1900 - 2025),
      (uint16_t)minuteCounter
    };
    writeLastSuccessfulUpload(dm);
    
    // Now try to upload and clear historical failed logs (batched)
    // Compute batch size: assume ~85 bytes per entry on average
    const size_t AVG_ENTRY_SIZE = 85;
    size_t batchSize = BATCH_PAYLOAD_CAP_BYTES / AVG_ENTRY_SIZE;
    FailedMinutesBatchGenerator batchGen(batchSize);
    
    while (batchGen.hasNext()) {
      String batch = batchGen.nextBatch();
      logf("Uploading batch of %zu bytes...\n", LOG_LEVEL_INFO, SERVICE, batch.length());
      
      // Try to send the batch with retries
      auto batchOp = [&]() {
        return httpPost(batch, EDGE_FUNCTION_URL, EDGE_FUNCTION_JWT);
      };
      
      if (retryWithBackoff(batchOp, 1, 1000)) {
        logln("Batch uploaded successfully.", LOG_LEVEL_INFO, SERVICE);
        batchGen.markBatchSuccess();
        
        // Update last_successful_upload to reflect the newest uploaded minute
        DateMinute latestUploaded = batchGen.getLatestUploadedMinute();
        if (latestUploaded.minute > 0 || latestUploaded.day > 0) {
          writeLastSuccessfulUpload(latestUploaded);
        }
      } else {
        logln("Batch upload failed, stopping batch processing.", LOG_LEVEL_ERROR, SERVICE);
        break;
      }
      
      // Small delay to avoid hammering network
      delay(100);
    }
    
    logln("Batch upload pass complete.", LOG_LEVEL_INFO, SERVICE);
    
  } else {
    blinkLED(LED_BLINK_FAILURE, DEFAULT_BLINK_DELAY_MS);
    logln("Send failed — saving locally.", LOG_LEVEL_ERROR, SERVICE);
    doc["status"] = "DOWN";
    String failJson;
    serializeJson(doc, failJson);
    saveFailedLog(failJson);
  }

  // Wait until the next real minute tick
  waitUntilNextFullMinute();

  // String oldLogs = readFailedLogs();
  // Serial.printf("Old Logs: %s\n", oldLogs.c_str());
  // clearFailedLogs();
  // oldLogs = readFailedLogs();
  // Serial.printf("Old Logs after clear: %s\n", oldLogs.c_str());
  // delay(5000);
}
