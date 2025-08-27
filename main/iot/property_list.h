#ifndef PROPERTY_LIST_H
#define PROPERTY_LIST_H

#include "mylist.h"
#include "cJSON.h"

/**
 * @brief 该文件描述了一个属性的列表，其中包含多个属性
 *
 */
typedef enum {
    PROPERTY_TYPE_NUMBER,
    PROPERTY_TYPE_BOOLEAN,
    PROPERTY_TYPE_STRING,
} property_type_t;

typedef union {
    int number;
    bool boolean;
    char *string;
} property_value_t;

typedef struct property {
    char *name;
    char *description;
    property_type_t type;
    property_value_t value;
} property_t;

#define property_list_t mylist_t
#define property_create() (property_t *)object_new(sizeof(property_t))

void property_set(property_t *self, const char *name, const char *description,
                  property_type_t type, property_value_t value);

property_t *property_list_get(property_list_t *self, const char *name);

cJSON* property_list_get_descriptor_json(property_list_t *self);
cJSON* property_list_get_state_json(property_list_t *self);

#endif