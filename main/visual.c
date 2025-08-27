#include "visual.h"
#include "esp_lvgl_port.h"
#include "font_emoji.h"
#include "font_awesome_symbols.h"
#include "object.h"
#include "bsp_board.h"
#include "esp_log.h"
#include "esp_timer.h"

#define TAG "Visual"

LV_FONT_DECLARE(font_awesome_20_4);
LV_FONT_DECLARE(font_puhui_20_4);

typedef struct {
    char *emotion;
    char *emoji;
} emotion_t;

static const emotion_t emotion_table[] = {
    {"neutral", "😶"},   {"happy", "🙂"},   {"laughing", "😆"},
    {"funny", "😂"},     {"sad", "😔"},     {"angry", "😠"},
    {"crying", "😭"},    {"loving", "😍"},  {"embarrassed", "😳"},
    {"surprised", "😯"}, {"shocked", "😱"}, {"thinking", "🤔"},
    {"winking", "😉"},   {"cool", "😎"},    {"relaxed", "😌"},
    {"delicious", "🤤"}, {"kissy", "😘"},   {"confident", "😏"},
    {"sleepy", "😴"},    {"silly", "😜"},   {"confused", "🙄"},
};

typedef struct {
    // 各个区域的颜色
    lv_color_t status_bar_bg_color;
    lv_color_t status_bar_text_color;
    lv_color_t content_area_bg_color;
    lv_color_t content_area_text_color;

    // 各个区域字体
    const lv_font_t *wifi_label_font;
    const lv_font_t *battery_label_font;
    const lv_font_t *status_label_font;
    const lv_font_t *emotion_label_font;
    const lv_font_t *text_label_font;
    const lv_font_t *notification_title_font;
    const lv_font_t *notification_message_font;
    const lv_font_t *qrcode_title_font;
} visual_theme_t;

struct visual {
    lv_display_t *display;

    // 主题
    visual_theme_t theme;

    // 显示元素
    lv_obj_t *container;    // 最底层画布
    lv_obj_t *status_bar;   // 状态栏，高32p
    lv_obj_t *content_area; // 内容区域，占剩余高度

    // 状态栏元素
    lv_obj_t *wifi_label;    // WiFi图标
    lv_obj_t *battery_label; // 电池图标
    lv_obj_t *status_label;  // 状态标签

    // 内容区域元素
    lv_obj_t *emotion_label; // 表情标签
    lv_obj_t *text_label;    // 文本标签

    // 其他元素
    lv_obj_t *notification;     // 全屏弹出式通知
    lv_obj_t *qrcode_container; // 二维码容器

    // 通知计时器
    esp_timer_handle_t notification_timer;
    esp_timer_handle_t update_timer;
};

static void visual_init_theme(visual_t *self) {
    self->theme.status_bar_bg_color = lv_color_hex(0x606060);
    self->theme.status_bar_text_color = lv_color_hex(0xFFFFFF);
    self->theme.content_area_bg_color = lv_color_hex(0xFFFFFF);
    self->theme.content_area_text_color = lv_color_hex(0x000000);

    self->theme.wifi_label_font = &font_awesome_20_4;
    self->theme.battery_label_font = &font_awesome_20_4;
    self->theme.status_label_font = &font_puhui_20_4;
    self->theme.emotion_label_font = font_emoji_64_init();
    self->theme.text_label_font = &font_puhui_20_4;
    self->theme.notification_title_font = &font_puhui_20_4;
    self->theme.notification_message_font = &font_puhui_20_4;
    self->theme.qrcode_title_font = &font_puhui_20_4;
}

static void visual_lvgl_init(visual_t *self) {

    bsp_board_t *board = bsp_board_get_instance();
    lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    lvgl_cfg.task_affinity = 0;
    lvgl_cfg.timer_period_ms = 20;
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_cfg));

    // 添加LCD显示器
    lvgl_port_display_cfg_t display_cfg = {
        .io_handle = board->lcd_io,
        .panel_handle = board->lcd_panel,
        .control_handle = NULL,
        .buffer_size = LCD_WIDTH * 10,
        .double_buffer = true,
        .hres = LCD_WIDTH,
        .vres = LCD_HEIGHT,
        .monochrome = false,
        .rotation =
            {
                .swap_xy = false,
                .mirror_x = true,
                .mirror_y = true,
            },
        .color_format = LV_COLOR_FORMAT_RGB565,
        .flags =
            {
                .buff_dma = true,
                .buff_spiram = true,
                .sw_rotate = false,
                .swap_bytes = true,
                .full_refresh = false,
                .direct_mode = false,
            },
    };

    self->display = lvgl_port_add_disp(&display_cfg);
    assert(self->display);
}

