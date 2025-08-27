#include "audio_encoder.h"
#include "esp_audio_enc_default.h"
#include "esp_audio_enc_reg.h"
#include "esp_audio_enc.h"
#include "object.h"
#include "bsp_config.h"
#include "esp_log.h"

#define TAG "[PROCESSOR] Encoder"

#define ENCODER_TASK_STACK_SIZE 24 * 1024
#define ENCODER_TASK_PRIORITY 5
#define ENCODER_TASK_CORE_ID 1

struct audio_encoder {
    // 编码器句柄
    esp_audio_enc_handle_t encoder;

    // 输入输出缓冲区
    RingbufHandle_t input;
    RingbufHandle_t output;

    // 运行标指
    bool is_running;
};

// 编码器后台任务，负责从输入缓冲区读取数据，编码，并将结果写入输出缓冲区
static void audio_encoder_task(void *arg) {
    audio_encoder_t *encoder = (audio_encoder_t *)arg;

    int in_frame_size = 0, out_frame_size = 0;
    ESP_ERROR_CHECK(esp_audio_enc_get_frame_size(encoder->encoder, &in_frame_size, &out_frame_size));

    // 构建inframe
    esp_audio_enc_in_frame_t inframe = {
        .buffer = object_new(in_frame_size),
        .len = in_frame_size,
    };

    // 构建outframe
    esp_audio_enc_out_frame_t outframe = {
        .buffer = object_new(out_frame_size),
        .len = out_frame_size,
    };

    // 需要填满的缓冲区和需要读取的长度
    void *buf_needed = inframe.buffer;
    size_t size_needed = inframe.len;

    while (encoder->is_running) {
        // 从输入缓冲区读数据，输入缓冲区当作字节类型处理
        size_t size_read = 0;
        void *buf_read = xRingbufferReceiveUpTo(encoder->input, &size_read, pdMS_TO_TICKS(100), size_needed);
        if (!buf_read) {
            // 没读取到数据，直接进入下个循环继续读取
            ESP_LOGD(TAG, "No data read from input ringbuffer");
            continue;
        }

        // 将已经读取到的数据拷贝到inframe中
        memcpy(buf_needed, buf_read, size_read);
        vRingbufferReturnItem(encoder->input, buf_read);
        buf_needed += size_read;
        size_needed -= size_read;

        if (size_needed > 0) {
            // inframe缓冲区中数据不够，直接进入下个循环继续读取
            ESP_LOGD(TAG, "size_needed: %d", size_needed);
            continue;
        }

        // 如果循环走到这里，代表inframe的缓冲区中已经填满了所需要的数据
        // 编码
        esp_audio_enc_process(encoder->encoder, &inframe, &outframe);

        // 写入输出缓冲区
        xRingbufferSend(encoder->output, outframe.buffer, outframe.encoded_bytes, portMAX_DELAY);
        ESP_LOGD(TAG, "Written %lu bytes to ringbuffer", outframe.encoded_bytes);

        // 重新初始化buf_needed和size_needed
        buf_needed = inframe.buffer;
        size_needed = inframe.len;
    }

    free(inframe.buffer);
    free(outframe.buffer);

    vTaskDelete(NULL);
}

audio_encoder_t *audio_encoder_create(void) {
    // esp_log_level_set(TAG, ESP_LOG_DEBUG);
    audio_encoder_t *ae = (audio_encoder_t *)object_new(sizeof(audio_encoder_t));

    // 初始化编码器句柄
    // 注册opus编码器
    esp_opus_enc_register();

    // 生成配置文件
    esp_opus_enc_config_t opus_cfg = {
        .sample_rate = I2S_SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE,
        .channel = I2S_CHANNEL_NUM,
        .frame_duration = ESP_OPUS_ENC_FRAME_DURATION_60_MS,
        .application_mode = ESP_OPUS_ENC_APPLICATION_VOIP,
        .bitrate = 32000,
        .complexity = 0,
        .enable_fec = false,
        .enable_dtx = false,
        .enable_vbr = false,
    };
    esp_audio_enc_config_t enc_cfg = {
        .type = ESP_AUDIO_TYPE_OPUS,
        .cfg = &opus_cfg,
        .cfg_sz = sizeof(esp_opus_enc_config_t),
    };

    ESP_ERROR_CHECK(esp_audio_enc_open(&enc_cfg, &ae->encoder));

    return ae;
}

void audio_encoder_destroy(audio_encoder_t *encoder) {
    esp_audio_enc_close(encoder->encoder);
    esp_audio_enc_unregister(ESP_AUDIO_TYPE_OPUS);
    free(encoder);
}

void audio_encoder_set_ringbuf(audio_encoder_t *encoder, RingbufHandle_t input, RingbufHandle_t output) {
    encoder->input = input;
    encoder->output = output;
}

void audio_encoder_start(audio_encoder_t *encoder) {
    encoder->is_running = true;
    xTaskCreatePinnedToCoreWithCaps(audio_encoder_task, "encoder_task", ENCODER_TASK_STACK_SIZE, encoder,
                                    ENCODER_TASK_PRIORITY, NULL, ENCODER_TASK_CORE_ID, MALLOC_CAP_SPIRAM);
}

void audio_encoder_stop(audio_encoder_t *encoder) { encoder->is_running = false; }
