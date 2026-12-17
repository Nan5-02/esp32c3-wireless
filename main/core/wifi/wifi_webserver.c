#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "wifi_webserver.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

static const char *TAG = "App_Webserver";

/*实例化HTTP服务器句柄*/
static httpd_handle_t server = NULL;

#define DATA_BUFFER_SIZE 4096
static char data_buffer[DATA_BUFFER_SIZE];
static size_t data_length = 0;
static SemaphoreHandle_t data_mutex;

/*
ESP-IDF/CMake 对嵌入文件通常生成类似这样的符号
生成规则不是固定单词，而是文件路径中的：符号中的字母保留；
路径分隔符 / 和 . 等字符转换为 _；前缀统一为 _binary；后缀为 _start 和 _end。
因为下面这个路径：core/wifi/webserver.html
对应的符号通常为：
_binary_webserver_html_start
_binary_webserver_html_end
板子启动时，符号指向 Flash 中的这一段数据。HTML 的实际地址不需要手动计算，只需要根据起始和结束符号确定长度：
*/
extern const uint8_t webserver_html_start[] asm("_binary_webserver_v2_html_start");
extern const uint8_t webserver_html_end[] asm("_binary_webserver_v2_html_end");

/**
 * @brief 将数据追加到缓冲区
 *
 * @param text 要追加的数据
 */
static void append_data(const char *text)
{
    if (data_mutex == NULL)
    {
        data_mutex = xSemaphoreCreateMutex();
    }

    if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        return;
    }

    size_t text_length = strnlen(text, 512);

    if (text_length >= DATA_BUFFER_SIZE)
    {
        text_length = DATA_BUFFER_SIZE - 1;
    }

    if (data_length + text_length + 1 > DATA_BUFFER_SIZE)
    {
        size_t overflow = data_length + text_length + 1 - DATA_BUFFER_SIZE;

        if (overflow >= data_length)
        {
            data_length = 0;
        }
        else
        {
            memmove(data_buffer,
                    data_buffer + overflow,
                    data_length - overflow);
            data_length -= overflow;
        }
    }

    memcpy(data_buffer + data_length, text, text_length);
    data_length += text_length;
    data_buffer[data_length] = '\0';

    xSemaphoreGive(data_mutex);
}

/**
 * @brief favicon.ico 请求处理函数
 * @param req HTTP 请求句柄
 * @return esp_err_t ESP_OK 表示处理成功
 */
static esp_err_t favicon_handler(httpd_req_t *req)
{
    httpd_resp_set_status(req, "204 No Content");
    httpd_resp_set_type(req, "image/x-icon");
    return httpd_resp_send(req, NULL, 0);
}

/**
 * @brief 根路径处理函数
 *
 * @param req HTTP 请求句柄
 * @return esp_err_t ESP_OK 表示处理成功
 */
static esp_err_t root_handler(httpd_req_t *req)
{
    size_t html_size = webserver_html_end - webserver_html_start;

    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    return httpd_resp_send(req, (const char *)webserver_html_start, html_size);
}

/**
 * @brief 处理发送数据的请求
 *
 * @param req HTTP 请求句柄
 * @return esp_err_t ESP_OK 表示处理成功
 */
static esp_err_t send_handler(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len >= 512)
    {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "Invalid content length");
    }

    char input[512] = {0};
    int received = httpd_req_recv(req, input, req->content_len);

    if (received <= 0)
    {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "Receive failed");
    }

    input[received] = '\0';

    char tx_message[560];
    char rx_message[560];

    snprintf(tx_message, sizeof(tx_message), "[TX] %s\n", input);
    append_data(tx_message);

    if (strncmp(input, "PING", 4) == 0)
    {
        snprintf(rx_message, sizeof(rx_message), "[RX] PONG\n");
    }
    else if (strncmp(input, "STATUS", 6) == 0)
    {
        snprintf(rx_message, sizeof(rx_message), "[RX] ESP32 Ready\n");
    }
    else
    {
        snprintf(rx_message, sizeof(rx_message), "[RX] Echo: %s\n", input);
    }

    append_data(rx_message);
    ESP_LOGI(TAG, "网页发送: %s", input);

    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, rx_message);
}

/**
 * @brief 处理获取数据的请求
 *
 * @param req HTTP 请求句柄
 * @return esp_err_t ESP_OK 表示处理成功
 */
static esp_err_t data_handler(httpd_req_t *req)
{
    if (data_mutex == NULL)
    {
        data_mutex = xSemaphoreCreateMutex();
    }

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        esp_err_t result = httpd_resp_send(req, data_buffer, data_length);
        xSemaphoreGive(data_mutex);
        return result;
    }

    return httpd_resp_sendstr(req, "");
}

/**
 * @brief 处理清除数据的请求
 *
 * @param req HTTP 请求句柄
 * @return esp_err_t ESP_OK 表示处理成功
 */
static esp_err_t clear_handler(httpd_req_t *req)
{
    if (data_mutex == NULL)
    {
        data_mutex = xSemaphoreCreateMutex();
    }

    if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        data_length = 0;
        data_buffer[0] = '\0';
        xSemaphoreGive(data_mutex);
    }

    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, "OK");
}

/**
 * @brief 启动 WiFi Web 服务器
 *
 * @return esp_err_t ESP_OK 表示启动成功
 */
esp_err_t Wifi_Webserver_Start(void)
{
    if (server != NULL)
    {
        ESP_LOGI(TAG, "Webserver already running");
        return ESP_OK;
    }

    data_mutex = xSemaphoreCreateMutex();

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.max_uri_handlers = 16;
    config.server_port = 80;

    esp_err_t err = httpd_start(&server, &config);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "启动 HTTP 服务失败: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_handler,
        .user_ctx = NULL};

    httpd_uri_t favicon = {
        .uri = "/favicon.ico",
        .method = HTTP_GET,
        .handler = favicon_handler,
        .user_ctx = NULL};

    httpd_uri_t send_api = {
        .uri = "/api/send",
        .method = HTTP_POST,
        .handler = send_handler,
        .user_ctx = NULL};

    httpd_uri_t data_api = {
        .uri = "/api/data",
        .method = HTTP_GET,
        .handler = data_handler,
        .user_ctx = NULL};

    httpd_uri_t clear_api = {
        .uri = "/api/clear",
        .method = HTTP_POST,
        .handler = clear_handler,
        .user_ctx = NULL};

    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &favicon);
    err = httpd_register_uri_handler(server, &send_api);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "注册 /api/send 失败: %s", esp_err_to_name(err));
    }

    err = httpd_register_uri_handler(server, &data_api);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "注册 /api/data 失败: %s", esp_err_to_name(err));
    }

    err = httpd_register_uri_handler(server, &clear_api);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "注册 /api/clear 失败: %s", esp_err_to_name(err));
    }

    append_data("[System] ESP32 串口助手已启动\n");
    ESP_LOGI(TAG, "HTTP 服务配置完成");
    return ESP_OK;
}