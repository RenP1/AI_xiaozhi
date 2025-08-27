#include "bsp_board.h"
// #include "driver/i2c.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev_defaults.h"

static void doorbell_codec_i2c_init(i2c_master_bus_handle_t *i2c_bus_p) {
    i2c_master_bus_config_t i2c_cfg = {
        .i2c_port = I2C_NUM_0,
        .scl_io_num = I2C_SCL_PIN,
        .sda_io_num = I2C_SDA_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_cfg, i2c_bus_p));
}
static void doorbell_codec_i2s_init(i2s_chan_handle_t *rx_handle_p, i2s_chan_handle_t *tx_handle_p) {
    // 创建channel句柄
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear_after_cb = true;
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, tx_handle_p, rx_handle_p));

    // 将channel初始化为标准模式
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(I2S_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_BITS_PER_SAMPLE, I2S_CHANNEL_NUM),
        .gpio_cfg =
            {
                .mclk = I2S_MCK_PIN,
                .bclk = I2S_BCK_PIN,
                .ws = I2S_WS_PIN,
                .dout = I2S_DO_PIN,
                .din = I2S_DI_PIN,
            },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(*rx_handle_p, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(*tx_handle_p, &std_cfg));

    // 使能channel
    ESP_ERROR_CHECK(i2s_channel_enable(*rx_handle_p));
    ESP_ERROR_CHECK(i2s_channel_enable(*tx_handle_p));
}

void bsp_board_codec_init(bsp_board_t *board) {
    i2c_master_bus_handle_t i2c_bus = NULL;
    // 创建控制通道句柄
    doorbell_codec_i2c_init(&i2c_bus);
    audio_codec_i2c_cfg_t i2c_cfg = {
        .bus_handle = i2c_bus,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
    };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    es8311_codec_cfg_t es8311_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = PA_PIN,
        .use_mclk = true,
        .no_dac_ref = true,
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&es8311_cfg);

    // i2s初始化
    i2s_chan_handle_t rx_handle = NULL;
    i2s_chan_handle_t tx_handle = NULL;
    doorbell_codec_i2s_init(&rx_handle, &tx_handle);

    // 创建数据通道句柄
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = I2S_NUM_0,
        .rx_handle = rx_handle,
        .tx_handle = tx_handle,
    };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);

    // 获取音频设备句柄
    esp_codec_dev_cfg_t codec_dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT,
        .codec_if = codec_if, // 控制通道
        .data_if = data_if,   // 数据通道
    };
    board->codec_dev = esp_codec_dev_new(&codec_dev_cfg);
    assert(board->codec_dev);
    xEventGroupSetBits(board->board_status, BOARD_STATUS_CODEC_READY);
}

void bsp_board_codec_open(bsp_board_t *board) {
    esp_codec_dev_sample_info_t sample_info = {
        .bits_per_sample = I2S_BITS_PER_SAMPLE,
        .sample_rate = I2S_SAMPLE_RATE,
        .channel = I2S_CHANNEL_NUM,
    };
    ESP_ERROR_CHECK(esp_codec_dev_open(board->codec_dev, &sample_info));

    // 设置音量和增益
    ESP_ERROR_CHECK(esp_codec_dev_set_out_vol(board->codec_dev, 60));
    ESP_ERROR_CHECK(esp_codec_dev_set_in_gain(board->codec_dev, 20));
}
