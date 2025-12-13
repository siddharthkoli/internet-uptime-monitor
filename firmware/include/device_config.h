#ifndef DEVICE_CONFIG_H
#define DEVICE_CONFIG_H

#include <ArduinoJson.h>

#include "constants.h"

struct DeviceConfig {
    unsigned long sendInterval = SND_INTRVL;
    bool enableGrafanaLogUpload = GRF_LOG_UPL;
    bool storageClearBeforeBegin = BGN_STRG_CLR;
    bool enableSupabaseLogUpload = SUP_LOG_UPL;
};

void printDeviceConfig(const DeviceConfig& config);
void loadDeviceConfig(DeviceConfig& config, JsonDocument& doc);

#endif