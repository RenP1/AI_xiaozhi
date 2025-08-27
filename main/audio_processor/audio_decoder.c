#include "audio_decoder.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_dec_reg.h"
#include "esp_audio_dec.h"
#include "object.h"
#include "bsp_config.h"
#include "esp_log.h"

#define TAG "[PROCESSOR] Decoder"

#define AUDIO_DECODER_TASK_STACK_SIZE 24 * 1024
#define AUDIO_DECODER_TASK_PRIORITY 5
#define AUDIO_DECODER_TASK_CORE_ID 1

struct audio_decoder {
    // 解码器句柄
    esp_audio_dec_handle_t decoder;

    // 缓冲区句柄
    RingbufHandle_t input;
    RingbufHandle_t output;

    // 运行标志
    bool is_running;
};

// 音频解码任务，从输入缓冲区中读取数据，解码，将结果写入输出缓冲区
static void audio_decoder_task(void *arg) {
    audio_decoder_t *ad = (audio_decoder_t *)arg;

    // 创建输入帧
    esp_audio_dec_in_raw_t in_frame = {0};

    // 创建输出帧
    int out_size =
        I2S_SAMPLE_RATE * I2S_BITS_PER_SAMPLE * I2S_CHANNEL_NUM / 8 / 1000 * 60;
    esp_audio_dec_out_frame_t out_frame = {
        .buffer = object_new(out_size),
        .len = out_size,
    };

    while (ad->is_running) {
        // 从输入缓冲区中读取数据
        in_frame.buffer = xRingbufferReceive(ad->input, (size_t *)&in_frame.len,
                                             pdMS_TO_TICKS(100));

        if (in_frame.buffer == NULL) {
            // 如果没有成功读取到数据，直接下一循环尝试读取
            ESP_LOGD(TAG, "No data received from input ringbuffer");
            continue;
        }

        // 解码
        esp_audio_dec_process(ad->decoder, &in_frame, &out_frame);

        // 释放缓冲区数据
        vRingbufferReturnItem(ad->input, in_frame.buffer);

        // 将结果写入输出缓冲区
        xRingbufferSend(ad->output, out_frame.buffer, out_frame.decoded_size,
                        portMAX_DELAY);
        ESP_LOGD(TAG, "write %lu bytes to output ringbuffer",
                 out_frame.decoded_size);
    }

    free(out_frame.buffer);
    vTaskDelete(NULL);
}

audio_decoder_t *audio_decoder_create(void) {
    // esp_log_level_set(TAG, ESP_LOG_DEBUG);
    audio_decoder_t *ad =
        (audio_decoder_t *)object_new(sizeof(audio_decoder_t));

    // 创建解码器句柄
    // 注册opus解码器
    esp_opus_dec_register();

    // 生成配置文件
    esp_opus_dec_cfg_t opus_cfg = {
        .sample_rate = I2S_SAMPLE_RATE,
        .channel = I2S_CHANNEL_NUM,
        .frame_duration = ESP_OPUS_DEC_FRAME_DURATION_60_MS,
        .self_delimited = false,
    };
    esp_audio_dec_cfg_t dec_cfg = {
        .type = ESP_AUDIO_TYPE_OPUS,
        .cfg = &opus_cfg,
        .cfg_sz = sizeof(esp_opus_dec_cfg_t),
    };

    // 打开句柄
    ESP_ERROR_CHECK(esp_audio_dec_open(&dec_cfg, &ad->decoder));

    return ad;
}

void audio_decoder_destroy(audio_decoder_t *self) {
    esp_audio_dec_close(self->decoder);
    esp_audio_dec_unregister(ESP_AUDIO_TYPE_OPUS);
    free(self);
}

void audio_decoder_set_ringbuf(audio_decoder_t *decoder, RingbufHandle_t input,
                               RingbufHandle_t output) {
    decoder->input = input;
    decoder->output = output;
}

void audio_decoder_start(audio_decoder_t *decoder) {
    decoder->is_running = true;
    xTaskCreatePinnedToCoreWithCaps(
        audio_decoder_task, "decoder_task", AUDIO_DECODER_TASK_STACK_SIZE,
        decoder, AUDIO_DECODER_TASK_PRIORITY, NULL, AUDIO_DECODER_TASK_CORE_ID,
        MALLOC_CAP_SPIRAM);
}

void audio_decoder_stop(audio_decoder_t *decoder) {
    decoder->is_running = false;
}
