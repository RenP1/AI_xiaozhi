#ifndef BSP_BOARD_H
#define BSP_BOARD_H

#include "bsp_config.h"
#include "esp_codec_dev.h"
#include "esp_lcd_panel_dev.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define BOARD_STATUS_CODEC_READY BIT0
#define BOARD_STATUS_LCD_READY BIT1
#define BOARD_STATUS_WIFI_READY BIT2

typedef struct bsp_board {
    // 开发板状态
    EventGroupHandle_t board_status;

    // 音频设备
    esp_codec_dev_handle_t codec_dev;

    // LCD 显示设备
    esp_lcd_panel_handle_t lcd_panel;
    esp_lcd_panel_io_handle_t lcd_io;

    // UUID和MAC地址
    char uuid[37];
    char mac_addr[18];
} bsp_board_t;

/**
 * @brief 获取开发板实例, 在任意位置获取为同一实例
 *
 * @return bsp_board_t* 开发板单例
 */
bsp_board_t *bsp_board_get_instance();

/**
 * @brief 检查开发板状态
 * 例如：如果想检查WiFi和LCD是否准备好，并立刻返回，进行如下调用：
 * bool ret = bsp_board_check_status(board, BOARD_STATUS_WIFI_READY |
 * BOARD_STATUS_LCD_READY, 0);
 * 此时，ret为true代表WiFi和LCD准备就绪，ret为false则代表WiFi和LCD至少有一个设备未准备好
 *
 * 如果我们在检查设备时，愿意等待一段时间，再返回设备是否就绪
 * 则可以调用如下：
 * bool ret = bsp_board_check_status(board, BOARD_STATUS_WIFI_READY |
 * BOARD_STATUS_LCD_READY, 5000);
 * 此时，如果WiFi和LCD暂时未就绪，函数会阻塞5秒，并返回设备是否就绪
 *
 * @param board 开发板句柄
 * @param bitmask 要检查的位
 * @param timeout
 * @return true
 * @return false
 */
bool bsp_board_check_status(bsp_board_t *board, EventBits_t bitmask,
                            TickType_t timeout);

void bsp_board_codec_init(bsp_board_t *board);

void bsp_board_codec_open(bsp_board_t *board);

void bsp_board_lcd_init(bsp_board_t *board);

void bsp_board_lcd_on(bsp_board_t *board);

void bsp_board_lcd_off(bsp_board_t *board);

void bsp_board_wifi_init(bsp_board_t *board, char *qrcode, size_t qrcode_len);

void bsp_board_wifi_reset_provisioning(bsp_board_t *board);

int bsp_board_wifi_get_rssi(bsp_board_t *board);

int bsp_battery_get_soc(bsp_board_t *board);

#endif