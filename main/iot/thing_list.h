#ifndef THING_LIST_H
#define THING_LIST_H

#include "method_list.h"

typedef struct thing {
    char *name;
    char *description;
    method_list_t *methods;
    property_list_t *properties;
} thing_t;

#define thing_create() (thing_t *)object_new(sizeof(thing_t))
#define thing_list_t mylist_t
void thing_set(thing_t *self, const char *name, const char *description,
               property_list_t *properties, method_list_t *methods);

thing_t *thing_list_get(thing_list_t *self, const char *name);

cJSON *thing_list_get_descriptor_json(thing_list_t *self);
cJSON *thing_list_get_state_json(thing_list_t *self);

/**
 * @brief 激活所有大模型发来的函数调用请求
 * 
 * @param self 
 * @param commands 
 */
void thing_list_invoke(thing_list_t *self, cJSON *commands);

#endif