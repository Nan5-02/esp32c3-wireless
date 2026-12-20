#ifndef APP_RINGBUFFER_H
#define APP_RINGBUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t high_water_permille;
    uint16_t low_water_permille;
} app_ringbuffer_config_t;

typedef struct {
    uint8_t *storage;
    size_t capacity;
    size_t read_index;
    size_t write_index;
    size_t used;
    bool owns_storage;
    SemaphoreHandle_t lock;

    size_t high_water_mark;
    uint16_t high_water_permille;
    uint16_t low_water_permille;
    uint64_t total_input_bytes;
    uint64_t total_output_bytes;
    uint64_t dropped_bytes;
    uint32_t high_water_events;
    uint32_t low_water_events;

    TickType_t rate_window_start;
    uint64_t rate_input_start;
    uint64_t rate_output_start;
} app_ringbuffer_t;

typedef struct {
    size_t capacity;
    size_t used;
    size_t available;
    size_t high_water_mark;
    uint16_t usage_permille;
    uint16_t available_permille;

    uint16_t high_water_permille;
    uint16_t low_water_permille;
    bool high_water_active;
    bool low_water_active;
    uint32_t high_water_events;
    uint32_t low_water_events;

    uint64_t total_input_bytes;
    uint64_t total_output_bytes;
    uint64_t dropped_bytes;
    uint64_t input_rate_bps;
    uint64_t output_rate_bps;
    uint32_t rate_window_ms;
} app_ringbuffer_metrics_t;

/** 使用内部动态分配的存储区初始化。config 为 NULL 时使用 800/200 千分比水位。 */
esp_err_t app_ringbuffer_init(app_ringbuffer_t *ring, size_t capacity,
                              const app_ringbuffer_config_t *config);

/** 使用调用者提供的静态存储区初始化，避免运行时内存分配。 */
esp_err_t app_ringbuffer_init_static(app_ringbuffer_t *ring, uint8_t *storage,
                                     size_t capacity,
                                     const app_ringbuffer_config_t *config);

/** 释放内部存储区和锁；静态初始化的存储区不会被释放。 */
void app_ringbuffer_deinit(app_ringbuffer_t *ring);

/** 写入数据，返回实际写入字节数；空间不足时仅写入可容纳部分。 */
size_t app_ringbuffer_write(app_ringbuffer_t *ring, const void *data, size_t length);

/** 读取并移除数据，返回实际读取字节数。 */
size_t app_ringbuffer_read(app_ringbuffer_t *ring, void *data, size_t length);

/** 读取但不移除数据。 */
size_t app_ringbuffer_peek(const app_ringbuffer_t *ring, void *data, size_t length);

/** 丢弃已有数据，返回实际丢弃字节数。 */
size_t app_ringbuffer_discard(app_ringbuffer_t *ring, size_t length);

/** 清空数据，累计吞吐统计保持不变。 */
void app_ringbuffer_clear(app_ringbuffer_t *ring);

/** 已使用及剩余容量。 */
size_t app_ringbuffer_used(const app_ringbuffer_t *ring);
size_t app_ringbuffer_available(const app_ringbuffer_t *ring);

/**
 * 获取使用率、剩余率、历史最高水位、累计吞吐、事件和采样周期内流量。
 * reset_rate_window=true 会开始一个新的流量统计周期。
 */
esp_err_t app_ringbuffer_get_metrics(app_ringbuffer_t *ring,
                                      app_ringbuffer_metrics_t *metrics,
                                      bool reset_rate_window);

#ifdef __cplusplus
}
#endif

#endif
