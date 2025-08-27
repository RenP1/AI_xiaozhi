#include "property_list.h"

void property_set(property_t *self, const char *name, const char *description,
                  property_type_t type, property_value_t value) {
    // name
    self->name = (char *)object_new(strlen(name) + 1);
    strcpy(self->name, name);

    // description
    self->description = (char *)object_new(strlen(description) + 1);
    strcpy(self->description, description);

    // type 和 value
    self->type = type;
    self->value = value;
}

property_t *property_list_get(property_list_t *self, const char *name) {
    for (size_t i = 0; i < self->size; i++) {
        property_t *property = self->ptr[i];
        if (strcmp(property->name, name) == 0) {
            return property;
        }
    }
    return NULL;
}

cJSON *property_list_get_descriptor_json(property_list_t *self) {
    static const char *property_type_names[] = {"number", "boolean", "string"};
    cJSON *root = cJSON_CreateObject();
    for (size_t i = 0; i < self->size; i++) {
        property_t *property = self->ptr[i];

        // 先构建property对应的Object
        cJSON *property_json = cJSON_CreateObject();
        cJSON_AddStringToObject(property_json, "description",
                                property->description);
        cJSON_AddStringToObject(property_json, "type",
                                property_type_names[property->type]);

        // 将property对应的Object添加到root中
        cJSON_AddItemToObject(root, property->name, property_json);
    }
    return root;
}

cJSON *property_list_get_state_json(property_list_t *self) {
    cJSON *root = cJSON_CreateObject();
    for (size_t i = 0; i < self->size; i++) {
        property_t *property = self->ptr[i];
        switch (property->type) {
        case PROPERTY_TYPE_NUMBER:
            cJSON_AddNumberToObject(root, property->name,
                                    property->value.number);
            break;
        case PROPERTY_TYPE_BOOLEAN:
            cJSON_AddBoolToObject(root, property->name,
                                  property->value.boolean);
            break;
        case PROPERTY_TYPE_STRING:
            cJSON_AddStringToObject(root, property->name,
                                    property->value.string);
            break;
        }
    }

    return root;
}
