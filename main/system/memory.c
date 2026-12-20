#include "memory.h"

#include <stddef.h>
#include <stdint.h>

#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "MEMORY";

static void print_heap_resource(const char *name, uint32_t caps)
{
    const size_t total = heap_caps_get_total_size(caps);
    const size_t free = heap_caps_get_free_size(caps);
    const size_t minimum = heap_caps_get_minimum_free_size(caps);
    const size_t largest = heap_caps_get_largest_free_block(caps);

    ESP_LOGI(TAG, "%s: 总空间=%zu bytes (%.1f KiB), 可用=%zu bytes (%.1f KiB), "
                  "最小可用=%zu bytes (%.1f KiB), 最大块=%zu bytes (%.1f KiB)",
             name,
             total, (double)total / 1024.0,
             free, (double)free / 1024.0,
             minimum, (double)minimum / 1024.0,
             largest, (double)largest / 1024.0);
}

esp_err_t memory_init(void)
{
    ESP_LOGI(TAG, "内存系统已初始化");
    return ESP_OK;
}

esp_err_t memory_printf(void)
{
    ESP_LOGI(TAG, "========== Memory resource information ==========");

    print_heap_resource("SRAM heap", MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (psram_total > 0) {
        print_heap_resource("PSRAM heap", MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    } else {
        ESP_LOGI(TAG, "PSRAM: 不可用或未初始化");
    }

    uint32_t flash_size = 0;
    const esp_err_t flash_ret = esp_flash_get_physical_size(NULL, &flash_size);
    if (flash_ret == ESP_OK) {
        ESP_LOGI(TAG, "闪存: 总空间=%lu bytes (%.1f MiB)",
                 (unsigned long)flash_size, (double)flash_size / (1024.0 * 1024.0));
    } else {
        ESP_LOGW(TAG, "闪存: 检测大小失败 (%s)", esp_err_to_name(flash_ret));
    }

    ESP_LOGI(TAG, "=================================================");
    return ESP_OK;
}