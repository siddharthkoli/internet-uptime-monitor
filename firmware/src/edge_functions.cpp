#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <String.h>
#include <WiFi.h>

#include "constants.h"
#include "device_config.h"
#include "networking.h"
#include "logger.h"

const String SERVICE = "edge_functions";

extern DeviceConfig deviceConfig;

bool uploadLogs(const String &jsonStr) {
  if (!deviceConfig.enableSupabaseLogUpload) {
    return true;
  }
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
  String url = String(CONFIG_FUNCTION_URL) + "?deviceId=" + DEVICE_ID;
  int code = httpGet(url, CONFIG_FUNCTION_JWT, responseBody);

  String payload = responseBody;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    logf("Failed to parse config JSON: %s", LOG_LEVEL_ERROR, SERVICE, err.c_str());
    return false;
  }

  loadDeviceConfig(deviceConfig, doc);

  return true;
}