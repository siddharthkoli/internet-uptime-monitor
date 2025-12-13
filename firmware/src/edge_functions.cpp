#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>

#include "constants.h"
#include "networking.h"
#include "logger.h"

const String SERVICE = "edge_functions";

extern Preferences prefs;

bool uploadLogs(const String &jsonStr) {
  String responseBody;
  int code = httpPost(jsonStr, UPLOAD_FUNCTION_URL, UPLOAD_FUNCTION_JWT, responseBody);
  if (code < 200 || code >= 300) {
    logf("Log upload returned code %d", LOG_LEVEL_WARNING, SERVICE, code);
    return false;
  }

  return true;
}

bool fetchDeviceConfig() {
  String responseBody;
  int code = httpGet(CONFIG_FUNCTION_URL, CONFIG_FUNCTION_JWT, responseBody);

  String payload = responseBody;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    logf("Failed to parse config JSON: %s", LOG_LEVEL_ERROR, SERVICE, err.c_str());
    return false;
  }

  bool anyWritten = false;

  logf("Fetched device config: %s", LOG_LEVEL_INFO, SERVICE, payload.c_str());

  if (doc.containsKey("SND_INTRVL")) {
    unsigned long v = doc["SND_INTRVL"]["config_value"].as<unsigned long>();
    unsigned long old = prefs.getUInt("SND_INTRVL", 0);
    if (v != old) { 
        prefs.putUInt("SND_INTRVL", v);
        anyWritten = true; 
    }
  }

  if (doc.containsKey("GRF_LOG_UPL")) {
    bool v = doc["GRF_LOG_UPL"]["config_value"].as<bool>();
    Serial.printf("Fetched GRF_LOG_UPL: %d\n", v);
    bool old = prefs.getBool("GRAFANA_LOG", !v);
    if (v != old) { 
        prefs.putBool("GRAFANA_LOG", v);
        anyWritten = true; 
    }
  }

  if (doc.containsKey("BGN_STRG_CLR")) {
    bool v = doc["BGN_STRG_CLR"]["config_value"].as<bool>();
    Serial.printf("Fetched BGN_STRG_CLR: %d\n", v);
    bool old = prefs.getBool("STORAGE_CLEAR", !v);
    if (v != old) { 
        prefs.putBool("STORAGE_CLEAR", v);
        anyWritten = true; 
    }
  }

  if (anyWritten) {
    logln("Device config updated and persisted.", LOG_LEVEL_INFO, SERVICE);
  }
  prefs.end();
  return true;
}