#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "bootloader_random.h"
#include "camera_wifi.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "camera_wifi";

enum { AP_PASSWORD_SIZE = 25 };

static esp_err_t load_access_point_password(char password[AP_PASSWORD_SIZE])
{
    nvs_handle_t settings;
    esp_err_t err = nvs_open("edios_camera", NVS_READWRITE, &settings);
    if (err != ESP_OK) {
        return err;
    }

    size_t size = AP_PASSWORD_SIZE;
    err = nvs_get_str(settings, "ap_password", password, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        // Sample hardware entropy before enabling the Wi-Fi driver.
        uint32_t random_words[3];
        bootloader_random_enable();
        esp_fill_random(random_words, sizeof(random_words));
        bootloader_random_disable();
        snprintf(password, AP_PASSWORD_SIZE, "%08" PRIx32 "%08" PRIx32 "%08" PRIx32,
                 random_words[0], random_words[1], random_words[2]);
        err = nvs_set_str(settings, "ap_password", password);
        if (err == ESP_OK) {
            err = nvs_commit(settings);
        }
    } else if (err == ESP_OK && size != AP_PASSWORD_SIZE) {
        err = ESP_ERR_INVALID_SIZE;
    }
    nvs_close(settings);
    return err;
}

static void connect_to_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *disconnect = data;
        ESP_LOGW(TAG, "Wi-Fi disconnected (reason %u). Reconnecting.", (unsigned)disconnect->reason);
    }

    const esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start Wi-Fi connection: %s", esp_err_to_name(err));
    }
}

static void report_camera_urls(const esp_ip4_addr_t *ip)
{
    ESP_LOGI(TAG, "Camera IPv4: " IPSTR, IP2STR(ip));
    ESP_LOGI(TAG, "Snapshot: http://" IPSTR "/capture", IP2STR(ip));
    ESP_LOGI(TAG, "Stream: http://" IPSTR ":81/stream", IP2STR(ip));
}

static void report_station_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const ip_event_got_ip_t *event = data;
    report_camera_urls(&event->ip_info.ip);
}

static esp_err_t start_station(const char *ssid, const char *password)
{
    wifi_config_t config = {
        .sta = {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    const size_t ssid_len = strlen(ssid);
    const size_t password_len = strlen(password);
    if (ssid_len == 0 || ssid_len > sizeof(config.sta.ssid) ||
        password_len < 8 || password_len > sizeof(config.sta.password) - 1) {
        ESP_LOGE(TAG, "Set the Wi-Fi name and WPA2/WPA3 passphrase in menuconfig > EDIOS Camera.");
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(config.sta.ssid, ssid, ssid_len);
    memcpy(config.sta.password, password, password_len);

    ESP_RETURN_ON_FALSE(esp_netif_create_default_wifi_sta(), ESP_FAIL, TAG, "No station interface");

    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_START, connect_to_wifi, NULL),
                        TAG, "Could not register Wi-Fi start handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, connect_to_wifi, NULL),
                        TAG, "Could not register Wi-Fi reconnect handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, report_station_ip, NULL),
                        TAG, "Could not register IP address handler");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "Could not select station mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &config), TAG, "Invalid Wi-Fi configuration");
    return esp_wifi_start();
}

static esp_err_t start_access_point(const char password[AP_PASSWORD_SIZE])
{
    wifi_config_t config = {
        .ap = {
            .ssid = "EDIOS-Camera",
            .channel = 1,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = 2,
        },
    };
    memcpy(config.ap.password, password, AP_PASSWORD_SIZE);

    esp_netif_t *ap = esp_netif_create_default_wifi_ap();
    ESP_RETURN_ON_FALSE(ap, ESP_FAIL, TAG, "No access-point interface");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_AP), TAG, "Could not select access-point mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &config), TAG, "Invalid access-point configuration");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "Could not start access point");

    esp_netif_ip_info_t ip_info;
    ESP_RETURN_ON_ERROR(esp_netif_get_ip_info(ap, &ip_info), TAG, "No access-point IP");
    ESP_LOGI(TAG, "Join Wi-Fi %s with password: %s",
             (const char *)config.ap.ssid, (const char *)config.ap.password);
    report_camera_urls(&ip_info.ip);
    return ESP_OK;
}

esp_err_t camera_wifi_start(void)
{
    ESP_RETURN_ON_ERROR(nvs_flash_init(), TAG, "NVS initialization failed");
    const bool direct_access = CONFIG_EDIOS_WIFI_SSID[0] == '\0';
    char ap_password[AP_PASSWORD_SIZE];
    if (direct_access) {
        ESP_RETURN_ON_ERROR(load_access_point_password(ap_password), TAG, "Could not load or save the access-point password");
    }
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "Network initialization failed");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "Event loop initialization failed");
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), TAG, "Wi-Fi initialization failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "Wi-Fi storage setup failed");

    if (direct_access) {
        return start_access_point(ap_password);
    }
    return start_station(CONFIG_EDIOS_WIFI_SSID, CONFIG_EDIOS_WIFI_PASSWORD);
}
