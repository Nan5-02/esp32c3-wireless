#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "esp_err.h"

esp_err_t memory_init(void);
esp_err_t memory_printf(void);

#ifdef __cplusplus
}
#endif
