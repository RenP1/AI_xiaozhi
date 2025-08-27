#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>
#include <stdbool.h>
#include "cJSON.h"

typedef enum {
    PROTOCOL_EVENT_CONNECTED,    // Websocket连接建立，event_data为NULL
    PROTOCOL_EVENT_DISCONNECTED, // Websocket连接断开，event_data为NULL
    PROTOCOL_EVENT_HELLO,        // 收到hello消息，event_data为NULL
    PROTOCOL_EVENT_STT,          // 收到stt消息，event_data为char*
    PROTOCOL_EVENT_LLM,          // 收到llm消息，event_data为char*
    PROTOCOL_EVENT_TTS_START,    // 开始接收对话, event_data为NULL
    PROTOCOL_EVENT_TTS_SENTENCE, // 收到对话文字，event_data为char*
    PROTOCOL_EVENT_TTS_STOP,     // 对话结束，event_data为NULL
    PROTOCOL_EVENT_TTS_AUDIO,    // 语音数据，event_data为protocol_data_t*
    PROTOCOL_EVENT_IOT,          // IOT回调，event_data为cJSON*
} protocol_event_t;

typedef void (*protocol_event_handler_t)(void *event_handler_arg,
                                         protocol_event_t event,
                                         void *event_data);

typedef enum {
    LISTENING_TYPE_AUTO,
    LISTENING_TYPE_MANUAL,
} protocol_listening_type_t;

typedef struct {
    const void *data;
    size_t size;
} protocol_data_t;

typedef enum {
    ABORT_REASON_NONE,
    ABORT_REASON_WAKE_WORD_DETECTED,
} protocol_abort_reason_t;

typedef struct protocol protocol_t;

protocol_t *protocol_create(char *url, char *token);

void protocol_destroy(protocol_t *self);

// 建立底层websocket连接
void protocol_connect(protocol_t *self);

// 断开底层websocket连接
void protocol_disconnect(protocol_t *self);

// 获取websocket连接状态
bool protocol_is_connected(protocol_t *self);

// 发送建立信道的请求
void protocol_send_hello(protocol_t *self);

// 发送唤醒词
void protocol_send_wake_word(protocol_t *self, char *wake_word);

// 开始监听
void protocol_send_start_listening(protocol_t *self,
                                   protocol_listening_type_t type);

// 停止监听
void protocol_send_stop_listening(protocol_t *self);

// 发送音频数据
void protocol_send_audio(protocol_t *self, protocol_data_t *data);

// 中断大模型讲话
void protocol_send_abort_speaking(protocol_t *self,
                                  protocol_abort_reason_t reason);

// 注册事件处理函数
void protocol_register_event_handler(protocol_t *self,
                                     protocol_event_handler_t handler,
                                     void *arg);

void protocol_send_descriptor_json(protocol_t *self, cJSON *descriptors);

void protocol_send_state_json(protocol_t *self, cJSON *states);

#endif
