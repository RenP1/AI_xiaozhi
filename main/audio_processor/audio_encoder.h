#ifndef AUDIO_ENCODER_H
#define AUDIO_ENCODER_H

#include <freertos/FreeRTOS.h>
#include <freertos/ringbuf.h>

typedef struct audio_encoder audio_encoder_t;

audio_encoder_t *audio_encoder_create(void);

void audio_encoder_destroy(audio_encoder_t *encoder);

/**
 * @brief 设置编码器的输入和输出缓冲区
 * 
 * @param encoder 
 * @param input 输入缓冲区必须为字节类型
 * @param output 输出缓冲区使用NOSPLIT类型
 */
void audio_encoder_set_ringbuf(audio_encoder_t *encoder, RingbufHandle_t input, RingbufHandle_t output);

void audio_encoder_start(audio_encoder_t *encoder);

void audio_encoder_stop(audio_encoder_t *encoder);

#endif