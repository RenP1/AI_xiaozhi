#include "method_list.h"

#define TAG "Method_list"

void method_set(method_t *self, const char *name, const char *description,
                property_list_t *parameters, method_callback_t callback,
                void *callback_arg) {
    // name
    self->name = (char *)object_new(strlen(name) + 1);
    strcpy(self->name, name);
    // description
    self->description = (char *)object_new(strlen(description) + 1);
    strcpy(self->description, description);

    self->parameters = parameters;
    self->callback = callback;
    self->callback_arg = callback_arg;
}

method_t *method_list_get(method_list_t *self, const char *name) {
    for (size_t i = 0; i < self->size; i++) {
        method_t *method = self->ptr[i];
        if (strcmp(method->name, name) == 0) {
            return method;
        }
    }
    return NULL;
}

cJSON *method_list_get_descriptor_json(method_list_t *self) {
    cJSON *root = cJSON_CreateObject();
    for (size_t i = 0; i < self->size; i++) {
        method_t *method = self->ptr[i];

        cJSON *method_json = cJSON_CreateObject();
        cJSON_AddStringToObject(method_json, "description",
                                method->description);
        cJSON_AddItemToObject(
            method_json, "parameters",
            property_list_get_descriptor_json(method->parameters));

        // 将方法对象添加到根对象中
        cJSON_AddItemToObject(root, method->name, method_json);
    }

    return root;
}

void method_list_invoke(method_list_t *self, cJSON *command) {
    cJSON *method_name_json = cJSON_GetObjectItem(command, "method");
    cJSON *method_params_json = cJSON_GetObjectItem(command, "parameters");

    // 如果name不存在，返回
    if (!cJSON_IsString(method_name_json)) {
        ESP_LOGE(TAG, "method name is not a string");
        return;
    }

    // 如果参数JSON不存在，返回
    if (!cJSON_IsObject(method_params_json)) {
        ESP_LOGE(TAG, "method parameters is not a object");
        return;
    }

    method_t *method = method_list_get(self, method_name_json->valuestring);

    // 向method参数列表赋值
    for (size_t i = 0; i < method->parameters->size; i++) {
        property_t *parameter = method->parameters->ptr[i];
        cJSON *parameter_value =
            cJSON_GetObjectItem(method_params_json, parameter->name);
        if (!parameter_value) {
            ESP_LOGE(TAG, "method parameter %s is not found", parameter->name);
            return;
        }

        switch (parameter->type) {
        case PROPERTY_TYPE_NUMBER:
            parameter->value.number = parameter_value->valueint;
            break;
        case PROPERTY_TYPE_BOOLEAN:
            parameter->value.boolean = cJSON_IsTrue(parameter_value);
            break;
        case PROPERTY_TYPE_STRING:
            parameter->value.string = parameter_value->valuestring;
            break;
        }
    }

    // 调用函数回调
    method->callback(method->callback_arg, method->parameters);
}
