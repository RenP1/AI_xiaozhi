#include "application.h"
#include "bsp_board.h"
#include "esp_log.h"
#include "ota.h"
#include "audio_processor.h"
#include "protocol.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "visual.h"
#include "speaker_thing.h"
#include <string.h>

#define TAG "Application"
#define UPLOAD_TASK_STACK_SIZE 4096
#define UPLOAD_TASK_PRIORITY 5
#define UPLOAD_TASK_CORE_ID 0

static const char *state_str[] = {
    "启动中", "激活中", "就绪", "连接中", "监听中", "讲话中",
};

typedef enum {
    APPLICATION_STATE_STARTING,
    APPLICATION_STATE_ACTIVATING,
    APPLICATION_STATE_IDLE,
    APPLICATION_STATE_CONNECTING,
    APPLICATION_STATE_LISTENING,
    APPLICATION_STATE_SPEAKING,
} application_state_t;

typedef struct {
    application_state_t state;
    ota_t *ota;

    thing_list_t *thing_list;

    // 显示句柄
    visual_t *visual;

    // 音频模块句柄
    audio_processor_t *processor;

    // 协议模块句柄
    protocol_t *protocol;

    // 运行标记
    bool is_running;
} application_t;

static application_t s_app;

static void application_set_state(application_state_t state) {
    if (s_app.state == state) {
        return;
    }
    ESP_LOGD(TAG, "Appilication state: %s -> %s", state_str[s_app.state],
             state_str[state]);
    s_app.state = state;
    visual_set_state(s_app.visual, state_str[state]);
}

