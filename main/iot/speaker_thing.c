#include "speaker_thing.h"
#include "bsp_board.h"

#define TAG "Speaker_thing"

static void speaker_thing_set_mute(void *arg, property_list_t *parameters) {
    thing_t *self = (thing_t *)arg;

    // 从parameters中获取mute参数
    property_t *mute = property_list_get(parameters, "mute");
    if (!mute) {
        ESP_LOGE(TAG, "mute parameter not found");
        return;
    }

    // 设置静音状态
    bsp_board_t *board = bsp_board_get_instance();
    esp_codec_dev_set_out_mute(board->codec_dev, mute->value.boolean);

    // 更新thing的状态
    property_t *mute_property = property_list_get(self->properties, "mute");

    if (!mute_property) {
        ESP_LOGE(TAG, "property mute not found");
        return;
    }

    mute_property->value.boolean = mute->value.boolean;
}

static void speaker_thing_set_volume(void *arg, property_list_t *parameters) {
    thing_t *self = (thing_t *)arg;

    // 获取volume参数
    property_t *volume = property_list_get(parameters, "volume");
    if (!volume) {
        ESP_LOGE(TAG, "volume parameter not found");
        return;
    }

    // 实际设置音量
    bsp_board_t *board = bsp_board_get_instance();
    esp_codec_dev_set_out_vol(board->codec_dev, volume->value.number);

    // 更新thing状态
    property_t *volume_property = property_list_get(self->properties, "volume");
    if (!volume_property) {
        ESP_LOGE(TAG, "property volume not found");
        return;
    }

    volume_property->value.number = volume->value.number;
}

static property_list_t *speaker_thing_create_properties(thing_t *self) {
    // 创建mute属性
    property_t *mute = property_create();
    property_set(mute, "mute", "Mute status of the speaker",
                 PROPERTY_TYPE_BOOLEAN, (property_value_t){.boolean = false});

    // 创建volume属性
    property_t *volume = property_create();
    property_set(volume, "volume", "Volume of the speaker",
                 PROPERTY_TYPE_NUMBER, (property_value_t){.number = 60});

    // 创建properties列表，并添加属性
    property_list_t *properties = mylist_create();
    mylist_add(properties, mute);
    mylist_add(properties, volume);

    return properties;
}

static method_list_t *speaker_thing_create_methods(thing_t *self) {
    // 创建SetMute方法
    method_t *set_mute = method_create();

    // 创建mute方法的参数列表
    property_list_t *mute_parameters = mylist_create();
    property_t *mute = property_create();
    property_set(mute, "mute", "Mute state", PROPERTY_TYPE_BOOLEAN,
                 (property_value_t){.boolean = false});
    mylist_add(mute_parameters, mute);

    method_set(set_mute, "SetMute", "Set mute state", mute_parameters,
               speaker_thing_set_mute, self);

    // 创建SetVolume方法
    method_t *set_volume = method_create();

    // 创建SetVolume参数列表
    property_list_t *volume_parameters = mylist_create();
    property_t *volume = property_create();
    property_set(volume, "volume", "Volume level[0-100]", PROPERTY_TYPE_NUMBER,
                 (property_value_t){.number = 0});
    mylist_add(volume_parameters, volume);

    method_set(set_volume, "SetVolume", "Set volume level[0-100]",
               volume_parameters, speaker_thing_set_volume, self);

    // 创建method_list，并添加
    method_list_t *methods = mylist_create();
    mylist_add(methods, set_mute);
    mylist_add(methods, set_volume);

    return methods;
}

thing_t *speaker_thing_create() {
    thing_t *self = thing_create();

    // 创建属性列表和方法列表，并设置
    property_list_t *properties = speaker_thing_create_properties(self);
    method_list_t *methods = speaker_thing_create_methods(self);

    thing_set(self, "Speaker", "Speaker of the device", properties, methods);

    return self;
}