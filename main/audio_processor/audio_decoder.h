#ifndef AUDIO_DECODER_H
#define AUDIO_DECODER_H 

#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"

typedef struct audio_decoder audio_decoder_t;

audio_decoder_t* audio_decoder_create(void);

void audio_decoder_destroy(audio_decoder_t* self);

/**
 * @brief 设置输入输出环形缓冲区
 * 
 * @param decoder 
 * @param input input缓冲区必须为NOSPLIT类型
 * @param output output也为NOSPLIT类型
 */
void audio_decoder_set_ringbuf(audio_decoder_t* decoder, RingbufHandle_t input, RingbufHandle_t output);

void audio_decoder_start(audio_decoder_t* decoder);

void audio_decoder_stop(audio_decoder_t* decoder);

#endif