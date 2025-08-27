#include "thing_list.h"
#include "esp_log.h"

#define TAG "Thing_list"

void thing_set(thing_t *self, const char *name, const char *description,
               property_list_t *properties, method_list_t *methods) {
    // name
    self->name = (char *)object_new(strlen(name) + 1);
    strcpy(self->name, name);
    // description
    self->description = (char *)object_new(strlen(description) + 1);
    strcpy(self->description, description);

    self->properties = properties;
    self->methods = methods;
}

thing_t *thing_list_get(thing_list_t *self, const char *name) {
    for (size_t i = 0; i < self->size; i++) {
        thing_t *thing = self->ptr[i];
        if (strcmp(thing->name, name) == 0) {
            return thing;
        }
    }
    return NULL;
}

cJSON *thing_list_get_descriptor_json(thing_list_t *self) {
    cJSON *root = cJSON_CreateArray();

    for (size_t i = 0; i < self->size; i++) {
        thing_t *thing = self->ptr[i];
        cJSON *thing_root = cJSON_CreateObject();

        cJSON_AddStringToObject(thing_root, "name", thing->name);
        cJSON_AddStringToObject(thing_root, "description", thing->description);
        cJSON_AddItemToObject(
            thing_root, "properties",
            property_list_get_descriptor_json(thing->properties));
        cJSON_AddItemToObject(thing_root, "methods",
                              method_list_get_descriptor_json(thing->methods));

        cJSON_AddItemToArray(root, thing_root);
    }

    return root;
}

cJSON *thing_list_get_state_json(thing_list_t *self) {
    cJSON *root = cJSON_CreateArray();

    for (size_t i = 0; i < self->size; i++) {
        thing_t *thing = self->ptr[i];
        cJSON *thing_root = cJSON_CreateObject();

        cJSON_AddStringToObject(thing_root, "name", thing->name);
        cJSON_AddItemToObject(thing_root, "state",
                              property_list_get_state_json(thing->properties));

        cJSON_AddItemToArray(root, thing_root);
    }
    return root;
}

void thing_list_invoke(thing_list_t *self, cJSON *commands) {
    // 从commands数组中遍历command
    cJSON *command = NULL;
    cJSON_ArrayForEach(command, commands) {
        // 从command中获取name
        cJSON *name = cJSON_GetObjectItem(command, "name");
        if (!cJSON_IsString(name))
        {
            ESP_LOGE(TAG, "name is not a string");
            continue;
        }

        // 激活回调
        thing_t *thing = thing_list_get(self, name->valuestring);
        method_list_invoke(thing->methods, command);
    }
}
