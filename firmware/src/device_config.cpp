#include <ArduinoJson.h>

#include "device_config.h"
#include "logger.h"

const String SERVICE = "device_config";

void printDeviceConfig(const DeviceConfig& config) {
    logln("Device Configuration:", LOG_LEVEL_INFO, SERVICE);
    logf("  Send Interval: %lu ms\n", LOG_LEVEL_INFO, SERVICE, config.sendInterval);
    logf("  Grafana Log Upload: %s\n", LOG_LEVEL_INFO, SERVICE, config.enableGrafanaLogUpload ? "ENABLED" : "DISABLED");
    logf("  Storage Clear Before Begin: %s\n", LOG_LEVEL_INFO, SERVICE, config.storageClearBeforeBegin ? "ENABLED" : "DISABLED");
    logf("  Supabase Log Upload: %s\n", LOG_LEVEL_INFO, SERVICE, config.enableSupabaseLogUpload ? "ENABLED" : "DISABLED");
}

void loadDeviceConfig(DeviceConfig& config, JsonDocument& doc) {
    if (doc["SND_INTRVL"].is<JsonObject>()) {
        config.sendInterval = doc["SND_INTRVL"]["config_value"].as<unsigned long>();
    }
    if (doc["GRF_LOG_UPL"].is<JsonObject>()) {
        config.enableGrafanaLogUpload = doc["GRF_LOG_UPL"]["config_value"].as<String>() == "TRUE";
    }
    if (doc["BGN_STRG_CLR"].is<JsonObject>()) {
        config.storageClearBeforeBegin = doc["BGN_STRG_CLR"]["config_value"].as<String>() == "TRUE";
    }
    if (doc["SUP_LOG_UPL"].is<JsonObject>()) {
        config.enableSupabaseLogUpload = doc["SUP_LOG_UPL"]["config_value"].as<String>() == "TRUE";
    }
}