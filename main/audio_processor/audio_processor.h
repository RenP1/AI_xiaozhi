#ifndef AUDIO_PROCESSOR_H
#define AUDIO_PROCESSOR_H

#include <stddef.h>
#include "audio_sr.h"

typedef struct audio_processor audio_processor_t;

audio_processor_t *audio_processor_create(void);

void audio_processor_destroy(audio_processor_t *self);

/**
 * @brief 从音频处理器中获取opus编码的录音数据，一次获取60ms的编码片段, 如果没有数据，会阻塞
 *
 * @param processor processor实例
 * @param data 数据缓冲区指针
 * @param size 数据缓冲区长度
 * @return size_t 实际获取的数据长度
 */
size_t audio_processor_read(audio_processor_t *processor, void *data,
                            size_t size);

/**
 * @brief 向音频处理器中写入opus编码的音频数据，在扬声器中播放
 *
 * @param processor processor实例
 * @param data 数据缓冲区指针
 * @param size 数据缓冲区长度
 */
void audio_processor_write(audio_processor_t *processor, const void *data,
                           size_t size);

// 注册唤醒相关的回调函数
void audio_processor_register_event_handler(audio_processor_t *processor,
                                            esp_event_handler_t event_handler,
                                            void *event_handler_arg);

void audio_processor_reset_wakeup(audio_processor_t *processor);

void audio_processor_start(audio_processor_t *processor);

void audio_processor_stop(audio_processor_t *processor);

#endif