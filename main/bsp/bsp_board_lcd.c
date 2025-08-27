#include "bsp_board.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"

void bsp_board_lcd_init(bsp_board_t *board) {
    // 1. 初始化背光GPIO
    gpio_config_t bk_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << LCD_BG_PIN,
    };
    ESP_ERROR_CHECK(gpio_config(&bk_gpio_config));

    // 暂时关闭背光
    ESP_ERROR_CHECK(gpio_set_level(LCD_BG_PIN, 0));

    // 2. 初始化SPI总线
    spi_bus_config_t buscfg = {
        .sclk_io_num = LCD_SPI_CLK_PIN,
        .mosi_io_num = LCD_SPI_MOSI_PIN,
        .miso_io_num = LCD_SPI_MISO_PIN,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));

    // 3. 初始化LCDIO

    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = LCD_DC_PIN,
        .cs_gpio_num = LCD_SPI_CS_PIN,
        .pclk_hz = 40 * 1000 * 1000,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_config, &board->lcd_io));

    // 4. 初始化LCD
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_RST_PIN,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(board->lcd_io, &panel_config, &board->lcd_panel));

    // 5. 配置LCD
    ESP_ERROR_CHECK(esp_lcd_panel_reset(board->lcd_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(board->lcd_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(board->lcd_panel, false));

    xEventGroupSetBits(board->board_status, BOARD_STATUS_LCD_READY);
}

void bsp_board_lcd_on(bsp_board_t *board) {
    ESP_ERROR_CHECK(gpio_set_level(LCD_BG_PIN, 1));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(board->lcd_panel, true));
}

void bsp_board_lcd_off(bsp_board_t *board) {
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(board->lcd_panel, false));
    ESP_ERROR_CHECK(gpio_set_level(LCD_BG_PIN, 0));
}