static void application_check_ota(void) {
    while (1) {
        // 发送OTA请求
        ota_send_request(s_app.ota);

        char *activation_code = ota_get_activation_code(s_app.ota);

        if (activation_code == NULL) {
            // 已激活
            application_set_state(APPLICATION_STATE_STARTING);
            return;
        }

        // 激活逻辑
        application_set_state(APPLICATION_STATE_ACTIVATING);
        // 显示激活码
        visual_show_notification(s_app.visual, "激活码", activation_code, 6000);
        ESP_LOGI(TAG, "Activation code: [%s]", activation_code);
        // 等待一段时间
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

// 处理音频模块事件回调
static void application_audio_handler(void *event_handler_arg,
                                      esp_event_base_t event_base,
                                      int32_t event_id, void *event_data) {
    switch (event_id) {
    case AUDIO_SR_EVENT_WAKEUP:
        // 唤醒caozuo
        if (s_app.state == APPLICATION_STATE_IDLE) {
            // 切换APP状态
            application_set_state(APPLICATION_STATE_CONNECTING);
            // 从空闲态唤醒，连接服务器
            protocol_connect(s_app.protocol);
            // 连接成功以后，发送HELLO
            protocol_send_hello(s_app.protocol);
        }
        if (s_app.state == APPLICATION_STATE_SPEAKING) {
            // 从讲话态唤醒，停止讲话
            protocol_send_abort_speaking(s_app.protocol,
                                         ABORT_REASON_WAKE_WORD_DETECTED);
        }
        // 发送iot信息
        protocol_send_descriptor_json(
            s_app.protocol, thing_list_get_descriptor_json(s_app.thing_list));
        protocol_send_state_json(s_app.protocol,
                                 thing_list_get_state_json(s_app.thing_list));
        protocol_send_wake_word(s_app.protocol, "你好小智");

        // 无论是空闲唤醒还是打断讲话，成功以后都会回到空闲态，等待监听
        application_set_state(APPLICATION_STATE_IDLE);
        break;
    case AUDIO_SR_EVENT_VAD_SPEECH:
        if (s_app.state == APPLICATION_STATE_IDLE) {
            // 从空闲态唤醒，开始讲话
            protocol_send_start_listening(s_app.protocol,
                                          LISTENING_TYPE_MANUAL);
            // 进入监听状态
            application_set_state(APPLICATION_STATE_LISTENING);
        }
        break;
    case AUDIO_SR_EVENT_VAD_SILENCE:
        if (s_app.state == APPLICATION_STATE_LISTENING) {
            // 监听结束
            protocol_send_stop_listening(s_app.protocol);

            // 从监听态回到空闲态
            application_set_state(APPLICATION_STATE_IDLE);
        }

        break;
    default:
        break;
    }
}

static void application_protocol_handler(void *event_handler_arg,
                                         protocol_event_t event,
                                         void *event_data) {
    switch (event) {
    case PROTOCOL_EVENT_CONNECTED: // Websocket连接建立，event_data为NULL
        // 发送hello，由于已经发送，这里甚么也不用做
        break;
    case PROTOCOL_EVENT_DISCONNECTED: // Websocket连接断开，event_data为NULL
        // 对话结束，重置小智唤醒状态
        audio_processor_reset_wakeup(s_app.processor);
        application_set_state(APPLICATION_STATE_IDLE);
        break;
    case PROTOCOL_EVENT_HELLO: // 收到hello消息，event_data为NULL
        // 如果HELLO结束，需要发送唤醒词。由于已经发送，这里不需要处理
        break;
    case PROTOCOL_EVENT_STT: // 收到stt消息，event_data为char*
        // 收到服务器音频识别文本，打印出来
        ESP_LOGI(TAG, "User Speaking: %s", (char *)event_data);
        visual_set_text(s_app.visual, VISUAL_ROLE_USER, (char *)event_data);
        break;
    case PROTOCOL_EVENT_LLM: // 收到llm消息，event_data为char*
        // 获取llm消息，打印出来
        ESP_LOGI(TAG, "LLM: %s", (char *)event_data);
        visual_set_emotion(s_app.visual, (char *)event_data);
        break;
    case PROTOCOL_EVENT_TTS_START: // 开始接收对话, event_data为NULL
        // 开始说话，进入Speaking状态
        if (s_app.state == APPLICATION_STATE_IDLE) {
            application_set_state(APPLICATION_STATE_SPEAKING);
        }
        break;
    case PROTOCOL_EVENT_TTS_SENTENCE: // 收到对话文字，event_data为char*
        // 获取对话文字，打印出来
        ESP_LOGI(TAG, "AI Speaking: %s", (char *)event_data);
        visual_set_text(s_app.visual, VISUAL_ROLE_ASSISTANT,
                        (char *)event_data);
        break;
    case PROTOCOL_EVENT_TTS_STOP: // 对话结束，event_data为NULL
        // 讲话结束，由Speaking状态回到IDLE状态
        if (s_app.state == APPLICATION_STATE_SPEAKING) {
            application_set_state(APPLICATION_STATE_IDLE);
        }
        break;
    case PROTOCOL_EVENT_TTS_AUDIO: // 语音数据，event_data为protocol_data_t*
        // 如果是讲话状态，播放音频
        if (s_app.state == APPLICATION_STATE_SPEAKING) {
            protocol_data_t *data = (protocol_data_t *)event_data;
            audio_processor_write(s_app.processor, data->data, data->size);
        }
        break;
    case PROTOCOL_EVENT_IOT: // IOT事件, event_data为cJSON*
        thing_list_invoke(s_app.thing_list, (cJSON *)event_data);
        break;
    }
}

// 将音频上传到服务器的任务，只会在监听状态上传
static void application_upload_task(void *arg) {
    application_t *app = (application_t *)arg;
    uint8_t buf[240];
    while (app->is_running) {
        // 从音频处理器中读取数据
        size_t size = audio_processor_read(app->processor, buf, sizeof(buf));
        // 上传到服务器
        if (app->state == APPLICATION_STATE_LISTENING) {
            protocol_data_t data = {.data = buf, .size = size};
            protocol_send_audio(app->protocol, &data);
        }
    }
    vTaskDelete(NULL);
}

void application_run(void) {
    esp_log_level_set(TAG, ESP_LOG_DEBUG);
    s_app.state = APPLICATION_STATE_STARTING;
    // 初始化各种硬件
    bsp_board_t *board = bsp_board_get_instance();

    bsp_board_lcd_init(board);
    s_app.visual = visual_create();
    bsp_board_lcd_on(board);

    char qrcode[150] = {0};
    bsp_board_wifi_init(board, qrcode, sizeof(qrcode));
    if (strlen(qrcode) > 0) {
        ESP_LOGI(TAG, "QRCode: %s", qrcode);
        visual_show_qrcode(s_app.visual, "请扫描二维码配网", qrcode);
    }

    bsp_board_codec_init(board);

    bool ret = bsp_board_check_status(board,
                                      BOARD_STATUS_CODEC_READY |
                                          BOARD_STATUS_LCD_READY |
                                          BOARD_STATUS_WIFI_READY,
                                      portMAX_DELAY);
    visual_show_qrcode(s_app.visual, NULL, NULL);

    bsp_board_codec_open(board);

    ESP_LOGI(TAG, "All board components ready, result: %d", ret);
    // thing_list初始化
    s_app.thing_list = mylist_create();
    mylist_add(s_app.thing_list, speaker_thing_create());

    // OTA检查
    s_app.ota = ota_create();

    // 发送OTA请求，并检查激活状态
    application_check_ota();

    char *ws_url = ota_get_ws_url(s_app.ota);
    char *ws_token = ota_get_ws_token(s_app.ota);

    if (ws_url == NULL) {
        ws_url = "wss://api.tenclass.net/xiaozhi/v1/";
    }
    if (ws_token == NULL) {
        ws_token = "test_token";
    }

    // 初始化音频处理模块
    s_app.processor = audio_processor_create();
    audio_processor_register_event_handler(s_app.processor,
                                           application_audio_handler, NULL);

    // 初始化协议模块
    s_app.protocol = protocol_create(ws_url, ws_token);
    protocol_register_event_handler(s_app.protocol,
                                    application_protocol_handler, NULL);

    // 释放OTA
    ota_destroy(s_app.ota);

    // 初始化一个将音频上传到服务器的任务
    s_app.is_running = true;
    xTaskCreatePinnedToCoreWithCaps(
        application_upload_task, "upload_task", UPLOAD_TASK_STACK_SIZE, &s_app,
        UPLOAD_TASK_PRIORITY, NULL, UPLOAD_TASK_CORE_ID, MALLOC_CAP_SPIRAM);

    // 启动所有模块
    audio_processor_start(s_app.processor);

    // 进入空闲状态
    application_set_state(APPLICATION_STATE_IDLE);
}