static void visual_set_ui(visual_t *self) {
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }

    self->container = lv_obj_create(lv_screen_active());
    // 设置铺满整个屏幕
    lv_obj_set_size(self->container, LCD_WIDTH, LCD_HEIGHT);
    // 去掉边框和圆角
    lv_obj_set_style_radius(self->container, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(self->container, 0, LV_PART_MAIN);
    lv_obj_align(self->container, LV_ALIGN_CENTER, 0, 0);
    // 去掉内容边界
    lv_obj_set_style_pad_all(self->container, 0, LV_PART_MAIN);

    // 创建状态栏
    self->status_bar = lv_obj_create(self->container);
    lv_obj_set_size(self->status_bar, LCD_WIDTH, LCD_HEIGHT * 0.1);
    lv_obj_align(self->status_bar, LV_ALIGN_TOP_MID, 0, 0);
    // 去掉圆角和边框
    lv_obj_set_style_radius(self->status_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(self->status_bar, 0, LV_PART_MAIN);
    // 设置背景颜色
    lv_obj_set_style_bg_color(self->status_bar, self->theme.status_bar_bg_color,
                              LV_PART_MAIN);
    // 去掉状态栏内容边界
    lv_obj_set_style_pad_all(self->status_bar, 0, LV_PART_MAIN);

    // 创建状态栏上面的标签
    self->wifi_label = lv_label_create(self->status_bar);
    // 设置字体和字体颜色
    lv_obj_set_style_text_font(self->wifi_label, self->theme.wifi_label_font,
                               LV_PART_MAIN);
    lv_obj_set_style_text_color(
        self->wifi_label, self->theme.status_bar_text_color, LV_PART_MAIN);
    // 设置标签内容
    lv_label_set_text(self->wifi_label, FONT_AWESOME_WIFI_OFF);
    // 设置靠左居中对齐
    lv_obj_align(self->wifi_label, LV_ALIGN_LEFT_MID, 6, 0);
    // 文字居中对齐
    lv_obj_set_style_text_align(self->wifi_label, LV_TEXT_ALIGN_CENTER,
                                LV_PART_MAIN);

    // 创建电池label
    self->battery_label = lv_label_create(self->status_bar);
    lv_obj_set_style_text_font(self->battery_label,
                               self->theme.battery_label_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(
        self->battery_label, self->theme.status_bar_text_color, LV_PART_MAIN);
    // 设置标签内容
    lv_label_set_text(self->battery_label, FONT_AWESOME_BATTERY_FULL);
    // 设置靠左居中对齐
    lv_obj_align(self->battery_label, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_obj_set_style_text_align(self->battery_label, LV_TEXT_ALIGN_CENTER,
                                LV_PART_MAIN);

    // 创建状态标签
    self->status_label = lv_label_create(self->status_bar);
    lv_obj_set_style_text_font(self->status_label,
                               self->theme.status_label_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(
        self->status_label, self->theme.status_bar_text_color, LV_PART_MAIN);
    // 设置标签内容
    lv_label_set_text(self->status_label, "启动中");
    // 设置靠左居中对齐
    lv_obj_align(self->status_label, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_align(self->status_label, LV_TEXT_ALIGN_CENTER,
                                LV_PART_MAIN);

    // 创建内容区域
    self->content_area = lv_obj_create(self->container);
    lv_obj_set_size(self->content_area, LCD_WIDTH, LCD_HEIGHT * 0.9);
    lv_obj_align(self->content_area, LV_ALIGN_TOP_MID, 0, LCD_HEIGHT * 0.1);
    // 去掉圆角和边框
    lv_obj_set_style_radius(self->content_area, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(self->content_area, 0, LV_PART_MAIN);
    // 设置背景颜色
    lv_obj_set_style_bg_color(self->content_area,
                              self->theme.content_area_bg_color, LV_PART_MAIN);
    // 去掉状态栏内容边界
    lv_obj_set_style_pad_all(self->content_area, 0, LV_PART_MAIN);

    // 创建表情标签
    self->emotion_label = lv_label_create(self->content_area);
    // 设置字体
    lv_obj_set_style_text_font(self->emotion_label,
                               self->theme.emotion_label_font, LV_PART_MAIN);
    // 设置标签内容
    lv_label_set_text(self->emotion_label, "😎");
    // 设置靠左居中对齐
    lv_obj_align(self->emotion_label, LV_ALIGN_CENTER, 0, -40);
    // 文字居中对齐
    lv_obj_set_style_text_align(self->emotion_label, LV_TEXT_ALIGN_CENTER,
                                LV_PART_MAIN);

    // 创建内容标签
    self->text_label = lv_label_create(self->content_area);
    // 设置字体和字体颜色
    lv_obj_set_style_text_font(self->text_label, self->theme.text_label_font,
                               LV_PART_MAIN);
    lv_obj_set_style_text_color(
        self->text_label, self->theme.content_area_text_color, LV_PART_MAIN);
    // 设置标签内容
    lv_label_set_text(
        self->text_label,
        "你好, 我是小智, 是一个AI智能助理。请使用\"你好小智\"唤醒我");
    // 设置靠左居中对齐
    lv_obj_align(self->text_label, LV_ALIGN_CENTER, 0, 50);
    // 文字居中对齐
    lv_obj_set_style_text_align(self->text_label, LV_TEXT_ALIGN_CENTER,
                                LV_PART_MAIN);
    // 设置文字自动换行
    lv_obj_set_width(self->text_label, LCD_WIDTH * 0.9);
    lv_label_set_long_mode(self->text_label, LV_LABEL_LONG_WRAP);

    lvgl_port_unlock();
}

// 删除notification标签
static void visual_notification_timer_callback(void *arg) {
    visual_t *self = (visual_t *)arg;
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }

    // 删除notification标签
    lv_obj_delete(self->notification);
    self->notification = NULL;

    lvgl_port_unlock();
}

static void visual_update_timer_callback(void *arg) {
    visual_t *self = (visual_t *)arg;

    bsp_board_t *board = bsp_board_get_instance();

    // 查wifi信号强度
    int rssi = bsp_board_wifi_get_rssi(board);
    const char *rssi_str = FONT_AWESOME_WIFI_OFF;
    if (rssi < -70) {
        rssi_str = FONT_AWESOME_WIFI_WEAK;
    } else if (rssi < -50) {
        rssi_str = FONT_AWESOME_WIFI_FAIR;

    } else if (rssi > -50 && rssi != 0) {
        rssi_str = FONT_AWESOME_WIFI;
    }

    // 查电池电量
    int soc = bsp_battery_get_soc(board);
    const char *battery_level_strs[] = {
        FONT_AWESOME_BATTERY_EMPTY, FONT_AWESOME_BATTERY_1,
        FONT_AWESOME_BATTERY_2,     FONT_AWESOME_BATTERY_3,
        FONT_AWESOME_BATTERY_FULL,  FONT_AWESOME_BATTERY_FULL,
    };
    const char *battery_str = battery_level_strs[soc / 20];

    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }
    lv_label_set_text(self->battery_label, battery_str);
    lv_label_set_text(self->wifi_label, rssi_str);

    lvgl_port_unlock();
}

visual_t *visual_create(void) {
    visual_t *self = (visual_t *)object_new(sizeof(visual_t));

    // 初始化主题
    visual_init_theme(self);

    // 移植lvgl
    visual_lvgl_init(self);

    // 创建UI元素
    visual_set_ui(self);

    // 创建计时器
    esp_timer_create_args_t noti_timer_cfg = {
        .callback = visual_notification_timer_callback,
        .arg = self,
        .name = "noti_timer",
        .skip_unhandled_events = true,
    };
    ESP_ERROR_CHECK(
        esp_timer_create(&noti_timer_cfg, &self->notification_timer));
    esp_timer_create_args_t update_timer_cfg = {
        .callback = visual_update_timer_callback,
        .arg = self,
        .name = "update_timer",
        .skip_unhandled_events = true,
    };
    ESP_ERROR_CHECK(esp_timer_create(&update_timer_cfg, &self->update_timer));

    // 直接启动update_timer
    esp_timer_start_periodic(self->update_timer, 1000 * 1000);
    return self;
}

void visual_destroy(visual_t *self) {
    // 删除UI元素
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }
    lv_obj_delete(self->container);
    lvgl_port_unlock();

    // 反移植
    lv_display_delete(self->display);
    lvgl_port_deinit();

    free(self);
}

void visual_set_state(visual_t *self, const char *state) {
    assert(self != NULL);
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }
    lv_label_set_text(self->status_label, state);
    lvgl_port_unlock();
}

void visual_set_emotion(visual_t *self, const char *emotion) {
    // 首先查找emotion所对应的emoji
    char *emoji = "😶";
    for (size_t i = 0; i < sizeof(emotion_table) / sizeof(emotion_t); i++) {
        if (strcmp(emotion_table[i].emotion, emotion) == 0) {
            emoji = emotion_table[i].emoji;
            break;
        }
    }

    // 设置表情
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }
    lv_label_set_text(self->emotion_label, emoji);
    lvgl_port_unlock();
}

void visual_set_text(visual_t *self, visual_role_t role, const char *text) {
    assert(self != NULL);
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }
    lv_label_set_text(self->text_label, text);
    lvgl_port_unlock();
}

