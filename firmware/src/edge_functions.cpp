#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>

#include "constants.h"
#include "networking.h"
#include "logger.h"

const String SERVICE = "edge_functions";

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

  JsonDocument<1024> doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    logf("Failed to parse config JSON: %s", LOG_LEVEL_ERROR, SERVICE, err.c_str());
    return false;
  }

  Preferences p;
  p.begin("netmon", false);
  bool anyWritten = false;

    

  if (doc.containsKey("SEND_INTERVAL")) {
    unsigned long v = doc["SEND_INTERVAL"]["config_value"].as<unsigned long>();
    unsigned long old = p.getUInt("SEND_INTERVAL", 0);
    if (v != old) { 
        p.putUInt("SEND_INTERVAL", v);
        anyWritten = true; 
    }
  }

  if (doc.containsKey("ENABLE_GRAFANA_LOG_UPLOAD")) {
    bool v = doc["ENABLE_GRAFANA_LOG_UPLOAD"]["config_value"].as<bool>();
    bool old = p.getBool("ENABLE_GRAFANA_LOG_UPLOAD", !v);
    if (v != old) { 
        p.putBool("ENABLE_GRAFANA_LOG_UPLOAD", v);
        anyWritten = true; 
    }
  }

  if (doc.containsKey("STORAGE_CLEAR_BEFORE_BEGIN")) {
    bool v = doc["STORAGE_CLEAR_BEFORE_BEGIN"]["config_value"].as<bool>();
    bool old = p.getBool("STORAGE_CLEAR_BEFORE_BEGIN", !v);
    if (v != old) { 
        p.putBool("STORAGE_CLEAR_BEFORE_BEGIN", v);
        anyWritten = true; 
    }
  }

  if (anyWritten) {
    logln("Device config updated and persisted.", LOG_LEVEL_INFO, SERVICE);
  }
  p.end();
  return true;
}