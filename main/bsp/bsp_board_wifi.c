#include "bsp_board.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_ble.h"
#include "esp_random.h"
#include "esp_system.h"

#define TAG "[BSP] WiFi"

static int s_retry_num = 0;

static void board_nvs_get_uuid(bsp_board_t *board) {
    // 首先尝试从nvs读取UUID
    nvs_handle_t nvs_handle = 0;
    ESP_ERROR_CHECK(nvs_open("settings", NVS_READWRITE, &nvs_handle));

    size_t uuid_str_len = sizeof(board->uuid);
    esp_err_t ret =
        nvs_get_str(nvs_handle, "uuid_str", board->uuid, &uuid_str_len);

    if (ret == ESP_ERR_NVS_NOT_FOUND) {
        // 读取失败，随机生成UUID，并保存到nvs
        uint8_t uuid[16];
        esp_fill_random(uuid, 16);

        uuid[6] = (uuid[6] & 0x0F) | 0x40; // version 4
        uuid[8] = (uuid[8] & 0x3F) | 0x80; // variant RFC 4122

        snprintf(board->uuid, sizeof(board->uuid),
                 "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x"
                 "%02x%02x",
                 uuid[0], uuid[1], uuid[2], uuid[3], uuid[4], uuid[5], uuid[6],
                 uuid[7], uuid[8], uuid[9], uuid[10], uuid[11], uuid[12],
                 uuid[13], uuid[14], uuid[15]);

        ESP_ERROR_CHECK(nvs_set_str(nvs_handle, "uuid_str", board->uuid));
        ESP_ERROR_CHECK(nvs_commit(nvs_handle));
        ret = ESP_OK;
    }

    ESP_ERROR_CHECK(ret);
    nvs_close(nvs_handle);
}

static void board_nvs_init(bsp_board_t *board) {
    // 初始化NVS_FLASH
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 获取uuid
    board_nvs_get_uuid(board);
}

static void bsp_wifi_event_handler(void *arg, esp_event_base_t event_base,
                                   int32_t event_id, void *event_data) {
    bsp_board_t *board = (bsp_board_t *)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT &&
               event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry_num < 10) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "retry to connect to the AP");
        } else {
            ESP_LOGI(TAG, "connect to the AP fail");
            bsp_board_wifi_reset_provisioning(board);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        s_retry_num = 0;
        xEventGroupSetBits(board->board_status, BOARD_STATUS_WIFI_READY);
    } else if (event_base == WIFI_PROV_EVENT && event_id == WIFI_PROV_END) {
        wifi_prov_mgr_deinit();
    }
}

void bsp_board_wifi_init(bsp_board_t *board, char *qrcode, size_t qrcode_len) {

    board_nvs_init(board);

    // 创建TCP/IP任务
    ESP_ERROR_CHECK(esp_netif_init());

    // 创建默认事件循环
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // 初始化WiFi任务
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    // 获取mac地址
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    snprintf(board->mac_addr, sizeof(board->mac_addr),
             "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);

    // 向事件循环注册事件回调
    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &bsp_wifi_event_handler, board,
        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &bsp_wifi_event_handler, board,
        &instance_got_ip));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_PROV_EVENT, WIFI_PROV_END, &bsp_wifi_event_handler, board,
        &instance_got_ip));

    // 配置WiFi
    // 初始化配网Manager
    wifi_prov_mgr_config_t config = {
        .scheme = wifi_prov_scheme_ble,
        .scheme_event_handler = WIFI_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BTDM};

    ESP_ERROR_CHECK(wifi_prov_mgr_init(config));

    // 检查配网状态
    bool provisioned = false;
    ESP_ERROR_CHECK(wifi_prov_mgr_is_provisioned(&provisioned));
    // ESP_ERROR_CHECK(wifi_prov_mgr_reset_provisioning());

    if (!provisioned) {
        // 开始配网
        char service_name[16] = {0};
        // 生成设备独立的service_name
        snprintf(service_name, sizeof(service_name), "DOORBELL_%02X%02X%02X",
                 mac[3], mac[4], mac[5]);

        wifi_prov_security_t security = WIFI_PROV_SECURITY_1;
        const char *pop = "abcd1234";

        ESP_ERROR_CHECK(wifi_prov_mgr_start_provisioning(security, pop,
                                                         service_name, NULL));

        // 打印二维码
        snprintf(qrcode, qrcode_len,
                 "{\"ver\":\"v1\",\"name\":\"%s\""
                 ",\"pop\":\"%s\",\"transport\":\"ble\"}",
                 service_name, pop);
        ESP_LOGI(TAG,
                 "Copy paste the below URL in a "
                 "browser.\nhttps://espressif.github.io/esp-jumpstart/"
                 "qrcode.html?data=%s",
                 qrcode);
    } else {
        wifi_prov_mgr_deinit();
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        // 启动WiFi
        ESP_ERROR_CHECK(esp_wifi_start());
    }
    ESP_LOGI(TAG, "wifi_init_sta finished.");
}

void bsp_board_wifi_reset_provisioning(bsp_board_t *board) {
    wifi_prov_mgr_reset_provisioning();
    esp_restart();
}

int bsp_board_wifi_get_rssi(bsp_board_t *board) {

    int rssi = 0;
    if (esp_wifi_sta_get_rssi(&rssi) != ESP_OK) {
        return 0;
    }
    return rssi;
}

int bsp_battery_get_soc(bsp_board_t *board) { return 100; }
