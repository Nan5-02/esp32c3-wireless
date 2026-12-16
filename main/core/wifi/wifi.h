#ifndef WIFI_H
#define WIFI_H

#include "esp_err.h"

#define WIFI_SSID "CMCC-49H4"
#define WIFI_PASSWORD "fe5b6a5J"

esp_err_t wifi_init(void);

#endif // WIFI_H