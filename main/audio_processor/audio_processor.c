#include "audio_processor.h"
#include "audio_encoder.h"
#include "audio_decoder.h"
#include "object.h"
#include "bsp_board.h"

#define AUDIO_PROCESSOR_PLAY_TASK_STACK_SIZE 4096
#define AUDIO_PROCESSOR_PLAY_TASK_PRIORITY 5
#define AUDIO_PROCESSOR_PLAY_TASK_CORE_ID 1

struct audio_processor {
    audio_sr_t *sr;
    audio_encoder_t *encoder;
    audio_decoder_t *decoder;

    // 唤醒缓存
    RingbufHandle_t enc_input_buf;
    RingbufHandle_t enc_output_buf;
    RingbufHandle_t dec_input_buf;
    RingbufHandle_t dec_output_buf;

    // 运行标志
    bool is_running;
};

// 将decoder_output缓存的数据播放到扬声器
static void audio_processor_play_task(void *arg) {
    audio_processor_t *self = (audio_processor_t *)arg;

    // 获取开发板单例
    bsp_board_t *board = bsp_board_get_instance();

    while (self->is_running) {
        // 从解码器输出中读取数据
        size_t size_read = 0;
        void *buf_read = xRingbufferReceive(self->dec_output_buf, &size_read,
                                            pdMS_TO_TICKS(100));
        if (buf_read == NULL) {
            // 没有读到数据，进入下一个循环
            continue;
        }

        // 读到数据，写到扬声器
        esp_codec_dev_write(board->codec_dev, buf_read, size_read);

        // 释放缓存
        vRingbufferReturnItem(self->dec_output_buf, buf_read);
    }

    vTaskDelete(NULL);
}

audio_processor_t *audio_processor_create(void) {
    audio_processor_t *self =
        (audio_processor_t *)object_new(sizeof(audio_processor_t));

    // 初始化语音识别模块句柄
    self->sr = audio_sr_create();
    // 编解码器句柄
    self->encoder = audio_encoder_create();
    self->decoder = audio_decoder_create();

    // 环形缓存句柄
    self->enc_input_buf = xRingbufferCreateWithCaps(
        16 * 1024, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
    self->enc_output_buf = xRingbufferCreateWithCaps(
        2 * 1024, RINGBUF_TYPE_NOSPLIT, MALLOC_CAP_SPIRAM);
    self->dec_input_buf = xRingbufferCreateWithCaps(
        2 * 1024, RINGBUF_TYPE_NOSPLIT, MALLOC_CAP_SPIRAM);
    self->dec_output_buf = xRingbufferCreateWithCaps(
        16 * 1024, RINGBUF_TYPE_NOSPLIT, MALLOC_CAP_SPIRAM);

    // 使用唤醒缓存将各个模块连接
    audio_sr_set_ringbuf(self->sr, self->enc_input_buf);
    audio_encoder_set_ringbuf(self->encoder, self->enc_input_buf,
                              self->enc_output_buf);
    audio_decoder_set_ringbuf(self->decoder, self->dec_input_buf,
                              self->dec_output_buf);
    return self;
}

void audio_processor_destroy(audio_processor_t *self) {
    if (self->is_running) {
        audio_processor_stop(self);
    }

    vTaskDelay(pdMS_TO_TICKS(100));

    vRingbufferDelete(self->enc_input_buf);
    vRingbufferDelete(self->enc_output_buf);
    vRingbufferDelete(self->dec_input_buf);
    vRingbufferDelete(self->dec_output_buf);

    audio_encoder_destroy(self->encoder);
    audio_decoder_destroy(self->decoder);
    audio_sr_destroy(self->sr);

    free(self);
}

size_t audio_processor_read(audio_processor_t *processor, void *data,
                            size_t size) {

    // 读取数据应从音频编码器输出缓冲区中
    size_t size_read = 0;
    void *buf_read = xRingbufferReceive(processor->enc_output_buf, &size_read,
                                        portMAX_DELAY);
    assert(size >= size_read);
    memcpy(data, buf_read, size_read);
    vRingbufferReturnItem(processor->enc_output_buf, buf_read);
    return size_read;
}

void audio_processor_write(audio_processor_t *processor, const void *data,
                           size_t size) {
    // 写入数据应写到码解码器的输入缓冲区
    xRingbufferSend(processor->dec_input_buf, data, size, portMAX_DELAY);
}

void audio_processor_register_event_handler(audio_processor_t *processor,
                                            esp_event_handler_t event_handler,
                                            void *event_handler_arg) {
    audio_sr_register_event_handler(processor->sr, event_handler,
                                    event_handler_arg);
}

void audio_processor_reset_wakeup(audio_processor_t *processor) {
    audio_sr_reset_wakeup(processor->sr);
}

void audio_processor_start(audio_processor_t *processor) {
    processor->is_running = true;
    // 启动输入链路
    audio_encoder_start(processor->encoder);
    audio_sr_start(processor->sr);

    // 启动输出链路
    xTaskCreatePinnedToCoreWithCaps(
        audio_processor_play_task, "play_task",
        AUDIO_PROCESSOR_PLAY_TASK_STACK_SIZE, processor,
        AUDIO_PROCESSOR_PLAY_TASK_PRIORITY, NULL,
        AUDIO_PROCESSOR_PLAY_TASK_CORE_ID, MALLOC_CAP_SPIRAM);
    audio_decoder_start(processor->decoder);
}

void audio_processor_stop(audio_processor_t *processor) {
    processor->is_running = false;
    audio_decoder_stop(processor->decoder);
    audio_encoder_stop(processor->encoder);
    audio_sr_stop(processor->sr);
}
