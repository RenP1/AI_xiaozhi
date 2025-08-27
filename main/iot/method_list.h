#ifndef METHOD_LIST_H
#define METHOD_LIST_H

#include "property_list.h"

typedef void (*method_callback_t)(void *arg, property_list_t *parameters);

typedef struct method {
    char *name;                  // 方法名
    char *description;           // 方法描述
    property_list_t *parameters; // 参数列表
    method_callback_t callback;  // 回调函数
    void *callback_arg;          // 回调函数参数
} method_t;

#define method_list_t mylist_t
#define method_create() (method_t *)object_new(sizeof(method_t))

void method_set(method_t *self, const char *name, const char *description,
                property_list_t *parameters, method_callback_t callback,
                void *callback_arg);
method_t *method_list_get(method_list_t *self, const char *name);
cJSON *method_list_get_descriptor_json(method_list_t *self);

/**
 * @brief 方法调用，接收类似
 * {
 * "method": "SetVolume",
 * "name": "Speaker",
 * "parameters":
 *     {
 *     "volume": 100
 *     }
 * }
 * JSON串
 * 
 * @param self 
 * @param command 
 */
void method_list_invoke(method_list_t *self, cJSON *command);

#endif