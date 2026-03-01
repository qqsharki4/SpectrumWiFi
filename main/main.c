#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "esp_netif.h"

static const char *TAG = "SpectrumWiFi";
#define MAX_APs 40

static esp_err_t scan_handler(httpd_req_t *req) {
    wifi_scan_config_t scan_config = {
        .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active.min = 150,
        .scan_time.active.max = 300
    };
    
    wifi_ap_record_t *ap_records = malloc(sizeof(wifi_ap_record_t) * MAX_APs);
    if (!ap_records) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    esp_wifi_scan_start(&scan_config, true);
    uint16_t number = MAX_APs;
    esp_wifi_scan_get_ap_records(&number, ap_records);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send_chunk(req, "{\"aps\":[", -1);

    for (int i = 0; i < number; i++) {
        char ap_json[256];
        int len = snprintf(ap_json, sizeof(ap_json), 
            "{\"ssid\":\"%s\",\"rssi\":%d,\"ch\":%d,\"sec\":%d}%s",
            (char *)ap_records[i].ssid, ap_records[i].rssi, ap_records[i].primary, 
            (int)ap_records[i].second, (i == number - 1) ? "" : ",");
        httpd_resp_send_chunk(req, ap_json, len);
    }

    httpd_resp_send_chunk(req, "]}", -1);
    httpd_resp_send_chunk(req, NULL, 0);

    free(ap_records);
    return ESP_OK;
}

extern const uint8_t index_html_start[] asm("_binary_index_html_start");
extern const uint8_t index_html_end[]   asm("_binary_index_html_end");

static esp_err_t root_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, (const char *)index_html_start, index_html_end - index_html_start);
    return ESP_OK;
}

static httpd_handle_t start_webserver(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;
    config.stack_size = 8192;
    httpd_handle_t server = NULL;

    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_uri_t root_uri = {.uri = "/", .method = HTTP_GET, .handler = root_handler};
        httpd_register_uri_handler(server, &root_uri);
        httpd_uri_t scan_uri = {.uri = "/scan", .method = HTTP_GET, .handler = scan_handler};
        httpd_register_uri_handler(server, &scan_uri);
    }
    return server;
}

void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();
    
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = "SpectrumWiFi",
            .ssid_len = strlen("SpectrumWiFi"),
            .channel = 1,
            .password = "",
            .max_connection = 4,
            .authmode = WIFI_AUTH_OPEN
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Wi-Fi AP started. SSID: %s", wifi_config.ap.ssid);

    start_webserver();
}
