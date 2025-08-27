#include "ota.h"
#include "object.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "bsp_board.h"
#include "cJSON.h"
#include "esp_partition.h"
#include "esp_ota_ops.h"
#include "memchunk.h"

#define TAG "OTA"

struct ota {
    // memchunk指针
    memchunk_t *chunk;

    char *activation_code;
    char *ws_token;
    char *ws_url;
};

static esp_err_t ota_http_handler(esp_http_client_event_t *evt) {
    ota_t *ota = evt->user_data;
    switch (evt->event_id) {
    case HTTP_EVENT_ERROR:
        ESP_LOGD(TAG, "HTTP_EVENT_ERROR");
        break;
    case HTTP_EVENT_ON_CONNECTED:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_CONNECTED");
        break;
    case HTTP_EVENT_HEADER_SENT:
        ESP_LOGD(TAG, "HTTP_EVENT_HEADER_SENT");
        break;
    case HTTP_EVENT_ON_HEADER:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key,
                 evt->header_value);
        break;
    case HTTP_EVENT_ON_DATA:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", evt->data_len);
        // 本地做字符串拼接，将接收的数据拼接为完整的回复
        memchunk_append(ota->chunk, evt->data, evt->data_len);
        break;
    case HTTP_EVENT_ON_FINISH:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_FINISH");
        ESP_LOGD(TAG, "Rsponse: %.*s", ota->chunk->size,
                 (char *)ota->chunk->data);
        break;
    case HTTP_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "HTTP_EVENT_DISCONNECTED");
        break;
    case HTTP_EVENT_REDIRECT:
        ESP_LOGD(TAG, "HTTP_EVENT_REDIRECT");
        break;
    }
    return ESP_OK;
}

// 获取post body，请求完成后需要释放
static char *ota_get_post_body(ota_t *self) {
    cJSON *root = cJSON_CreateObject();
    // 添加application
    cJSON *application = cJSON_CreateObject();

    // 获取当前分区的sha256
    uint8_t sha256[32];
    ESP_ERROR_CHECK(
        esp_partition_get_sha256(esp_ota_get_running_partition(), sha256));

    char sha256_str[65];
    snprintf(sha256_str, 65,
             "%02x%02x%02x%02x%02x%02x%02x%02x"
             "%02x%02x%02x%02x%02x%02x%02x%02x"
             "%02x%02x%02x%02x%02x%02x%02x%02x"
             "%02x%02x%02x%02x%02x%02x%02x%02x",
             sha256[0], sha256[1], sha256[2], sha256[3], sha256[4], sha256[5],
             sha256[6], sha256[7], sha256[8], sha256[9], sha256[10], sha256[11],
             sha256[12], sha256[13], sha256[14], sha256[15], sha256[16],
             sha256[17], sha256[18], sha256[19], sha256[20], sha256[21],
             sha256[22], sha256[23], sha256[24], sha256[25], sha256[26],
             sha256[27], sha256[28], sha256[29], sha256[30], sha256[31]);

    cJSON_AddStringToObject(application, "version", "1.0.0");
    cJSON_AddStringToObject(application, "elf_sha256", sha256_str);

    cJSON_AddItemToObject(root, "application", application);

    // 添加board
    cJSON *board = cJSON_CreateObject();

    cJSON_AddStringToObject(board, "type", "doorbell");
    cJSON_AddStringToObject(board, "name", "doorbell_250324");
    cJSON_AddStringToObject(board, "ssid", "atguigu");
    cJSON_AddNumberToObject(board, "rssi", -50);

    cJSON_AddItemToObject(root, "board", board);

    char *root_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return root_str;
}

ota_t *ota_create(void) {
    esp_log_level_set(TAG, ESP_LOG_DEBUG);
    ota_t *self = object_new(sizeof(ota_t));
    self->chunk = memchunk_create();
    return self;
}

void ota_destroy(ota_t *self) {
    memchunk_destroy(self->chunk);
    free(self->activation_code);
    free(self->ws_token);
    free(self->ws_url);
    free(self);
}

void ota_send_request(ota_t *self) {
    bsp_board_t *board = bsp_board_get_instance();

    // 发起请求之前重置memchunk
    memchunk_reset(self->chunk);
    // 向服务器发送post请求
    // http请求配置
    esp_http_client_config_t config = {
        .url = OTA_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = ota_http_handler,
        .method = HTTP_METHOD_POST,
        .user_data = self,
    };

    // 创建http请求句柄
    esp_http_client_handle_t client = esp_http_client_init(&config);

    // 添加自定义Header
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Accept-Language", "zh-CN");
    esp_http_client_set_header(client, "User-Agent", "doorbell_250324/1.0.0");

    // 生成Mac地址和UUID的代码
    esp_http_client_set_header(client, "Device-Id", board->mac_addr);
    esp_http_client_set_header(client, "Client-Id", board->uuid);

    // 添加Post Body
    char *post_body = ota_get_post_body(self);
    esp_http_client_set_post_field(client, post_body, strlen(post_body));

    // 发起请求
    ESP_ERROR_CHECK(esp_http_client_perform(client));
    free(post_body);

    int status_code = esp_http_client_get_status_code(client);

    // 释放请求句柄
    esp_http_client_cleanup(client);

    if (status_code != 200) {
        ESP_LOGE(TAG, "OTA请求失败");
        return;
    }

    cJSON *root = cJSON_ParseWithLength(self->chunk->data, self->chunk->size);
    // 从响应中解析激活码
    free(self->activation_code);
    self->activation_code = NULL;
    cJSON *activation = cJSON_GetObjectItem(root, "activation");
    if (activation != NULL) {
        cJSON *activation_code = cJSON_GetObjectItem(activation, "code");
        if (cJSON_IsString(activation_code)) {
            self->activation_code = strdup(activation_code->valuestring);
        }
    }

    // 从响应中解析ws_token和ws_url
    free(self->ws_token);
    self->ws_token = NULL;
    free(self->ws_url);
    self->ws_url = NULL;
    cJSON *ws = cJSON_GetObjectItem(root, "websocket");
    if (ws != NULL) {
        cJSON *ws_token = cJSON_GetObjectItem(ws, "token");
        if (cJSON_IsString(ws_token)) {
            self->ws_token = strdup(ws_token->valuestring);
        }
        cJSON *ws_url = cJSON_GetObjectItem(ws, "url");
        if (cJSON_IsString(ws_url)) {
            self->ws_url = strdup(ws_url->valuestring);
        }
    }

    cJSON_Delete(root);
}

char *ota_get_activation_code(ota_t *self) { return self->activation_code; }

char *ota_get_ws_token(ota_t *self) { return self->ws_token; }

char *ota_get_ws_url(ota_t *self) { return self->ws_url; }
