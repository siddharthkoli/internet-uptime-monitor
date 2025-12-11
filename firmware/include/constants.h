#ifndef CONSTANTS_H
#define CONSTANTS_H

#include "secrets.h"
#include <Preferences.h>

// WIFI Credentials
static const char* WIFI_SSID = ENV_WIFI_SSID;
static const char* WIFI_PASS = ENV_WIFI_PASS;

// Edge function that returns device config
static const char* CONFIG_FUNCTION_URL = ENV_CONFIG_FUNCTION_URL;
static const char* CONFIG_FUNCTION_JWT = ENV_CONFIG_FUNCTION_JWT;

// Edge function that stores uptime data
static const char* UPLOAD_FUNCTION_URL = ENV_UPLOAD_FUNCTION_URL;
static const char* UPLOAD_FUNCTION_JWT = ENV_UPLOAD_FUNCTION_JWT;

// Log Ingestion Endpoint
static const char* LOG_INGESTION_URL = ENV_LOG_INGESTION_URL;
static const char* LOG_INGESTION_JWT = ENV_LOG_INGESTION_JWT;

// Device ID
static const char* DEVICE_ID = "ESP32-01";

// LED Blink patterns
static const int LED_BLINK_SUCCESS = 1;
static const int LED_BLINK_FAILURE = 2;
static const int DEFAULT_BLINK_DELAY_MS = 250;

// Device storage
static const int STORAGE_CLEAR_BEFORE_BEGIN = false;

// Upload to grafana
static const bool ENABLE_GRAFANA_LOG_UPLOAD = false;

// Network
static const long SEND_INTERVAL = 60000;  // 1 min

// Extern reference to the global Preferences instance defined in `src/main.ino`
extern Preferences prefs;

// prefer values stored in Preferences
// otherwise fall back to compile-time constants above.
inline unsigned long getSendInterval() {
	return prefs.getUInt("SEND_INTERVAL", (unsigned long)SEND_INTERVAL);
}

inline bool getEnableGrafanaLogUpload() {
    return prefs.getBool("ENABLE_GRAFANA_LOG_UPLOAD", ENABLE_GRAFANA_LOG_UPLOAD);
}

inline bool getStorageClearBeforeBegin() {
    return prefs.getBool("STORAGE_CLEAR_BEFORE_BEGIN", STORAGE_CLEAR_BEFORE_BEGIN);
}

#endif