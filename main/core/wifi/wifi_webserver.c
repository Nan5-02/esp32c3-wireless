#include "esp_http_server.h"
#include "esp_log.h"
#include "wifi_webserver.h"

static const char *TAG = "App_Webserver";

/*实例化HTTP服务器句柄*/
static httpd_handle_t server = NULL;

static const char HTML_PAGE[] =
    "<!DOCTYPE html>"
    "<html>"
    "<head>"
    "<meta charset=\"UTF-8\">"
    "<meta name=\"viewport\" "
    "content=\"width=device-width, initial-scale=1\">"
    "<title>ESP32 控制页面</title>"
    "<style>"
    "body{font-family:sans-serif;text-align:center;"
    "background:#f4f6f8;padding:30px}"
    ".card{background:white;padding:30px;border-radius:12px;"
    "max-width:500px;margin:auto}"
    "</style>"
    "</head>"
    "<body>"
    "<div class=\"card\">"
    "<h1>ESP32 网页</h1>"
    "<p>网页已通过局域网访问。</p>"
    "</div>"
    "</body>"
    "</html>";

/**
 * @brief 根路径处理函数
 *
 * @param req HTTP 请求句柄
 * @return esp_err_t ESP_OK 表示处理成功
 */
static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    ESP_LOGI(TAG, "req %s", req->uri);
    return httpd_resp_send(req, HTML_PAGE, HTTPD_RESP_USE_STRLEN);
}

esp_err_t Wifi_Webserver_Start(void)
{
    if (server != NULL)
    {
        ESP_LOGI(TAG, "Webserver already running");
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;                     // 启用 LRU 清除机制
    config.max_uri_handlers = 8;                        // 最大 URI 处理程序数量
    config.server_port = 80;                            // HTTP 服务端口
    ESP_LOGI(TAG, "配置 HTTP 服务器,启用 LRU 清除机制,最大 URI 处理程序数量: %d, 服务端口: %d", config.max_uri_handlers, config.server_port);
    
    esp_err_t err = httpd_start(&server, &config);
    ESP_LOGI(TAG, "启动 HTTP 服务");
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

    err = httpd_register_uri_handler(server, &root);
    ESP_LOGI(TAG, "注册 / 路径");
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "注册 / 路径失败: %s",
                 esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "HTTP 服务配置完成");
    return ESP_OK;
}