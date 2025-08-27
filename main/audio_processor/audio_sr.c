#include "audio_sr.h"
#include "object.h"
#include "esp_afe_sr_models.h"
#include "bsp_board.h"
#include "esp_log.h"

#define TAG "[PROCESSOR] SR"

#define FEED_TASK_STACK_SIZE 8 * 1024
#define FEED_TASK_PRIORITY 5
#define FEED_TASK_CORE_ID 0

#define FETCH_TASK_STACK_SIZE 4096
#define FETCH_TASK_PRIORITY 5
#define FETCH_TASK_CORE_ID 0

ESP_EVENT_DEFINE_BASE(AUDIO_SR_EVENT);

struct audio_sr {
    // 语音识别相关句柄
    esp_afe_sr_iface_t *afe_handle;
    esp_afe_sr_data_t *afe_data;

    // 输出缓存
    RingbufHandle_t output;

    // 事件循环句柄
    esp_event_loop_handle_t event_loop;

    // 记录最近一次vad状态
    vad_state_t last_vad_state;

    // 运行标记
    bool is_running;
};

// 将扬声器的数据不停喂给模型
static void audio_sr_feed_task(void *arg) {
    audio_sr_t *self = (audio_sr_t *)arg;

    // 获取开发板单例
    bsp_board_t *board = bsp_board_get_instance();

    // 获取单词需要喂给模型的数据大小，单位为
    // 采样数/声道，之后我们需要转换成字节大小
    int feed_chunksize = self->afe_handle->get_feed_chunksize(self->afe_data);

    // 获取需要喂给模型的声道数量
    int feed_nch = self->afe_handle->get_feed_channel_num(self->afe_data);

    // 计算需要喂给模型的数据大小
    size_t feed_size = feed_chunksize * feed_nch * sizeof(int16_t);

    // 申请数据缓存区
    int16_t *feed_buff = (int16_t *)object_new(feed_size);

    while (self->is_running) {
        // 获取mic数据
        esp_codec_dev_read(board->codec_dev, feed_buff, feed_size);

        // 喂给模型
        self->afe_handle->feed(self->afe_data, feed_buff);
    }

    free(feed_buff);

    vTaskDelete(NULL);
}

// 获取模型的处理结果
static void audio_sr_fetch_task(void *arg) {
    audio_sr_t *self = (audio_sr_t *)arg;

    // 和feed类似，计算一次fetch的数据大小
    int fetch_chunksize = self->afe_handle->get_fetch_chunksize(self->afe_data);
    int fetch_nch = self->afe_handle->get_fetch_channel_num(self->afe_data);

    size_t fetch_size = fetch_chunksize * fetch_nch * sizeof(int16_t);
    ESP_LOGI(TAG, "fetch size: %u", fetch_size);

    while (self->is_running) {
        // 获取模型处理结果
        afe_fetch_result_t *result = self->afe_handle->fetch(self->afe_data);

        // 检查唤醒状态
        if (result->wakeup_state == WAKENET_DETECTED) {
            // 打开vad
            self->afe_handle->enable_vad(self->afe_data);

            // 发送唤醒事件
            esp_event_post_to(self->event_loop, AUDIO_SR_EVENT,
                              AUDIO_SR_EVENT_WAKEUP, NULL, 0, 0);
        }

        // 检测vad状态的变化
        if (result->vad_state != self->last_vad_state) {
            // 记录最近的vad状态
            self->last_vad_state = result->vad_state;
            // 发送vad事件
            esp_event_post_to(self->event_loop, AUDIO_SR_EVENT,
                              self->last_vad_state == VAD_SPEECH
                                  ? AUDIO_SR_EVENT_VAD_SPEECH
                                  : AUDIO_SR_EVENT_VAD_SILENCE,
                              NULL, 0, 0);
        }

        // 如果是有人说话的状态，将录音写入输出缓存
        if (self->last_vad_state == VAD_SPEECH) {
            if (result->vad_cache_size > 0) {
                xRingbufferSend(self->output, result->vad_cache,
                                result->vad_cache_size, 0);
            }

            xRingbufferSend(self->output, result->data, result->data_size, 0);
        }
    }

    vTaskDelete(NULL);
}

audio_sr_t *audio_sr_create(void) {
    audio_sr_t *self = (audio_sr_t *)object_new(sizeof(audio_sr_t));

    // 创建语音识别实例
    srmodel_list_t *models = esp_srmodel_init("model");
    afe_config_t *afe_config =
        afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_HIGH_PERF);

    // 如果有需要，可以更改默认配置
    afe_config->agc_init = true;
    afe_config->agc_mode = AFE_AGC_MODE_WAKENET;
    afe_config->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;

    // 使用默认配置创建实例
    // 获取句柄
    self->afe_handle = esp_afe_handle_from_config(afe_config);
    // 创建实例
    self->afe_data = self->afe_handle->create_from_config(afe_config);

    // 默认情况下vad关闭
    self->afe_handle->disable_vad(self->afe_data);
    self->last_vad_state = VAD_SILENCE;

    free(afe_config);

    // 创建事件循环
    esp_event_loop_args_t event_loop_config = {
        .queue_size = 10,
        .task_name = "sr_event_task",
        .task_priority = 5,
        .task_stack_size = 6144,
        .task_core_id = 1,
    };
    ESP_ERROR_CHECK(
        esp_event_loop_create(&event_loop_config, &self->event_loop));
    return self;
}

void audio_sr_destroy(audio_sr_t *self) {
    self->afe_handle->destroy(self->afe_data);
    esp_event_loop_delete(self->event_loop);
    free(self);
}

void audio_sr_set_ringbuf(audio_sr_t *self, RingbufHandle_t output) {
    self->output = output;
}

void audio_sr_register_event_handler(audio_sr_t *self,
                                     esp_event_handler_t event_handler,
                                     void *event_handler_arg) {
    ESP_ERROR_CHECK(esp_event_handler_instance_register_with(
        self->event_loop, AUDIO_SR_EVENT, ESP_EVENT_ANY_ID, event_handler,
        event_handler_arg, NULL));
}

void audio_sr_reset_wakeup(audio_sr_t *self) {
    self->afe_handle->disable_vad(self->afe_data);
    self->last_vad_state = VAD_SILENCE;
}

void audio_sr_start(audio_sr_t *self) {
    self->is_running = true;
    xTaskCreatePinnedToCoreWithCaps(
        audio_sr_feed_task, "feed_task", FEED_TASK_STACK_SIZE, self,
        FEED_TASK_PRIORITY, NULL, FEED_TASK_CORE_ID, MALLOC_CAP_SPIRAM);
    xTaskCreatePinnedToCoreWithCaps(
        audio_sr_fetch_task, "fetch_task", FETCH_TASK_STACK_SIZE, self,
        FETCH_TASK_PRIORITY, NULL, FETCH_TASK_CORE_ID, MALLOC_CAP_SPIRAM);
}

void audio_sr_stop(audio_sr_t *self) { self->is_running = false; }
