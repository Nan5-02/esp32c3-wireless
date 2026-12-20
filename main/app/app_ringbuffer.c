#include "app/app_ringbuffer.h"

#include <stdlib.h>
#include <string.h>

#include "freertos/task.h"

#define RINGBUFFER_DEFAULT_HIGH_WATER_PERMILLE 800
#define RINGBUFFER_DEFAULT_LOW_WATER_PERMILLE  200

static void ringbuffer_apply_config(app_ringbuffer_t *ring,
                                    const app_ringbuffer_config_t *config)
{
    ring->high_water_permille = config != NULL
        ? config->high_water_permille
        : RINGBUFFER_DEFAULT_HIGH_WATER_PERMILLE;
    ring->low_water_permille = config != NULL
        ? config->low_water_permille
        : RINGBUFFER_DEFAULT_LOW_WATER_PERMILLE;
}

static esp_err_t ringbuffer_init_common(app_ringbuffer_t *ring,
                                         uint8_t *storage,
                                         size_t capacity,
                                         const app_ringbuffer_config_t *config,
                                         bool owns_storage)
{
    if (ring == NULL || storage == NULL || capacity == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (config != NULL &&
        (config->high_water_permille > 1000 ||
         config->low_water_permille > 1000 ||
         config->low_water_permille > config->high_water_permille)) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(ring, 0, sizeof(*ring));
    ring->storage = storage;
    ring->capacity = capacity;
    ring->owns_storage = owns_storage;
    ringbuffer_apply_config(ring, config);
    ring->lock = xSemaphoreCreateMutex();
    if (ring->lock == NULL) {
        memset(ring, 0, sizeof(*ring));
        return ESP_ERR_NO_MEM;
    }

    ring->rate_window_start = xTaskGetTickCount();
    return ESP_OK;
}

static bool ringbuffer_lock(const app_ringbuffer_t *ring)
{
    return ring != NULL && ring->lock != NULL &&
           xSemaphoreTake(ring->lock, portMAX_DELAY) == pdTRUE;
}

static void ringbuffer_unlock(const app_ringbuffer_t *ring)
{
    xSemaphoreGive(ring->lock);
}

static bool ringbuffer_reached_watermark(size_t used, size_t capacity,
                                         uint16_t permille)
{
    return permille != 0 &&
           used >= ((capacity * permille + 999U) / 1000U);
}

static bool ringbuffer_below_watermark(size_t used, size_t capacity,
                                       uint16_t permille)
{
    return permille != 0 &&
           used <= ((capacity * permille) / 1000U);
}

esp_err_t app_ringbuffer_init(app_ringbuffer_t *ring, size_t capacity,
                              const app_ringbuffer_config_t *config)
{
    uint8_t *storage;
    esp_err_t result;

    if (ring == NULL || capacity == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    storage = calloc(1, capacity);
    if (storage == NULL) {
        return ESP_ERR_NO_MEM;
    }

    result = ringbuffer_init_common(ring, storage, capacity, config, true);
    if (result != ESP_OK) {
        free(storage);
    }
    return result;
}

esp_err_t app_ringbuffer_init_static(app_ringbuffer_t *ring, uint8_t *storage,
                                     size_t capacity,
                                     const app_ringbuffer_config_t *config)
{
    return ringbuffer_init_common(ring, storage, capacity, config, false);
}

void app_ringbuffer_deinit(app_ringbuffer_t *ring)
{
    if (ring == NULL || ring->lock == NULL) {
        return;
    }

    vSemaphoreDelete(ring->lock);
    if (ring->owns_storage) {
        free(ring->storage);
    }
    memset(ring, 0, sizeof(*ring));
}

size_t app_ringbuffer_write(app_ringbuffer_t *ring, const void *data, size_t length)
{
    size_t old_used;
    size_t write_length;
    size_t first_length;
    const uint8_t *source = data;

    if (ring == NULL || data == NULL || length == 0 || !ringbuffer_lock(ring)) {
        return 0;
    }

    write_length = length < (ring->capacity - ring->used)
        ? length
        : ring->capacity - ring->used;
    old_used = ring->used;

    if (write_length > 0) {
        first_length = ring->capacity - ring->write_index;
        if (first_length > write_length) {
            first_length = write_length;
        }

        memcpy(ring->storage + ring->write_index, source, first_length);
        if (write_length > first_length) {
            memcpy(ring->storage, source + first_length,
                   write_length - first_length);
        }

        ring->write_index = (ring->write_index + write_length) % ring->capacity;
        ring->used += write_length;
        ring->total_input_bytes += write_length;
        if (ring->used > ring->high_water_mark) {
            ring->high_water_mark = ring->used;
        }

        if (!ringbuffer_reached_watermark(old_used, ring->capacity,
                                          ring->high_water_permille) &&
            ringbuffer_reached_watermark(ring->used, ring->capacity,
                                         ring->high_water_permille)) {
            ring->high_water_events++;
        }
    }

    ring->dropped_bytes += length - write_length;
    ringbuffer_unlock(ring);
    return write_length;
}

size_t app_ringbuffer_read(app_ringbuffer_t *ring, void *data, size_t length)
{
    size_t old_used;
    size_t read_length;
    size_t first_length;
    uint8_t *destination = data;

    if (ring == NULL || data == NULL || length == 0 || !ringbuffer_lock(ring)) {
        return 0;
    }

    read_length = length < ring->used ? length : ring->used;
    old_used = ring->used;

    if (read_length > 0) {
        first_length = ring->capacity - ring->read_index;
        if (first_length > read_length) {
            first_length = read_length;
        }

        memcpy(destination, ring->storage + ring->read_index, first_length);
        if (read_length > first_length) {
            memcpy(destination + first_length, ring->storage,
                   read_length - first_length);
        }

        ring->read_index = (ring->read_index + read_length) % ring->capacity;
        ring->used -= read_length;
        ring->total_output_bytes += read_length;

        if (!ringbuffer_below_watermark(old_used, ring->capacity,
                                        ring->low_water_permille) &&
            ringbuffer_below_watermark(ring->used, ring->capacity,
                                       ring->low_water_permille)) {
            ring->low_water_events++;
        }
    }

    ringbuffer_unlock(ring);
    return read_length;
}

size_t app_ringbuffer_peek(const app_ringbuffer_t *ring, void *data, size_t length)
{
    size_t read_length;
    size_t first_length;
    uint8_t *destination = data;

    if (ring == NULL || data == NULL || length == 0 || !ringbuffer_lock(ring)) {
        return 0;
    }

    read_length = length < ring->used ? length : ring->used;
    first_length = ring->capacity - ring->read_index;
    if (first_length > read_length) {
        first_length = read_length;
    }

    if (read_length > 0) {
        memcpy(destination, ring->storage + ring->read_index, first_length);
        if (read_length > first_length) {
            memcpy(destination + first_length, ring->storage,
                   read_length - first_length);
        }
    }

    ringbuffer_unlock(ring);
    return read_length;
}

size_t app_ringbuffer_discard(app_ringbuffer_t *ring, size_t length)
{
    size_t discard_length;

    if (ring == NULL || length == 0 || !ringbuffer_lock(ring)) {
        return 0;
    }

    discard_length = length < ring->used ? length : ring->used;
    ring->read_index = (ring->read_index + discard_length) % ring->capacity;
    ring->used -= discard_length;
    ring->dropped_bytes += discard_length;

    if (discard_length > 0 &&
        !ringbuffer_below_watermark(ring->used + discard_length, ring->capacity,
                                    ring->low_water_permille) &&
        ringbuffer_below_watermark(ring->used, ring->capacity,
                                   ring->low_water_permille)) {
        ring->low_water_events++;
    }

    ringbuffer_unlock(ring);
    return discard_length;
}

void app_ringbuffer_clear(app_ringbuffer_t *ring)
{
    if (ring == NULL || !ringbuffer_lock(ring)) {
        return;
    }

    ring->dropped_bytes += ring->used;
    ring->read_index = 0;
    ring->write_index = 0;
    ring->used = 0;
    ringbuffer_unlock(ring);
}

size_t app_ringbuffer_used(const app_ringbuffer_t *ring)
{
    size_t used = 0;

    if (ringbuffer_lock(ring)) {
        used = ring->used;
        ringbuffer_unlock(ring);
    }
    return used;
}

size_t app_ringbuffer_available(const app_ringbuffer_t *ring)
{
    size_t available = 0;

    if (ringbuffer_lock(ring)) {
        available = ring->capacity - ring->used;
        ringbuffer_unlock(ring);
    }
    return available;
}

esp_err_t app_ringbuffer_get_metrics(app_ringbuffer_t *ring,
                                     app_ringbuffer_metrics_t *metrics,
                                     bool reset_rate_window)
{
    TickType_t now;
    TickType_t elapsed_ticks;
    uint32_t elapsed_ms;
    uint64_t input_bytes;
    uint64_t output_bytes;

    if (ring == NULL || metrics == NULL || !ringbuffer_lock(ring)) {
        return ESP_ERR_INVALID_ARG;
    }

    now = xTaskGetTickCount();
    elapsed_ticks = now - ring->rate_window_start;
    elapsed_ms = elapsed_ticks * portTICK_PERIOD_MS;
    input_bytes = ring->total_input_bytes - ring->rate_input_start;
    output_bytes = ring->total_output_bytes - ring->rate_output_start;

    memset(metrics, 0, sizeof(*metrics));
    metrics->capacity = ring->capacity;
    metrics->used = ring->used;
    metrics->available = ring->capacity - ring->used;
    metrics->high_water_mark = ring->high_water_mark;
    metrics->usage_permille =
        (uint16_t)(((uint64_t)ring->used * 1000U) / ring->capacity);
    metrics->available_permille = 1000U - metrics->usage_permille;
    metrics->high_water_permille = ring->high_water_permille;
    metrics->low_water_permille = ring->low_water_permille;
    metrics->high_water_active = ringbuffer_reached_watermark(
        ring->used, ring->capacity, ring->high_water_permille);
    metrics->low_water_active = ringbuffer_below_watermark(
        ring->used, ring->capacity, ring->low_water_permille);
    metrics->high_water_events = ring->high_water_events;
    metrics->low_water_events = ring->low_water_events;
    metrics->total_input_bytes = ring->total_input_bytes;
    metrics->total_output_bytes = ring->total_output_bytes;
    metrics->dropped_bytes = ring->dropped_bytes;
    metrics->rate_window_ms = elapsed_ms;
    if (elapsed_ms > 0) {
        metrics->input_rate_bps = (input_bytes * 1000U) / elapsed_ms;
        metrics->output_rate_bps = (output_bytes * 1000U) / elapsed_ms;
    }

    if (reset_rate_window) {
        ring->rate_window_start = now;
        ring->rate_input_start = ring->total_input_bytes;
        ring->rate_output_start = ring->total_output_bytes;
    }

    ringbuffer_unlock(ring);
    return ESP_OK;
}
