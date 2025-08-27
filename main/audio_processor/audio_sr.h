#ifndef AUDIO_SR_H
#define AUDIO_SR_H

#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "esp_event.h"

typedef enum {
    AUDIO_SR_EVENT_WAKEUP = 0,  // 语音唤醒事件，event_data为NULL
    AUDIO_SR_EVENT_VAD_SPEECH,  // 人声检测开始，event_data为NULL
    AUDIO_SR_EVENT_VAD_SILENCE, // 人声检测消失，event_data为NULL
} audio_sr_event_t;

typedef struct audio_sr audio_sr_t;

audio_sr_t *audio_sr_create(void);

void audio_sr_destroy(audio_sr_t *self);

void audio_sr_set_ringbuf(audio_sr_t *self, RingbufHandle_t output);

/**
 * @brief 注册事件处理函数
 *
 * @param self
 * @param event_handler 事件处理回调，需要处理的事件列表参见audio_sr_event_t
 * @param event_handler_arg 事件回调参数
 */
void audio_sr_register_event_handler(audio_sr_t *self,
                                     esp_event_handler_t event_handler,
                                     void *event_handler_arg);

void audio_sr_reset_wakeup(audio_sr_t *self);

void audio_sr_start(audio_sr_t *self);

void audio_sr_stop(audio_sr_t *self);

#endif