void visual_show_notification(visual_t *self, const char *title,
                              const char *message, int timeout) {
    assert(self != NULL);
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }

    // 检查notification标签是否存在
    if (self->notification != NULL) {
        esp_timer_stop(self->notification_timer);
        lv_obj_delete(self->notification);
        self->notification = NULL;
    }

    self->notification = lv_msgbox_create(self->container);
    if (title != NULL) {
        lv_msgbox_add_title(self->notification, title);
    }
    if (message != NULL) {
        lv_msgbox_add_text(self->notification, message);
    }

    // 标签大小
    lv_obj_set_size(self->notification, 180, 120);

    // 为messgebox的标题和内容设置字体
    lv_obj_set_style_text_font(lv_msgbox_get_title(self->notification),
                               &font_puhui_20_4, LV_PART_MAIN);
    lv_obj_set_style_text_align(lv_msgbox_get_title(self->notification),
                                LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(lv_msgbox_get_content(self->notification),
                               &font_puhui_20_4, LV_PART_MAIN);
    lv_obj_set_style_text_align(lv_msgbox_get_content(self->notification),
                                LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    esp_timer_start_once(self->notification_timer, timeout * 1000);
    lvgl_port_unlock();
}

void visual_show_qrcode(visual_t *self, const char *title,
                        const char *qrcode_str) {
    assert(self != NULL);
    if (lvgl_port_lock(3000) != true) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }

    if (qrcode_str == NULL) {
        // 删除qrcode元素
        if (self->qrcode_container != NULL) {
            lv_obj_delete(self->qrcode_container);
            self->qrcode_container = NULL;
        }

        lvgl_port_unlock();
        return;
    }

    self->qrcode_container = lv_obj_create(lv_screen_active());

    // 全屏半透明黑色背景
    lv_obj_set_size(self->qrcode_container, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_set_style_bg_color(self->qrcode_container, lv_color_black(),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(self->qrcode_container, LV_OPA_50, LV_PART_MAIN);
    lv_obj_center(self->qrcode_container);
    lv_obj_set_style_radius(self->qrcode_container, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(self->qrcode_container, 0, LV_PART_MAIN);
    // 去掉内容边界
    lv_obj_set_style_pad_all(self->qrcode_container, 0, LV_PART_MAIN);

    // 创建二维码标题
    if (title) {
        lv_obj_t *qrcode_title = lv_label_create(self->qrcode_container);
        lv_label_set_text(qrcode_title, title);
        lv_obj_align(qrcode_title, LV_ALIGN_CENTER, 0, -100);
        lv_obj_set_style_text_font(qrcode_title, &font_puhui_20_4,
                                   LV_PART_MAIN);
        lv_obj_set_style_text_color(qrcode_title, lv_color_white(),
                                    LV_PART_MAIN);
    }

    // 创建二维码
    lv_obj_t *qrcode = lv_qrcode_create(self->qrcode_container);
    lv_qrcode_set_dark_color(qrcode, lv_color_black());
    lv_qrcode_set_light_color(qrcode, lv_color_white());
    lv_qrcode_set_size(qrcode, 220);
    lv_qrcode_update(qrcode, qrcode_str, strlen(qrcode_str));
    lv_obj_set_style_border_width(qrcode, 2, LV_PART_MAIN);
    lv_obj_align(qrcode, LV_ALIGN_CENTER, 0, 30);

    lvgl_port_unlock();
}
