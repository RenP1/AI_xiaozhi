#include "protocol.h"
#include "esp_websocket_client.h"
#include "object.h"
#include "bsp_board.h"
#include "esp_crt_bundle.h"
#include "bsp_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "cJSON.h"

#define TAG "Protocol"

#define PROTOCOL_CONNECT_BIT BIT0
#define PROTOCOL_HELLO_BIT BIT1

#define protocol_send_text(self, fmtstr, ...)                                  \
    do {                                                                       \
        if (!esp_websocket_client_is_connected(self->wsclient)) {              \
            ESP_LOGE(TAG, "Websocket client is not connected");                \
            return;                                                            \
        }                                                                      \
        char *_text = NULL;                                                    \
        asprintf(&_text, fmtstr, ##__VA_ARGS__);                               \
        ESP_LOGD(TAG, "Sending: %s", _text);                                   \
        esp_websocket_client_send_text(self->wsclient, _text, strlen(_text),   \
                                       pdMS_TO_TICKS(5000));                   \
        free(_text);                                                           \
    } while (0)

struct protocol {
    esp_websocket_client_handle_t wsclient;
    EventGroupHandle_t event_group;
    char *session_id;

    protocol_event_handler_t event_handler;
    void *event_handler_arg;
};

static void protocol_hello_handler(protocol_t *self, cJSON *root) {
    // 解析session_id
    free(self->session_id);
    self->session_id = NULL;

    cJSON *session_id = cJSON_GetObjectItem(root, "session_id");
    if (!cJSON_IsString(session_id)) {
        ESP_LOGE(TAG, "session_id is not a string");
        return;
    }

    self->session_id = strdup(session_id->valuestring);
    xEventGroupSetBits(self->event_group, PROTOCOL_HELLO_BIT);
    self->event_handler(self->event_handler_arg, PROTOCOL_EVENT_HELLO, NULL);
}
static void protocol_stt_handler(protocol_t *self, cJSON *root) {
    // 获取stt的text
    cJSON *text = cJSON_GetObjectItem(root, "text");
    if (!cJSON_IsString(text)) {
        ESP_LOGE(TAG, "text is not a string");
        return;
    }
    self->event_handler(self->event_handler_arg, PROTOCOL_EVENT_STT,
                        text->valuestring);
}
static void protocol_llm_handler(protocol_t *self, cJSON *root) {
    // 获取emotion字符串
    cJSON *emotion = cJSON_GetObjectItem(root, "emotion");
    if (!cJSON_IsString(emotion)) {
        ESP_LOGE(TAG, "emotion is not a string");
        return;
    }
    self->event_handler(self->event_handler_arg, PROTOCOL_EVENT_LLM,
                        emotion->valuestring);
}
static void protocol_tts_handler(protocol_t *self, cJSON *root) {
    // 首先获取state字符串
    cJSON *state = cJSON_GetObjectItem(root, "state");
    if (!cJSON_IsString(state)) {
        ESP_LOGE(TAG, "state is not a string");
        return;
    }

    // 根据state字符串分流
    if (strcmp(state->valuestring, "start") == 0) {
        self->event_handler(self->event_handler_arg, PROTOCOL_EVENT_TTS_START,
                            NULL);
    } else if (strcmp(state->valuestring, "stop") == 0) {
        self->event_handler(self->event_handler_arg, PROTOCOL_EVENT_TTS_STOP,
                            NULL);
    } else if (strcmp(state->valuestring, "sentence_start") == 0) {
        // 获取text字符串
        cJSON *text = cJSON_GetObjectItem(root, "text");
        if (!cJSON_IsString(text)) {
            ESP_LOGE(TAG, "text is not a string");
            return;
        }
        self->event_handler(self->event_handler_arg,
                            PROTOCOL_EVENT_TTS_SENTENCE, text->valuestring);
    }
}

static void protocol_iot_handler(protocol_t *self, cJSON *root) {
    cJSON *commands = cJSON_GetObjectItem(root, "commands");
    if (!commands) {
        ESP_LOGE(TAG, "commands not found");
        return;
    }
    self->event_handler(self->event_handler_arg, PROTOCOL_EVENT_IOT, commands);
}

static void protocol_event_handler(void *event_handler_arg,
                                   esp_event_base_t event_base,
                                   int32_t event_id, void *event_data) {
    protocol_t *self = (protocol_t *)event_handler_arg;
    esp_websocket_event_data_t data = *(esp_websocket_event_data_t *)event_data;
    switch (event_id) {
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_ERROR");
        break;
    case WEBSOCKET_EVENT_CONNECTED:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_CONNECTED");
        xEventGroupSetBits(self->event_group, PROTOCOL_CONNECT_BIT);
        if (self->event_handler != NULL) {
            self->event_handler(self->event_handler_arg,
                                PROTOCOL_EVENT_CONNECTED, NULL);
        }
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_DISCONNECTED");
        break;
    case WEBSOCKET_EVENT_DATA:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_DATA");
        if (!self->event_handler) {
            break;
        }
        // 收到数据，需要处理
        if (data.op_code == 0x01) {
            // 文本数据
            ESP_LOGD(TAG, "Received Text: %.*s", data.data_len, data.data_ptr);

            // 解析JSON数据
            cJSON *root = cJSON_ParseWithLength(data.data_ptr, data.data_len);
            if (root == NULL) {
                ESP_LOGE(TAG, "Error parsing JSON");
                break;
            }

            // 获取type
            cJSON *type = cJSON_GetObjectItem(root, "type");
            if (!cJSON_IsString(type)) {
                ESP_LOGE(TAG, "response type is not string");
                cJSON_Delete(root);
                break;
            }

            // 根据type分流处理
            if (strcmp(type->valuestring, "hello") == 0) {
                // 处理hello信息
                protocol_hello_handler(self, root);
            } else if (strcmp(type->valuestring, "llm") == 0) {
                // 处理llm信息
                protocol_llm_handler(self, root);
            } else if (strcmp(type->valuestring, "stt") == 0) {
                // 处理stt消息
                protocol_stt_handler(self, root);
            } else if (strcmp(type->valuestring, "tts") == 0) {
                // 处理tts消息
                protocol_tts_handler(self, root);
            } else if (strcmp(type->valuestring, "iot") == 0) {
                // 处理iot消息
                protocol_iot_handler(self, root);
            }

            cJSON_Delete(root);
        } else if (data.op_code == 0x02) {
            // 二进制数据, 为语音数据
            protocol_data_t audio_data = {
                .data = data.data_ptr,
                .size = data.data_len,
            };
            self->event_handler(self->event_handler_arg,
                                PROTOCOL_EVENT_TTS_AUDIO, &audio_data);
        }

        break;
    case WEBSOCKET_EVENT_CLOSED:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_CLOSED");
        break;
    case WEBSOCKET_EVENT_BEFORE_CONNECT:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_BEFORE_CONNECT");
        break;
    case WEBSOCKET_EVENT_BEGIN:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_BEGIN");
        break;
    case WEBSOCKET_EVENT_FINISH:
        ESP_LOGD(TAG, "WEBSOCKET_EVENT_FINISH");
        free(self->session_id);
        self->session_id = NULL;
        if (self->event_handler) {
            self->event_handler(self->event_handler_arg,
                                PROTOCOL_EVENT_DISCONNECTED, NULL);
        }
        break;
    default:
        break;
    }
}

protocol_t *protocol_create(char *url, char *token) {
    esp_log_level_set(TAG, ESP_LOG_DEBUG);
    protocol_t *self = object_new(sizeof(protocol_t));

    // 创建event_group
    self->event_group = xEventGroupCreate();

    // 自定义Headers
    bsp_board_t *board = bsp_board_get_instance();
    char *headers = NULL;
    asprintf(&headers,
             "Device-Id: %s\r\n"
             "Client-Id: %s\r\n"
             "Authorization: Bearer %s\r\n"
             "Protocol-Version: 1\r\n",
             board->mac_addr, board->uuid, token);

    // 创建websocket客户端
    esp_websocket_client_config_t config = {
        .uri = url,
        .headers = headers,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .skip_cert_common_name_check = true,
        .network_timeout_ms = 5000,
        .reconnect_timeout_ms = 5000,
    };

    self->wsclient = esp_websocket_client_init(&config);
    esp_websocket_register_events(self->wsclient, ESP_EVENT_ANY_ID,
                                  protocol_event_handler, self);

    free(headers);
    return self;
}

void protocol_destroy(protocol_t *self) {
    protocol_disconnect(self);

    free(self->session_id);
    esp_websocket_client_destroy(self->wsclient);
    vEventGroupDelete(self->event_group);
    free(self);
}

void protocol_connect(protocol_t *self) {
    if (esp_websocket_client_is_connected(self->wsclient)) {
        return;
    }
    ESP_ERROR_CHECK(esp_websocket_client_start(self->wsclient));

    // 等待服务器连接成功
    xEventGroupWaitBits(self->event_group, PROTOCOL_CONNECT_BIT, true, false,
                        portMAX_DELAY);
}

void protocol_disconnect(protocol_t *self) {
    if (!esp_websocket_client_is_connected(self->wsclient)) {
        return;
    }
    ESP_ERROR_CHECK(esp_websocket_client_stop(self->wsclient));
}

bool protocol_is_connected(protocol_t *self) {
    return esp_websocket_client_is_connected(self->wsclient);
}

void protocol_send_hello(protocol_t *self) {
    protocol_send_text(
        self,
        "{\"audio_params\": {\"channels\": 1, \"format\": \"opus\", "
        "\"frame_duration\": 60, \"sample_rate\": %d}, \"transport\": "
        "\"websocket\", \"type\": \"hello\", \"version\": 1}",
        I2S_SAMPLE_RATE);

    // 等待直到收到服务器hello的回复，获取session_id
    xEventGroupWaitBits(self->event_group, PROTOCOL_HELLO_BIT, true, false,
                        portMAX_DELAY);
}

void protocol_send_wake_word(protocol_t *self, char *wake_word) {
    protocol_send_text(self,
                       "{\"session_id\": \"%s\", \"state\": \"detect\", "
                       "\"text\": \"%s\", \"type\": \"listen\"}",
                       self->session_id, wake_word);
}

void protocol_send_start_listening(protocol_t *self,
                                   protocol_listening_type_t type) {
    static const char *listening_type_str[] = {"auto", "manual"};
    protocol_send_text(self,
                       "{\"mode\": \"%s\", \"session_id\": \"%s\", \"state\": "
                       "\"start\", \"type\": \"listen\"}",
                       listening_type_str[type], self->session_id);
}

void protocol_send_stop_listening(protocol_t *self) {
    protocol_send_text(
        self,
        "{\"session_id\": \"%s\", \"state\": \"stop\", \"type\": \"listen\"}",
        self->session_id);
}

void protocol_send_audio(protocol_t *self, protocol_data_t *data) {
    if (!esp_websocket_client_is_connected(self->wsclient)) {
        ESP_LOGE(TAG, "Websocket client is not connected");
        return;
    }

    esp_websocket_client_send_bin(self->wsclient, (const char *)data->data,
                                  data->size, pdMS_TO_TICKS(5000));
}

void protocol_send_abort_speaking(protocol_t *self,
                                  protocol_abort_reason_t reason) {
    static const char *protocol_abort_reason_str[] = {
        "none",
        "wake_word_detected",
    };
    protocol_send_text(
        self,
        "{\"reason\": \"%s\", \"session_id\": \"%s\", \"type\": \"abort\"}",
        protocol_abort_reason_str[reason], self->session_id);
}

void protocol_register_event_handler(protocol_t *self,
                                     protocol_event_handler_t handler,
                                     void *arg) {
    self->event_handler = handler;
    self->event_handler_arg = arg;
}

void protocol_send_descriptor_json(protocol_t *self, cJSON *descriptors) {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddItemToObject(root, "descriptors", descriptors);
    cJSON_AddStringToObject(root, "session_id", self->session_id);
    cJSON_AddStringToObject(root, "type", "iot");
    cJSON_AddBoolToObject(root, "update", true);

    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    protocol_send_text(self, text);
    free(text);
}

void protocol_send_state_json(protocol_t *self, cJSON *states) {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddItemToObject(root, "states", states);
    cJSON_AddStringToObject(root, "session_id", self->session_id);
    cJSON_AddStringToObject(root, "type", "iot");
    cJSON_AddBoolToObject(root, "update", true);

    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    protocol_send_text(self, text);
    free(text);
}
