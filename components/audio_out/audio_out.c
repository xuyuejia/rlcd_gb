/*
 * audio_out.c — I2S + ES8311 音频输出（基于 espressif esp_codec_dev 组件）
 *
 * 参考：Waveshare ESP32-S3-RLCD-4.2 官方 XiaoZhi 例程（同款板同款 codec）。
 * 输出：16bit / 32000Hz / 立体声交织（I2S Philips 标准模式）。
 */
#include <string.h>
#include "esp_log.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/ringbuf.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "es8311_codec.h"
#include "nvs_flash.h"

#include "audio_out.h"

static const char *TAG = "audio_out";

/* ---- 音量 NVS 持久化（复位/重启后保留上次音量设置） ---- */
#define AUDIO_NVS_NS   "audio"
#define AUDIO_NVS_VOL  "volume"

/* ---- Waveshare S3_RLCD_4_2 音频引脚（官方配置） ---- */
#define AUDIO_I2C_PORT      I2C_NUM_0
#define AUDIO_I2C_SDA       GPIO_NUM_13
#define AUDIO_I2C_SCL       GPIO_NUM_14
#define AUDIO_ES8311_ADDR   ES8311_CODEC_DEFAULT_ADDR   /* 0x30，8 位地址（组件内右移 1 位） */

#define AUDIO_I2S_NUM       I2S_NUM_0
#define AUDIO_I2S_MCLK      GPIO_NUM_16
#define AUDIO_I2S_BCLK      GPIO_NUM_9
#define AUDIO_I2S_WS        GPIO_NUM_45
#define AUDIO_I2S_DOUT      GPIO_NUM_8
#define AUDIO_PA_PIN        GPIO_NUM_46

#define AUDIO_SAMPLE_RATE   32000

/* 音频环形缓冲：~15 帧（每帧 ~2KB），吸收模拟器生成速率与 I2S 消费速率波动 */
#define AUDIO_RB_SIZE       (32 * 1024)
#define AUDIO_TASK_PRIO     6   /* 高于 gb_emu(5)，及时消费避免缓冲溢出 */
#define AUDIO_TASK_STACK    4096

static i2s_chan_handle_t s_tx_handle = NULL;
static const audio_codec_data_if_t *s_data_if = NULL;
static const audio_codec_ctrl_if_t *s_ctrl_if = NULL;
static esp_codec_dev_handle_t s_dev = NULL;
static RingbufHandle_t s_rb = NULL;
static volatile int  s_volume = 60;
static volatile bool s_muted = false;

/* 音频消费任务：从环形缓冲取数据并阻塞写入 I2S（DMA 满时挂起等待，
 * 不阻塞模拟器）。缓冲空时静音等待（游戏慢放时声音同步暂停而非断续）。
 * 静音：不跳过写入，而是改写为全 0 再写入——保持 I2S 数据流畅通。
 * （若跳过写入，I2S FIFO 耗尽后 DMA 可能重复最后数据，ES8311 持续
 *   输出卡死的低频波形 = "嗡嗡嗡"） */
static void audio_task(void *arg)
{
    (void)arg;
    while (1) {
        size_t sz = 0;
        uint8_t *item = xRingbufferReceive(s_rb, &sz, portMAX_DELAY);
        if (item != NULL && sz > 0) {
            if (!s_muted) {
                esp_codec_dev_write(s_dev, item, sz);
            } else {
                memset(item, 0, sz);
                esp_codec_dev_write(s_dev, item, sz);
            }
            vRingbufferReturnItem(s_rb, item);
        }
    }
}

esp_err_t audio_out_init(void)
{
    if (s_dev != NULL) {
        return ESP_OK;              /* 幂等 */
    }

    /* ---- I2C 主总线（板载 GPIO13/14） ---- */
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = AUDIO_I2C_PORT,
        .sda_io_num = AUDIO_I2C_SDA,
        .scl_io_num = AUDIO_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus_handle = NULL;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus_handle), TAG, "i2c bus");

    /* ---- I2S TX 通道（MCLK 由 ESP32 生成，ES8311 从模式） ---- */
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(AUDIO_I2S_NUM, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = 240;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, &s_tx_handle, NULL), TAG, "i2s chan");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = AUDIO_I2S_MCLK,
            .bclk = AUDIO_I2S_BCLK,
            .ws   = AUDIO_I2S_WS,
            .dout = AUDIO_I2S_DOUT,
            .din  = -1,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_tx_handle, &std_cfg), TAG, "i2s std");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_tx_handle), TAG, "i2s enable");

    /* ---- codec 数据/控制/GPIO 接口 ---- */
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = AUDIO_I2S_NUM,
        .rx_handle = NULL,
        .tx_handle = s_tx_handle,
    };
    s_data_if = audio_codec_new_i2s_data(&i2s_cfg);
    ESP_RETURN_ON_FALSE(s_data_if != NULL, ESP_ERR_NO_MEM, TAG, "new i2s data_if");

    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = AUDIO_I2C_PORT,
        .addr = AUDIO_ES8311_ADDR,
        .bus_handle = bus_handle,
        .clock_speed_hz = 400000,
    };
    s_ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    ESP_RETURN_ON_FALSE(s_ctrl_if != NULL, ESP_ERR_NO_MEM, TAG, "new i2c ctrl_if");

    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    ESP_RETURN_ON_FALSE(gpio_if != NULL, ESP_ERR_NO_MEM, TAG, "new gpio_if");

    /* ---- ES8311 codec ---- */
    es8311_codec_cfg_t codec_cfg = {
        .ctrl_if = s_ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = AUDIO_PA_PIN,
        .use_mclk = true,
        .hw_gain = {
            .pa_voltage = 5.0f,
            .codec_dac_voltage = 3.3f,
        },
        .pa_reverted = false,
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&codec_cfg);
    ESP_RETURN_ON_FALSE(codec_if != NULL, ESP_ERR_NO_MEM, TAG, "es8311 codec new");

    /* ---- 打开输出 ---- */
    esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = codec_if,
        .data_if = s_data_if,
    };
    s_dev = esp_codec_dev_new(&dev_cfg);
    ESP_RETURN_ON_FALSE(s_dev != NULL, ESP_ERR_NO_MEM, TAG, "codec dev new");

    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = 16,
        .channel = 2,               /* minigb_apu 输出立体声交织 */
        .channel_mask = 0,
        .sample_rate = AUDIO_SAMPLE_RATE,
        .mclk_multiple = 0,
    };
    ESP_RETURN_ON_ERROR(esp_codec_dev_open(s_dev, &fs), TAG, "codec open");

    /* 恢复上次音量（NVS 持久化：复位/重启后保留设置）。
     * 注意：只恢复音量，不碰静音（set_out_mute 的 read-modify-write
     * 曾导致开机异常，且静音跨重启恢复易让用户误以为故障）。 */
    esp_err_t nvs_err = nvs_flash_init();   /* 幂等，espnow_kb 也会调用 */
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    nvs_handle_t nvs;
    if (nvs_open(AUDIO_NVS_NS, NVS_READWRITE, &nvs) == ESP_OK) {
        int32_t vol = 0;
        if (nvs_get_i32(nvs, AUDIO_NVS_VOL, &vol) == ESP_OK && vol >= 0 && vol <= 100) {
            s_volume = (int)vol;
        }
        nvs_close(nvs);
    }
    esp_codec_dev_set_out_vol(s_dev, s_volume);

    /* 音频环形缓冲 + 消费任务 */
    s_rb = xRingbufferCreate(AUDIO_RB_SIZE, RINGBUF_TYPE_BYTEBUF);
    ESP_RETURN_ON_FALSE(s_rb != NULL, ESP_ERR_NO_MEM, TAG, "ringbuf");
    xTaskCreatePinnedToCore(audio_task, "audio", AUDIO_TASK_STACK, NULL,
                            AUDIO_TASK_PRIO, NULL, 0);

    ESP_LOGI(TAG, "audio out ready: %d Hz, ES8311 @0x%02X, PA=GPIO%d (async)",
             AUDIO_SAMPLE_RATE, AUDIO_ES8311_ADDR, AUDIO_PA_PIN);
    return ESP_OK;
}

/* 非阻塞写入：推入环形缓冲，满则丢弃（游戏不被音频拖慢；
 * 缓冲空时由 audio_task 静音等待）。 */
esp_err_t audio_out_write(const void *data, size_t size)
{
    if (s_rb == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return xRingbufferSend(s_rb, data, size, 0) == pdTRUE ? ESP_OK
                                                          : ESP_ERR_TIMEOUT;
}

esp_err_t audio_out_set_volume(int volume)
{
    if (volume < 0) {
        volume = 0;
    }
    if (volume > 100) {
        volume = 100;
    }
    s_volume = volume;
    /* 持久化到 NVS（失败不影响播放） */
    nvs_handle_t nvs;
    if (nvs_open(AUDIO_NVS_NS, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_i32(nvs, AUDIO_NVS_VOL, s_volume);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (s_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_codec_dev_set_out_vol(s_dev, volume);
}

int audio_out_get_volume(void)
{
    return s_volume;
}

void audio_out_set_muted(bool muted)
{
    s_muted = muted;
}

bool audio_out_is_muted(void)
{
    return s_muted;
}

/* 复位/回菜单前调用：清空缓冲、停 I2S（无输出）→ 彻底静音 */
void audio_out_stop(void)
{
    if (s_rb != NULL) {
        /* 逐个取出并归还，清空残留音频（无 xRingbufferReset API） */
        size_t sz = 0;
        uint8_t *item;
        while ((item = xRingbufferReceive(s_rb, &sz, 0)) != NULL) {
            vRingbufferReturnItem(s_rb, item);
        }
    }
    if (s_tx_handle != NULL) {
        i2s_channel_disable(s_tx_handle);
    }
}

/* 回菜单后再进游戏：重新启用 I2S，恢复声音。
 * 重新应用音量：I2S 停启（audio_out_stop）期间 codec 内部
 * 音量寄存器可能丢失，用软件保存的 s_volume 强制恢复。 */
void audio_out_resume(void)
{
    if (s_tx_handle != NULL) {
        i2s_channel_enable(s_tx_handle);
    }
    if (s_dev != NULL) {
        esp_codec_dev_set_out_vol(s_dev, s_volume);
    }
}

void audio_out_deinit(void)
{
    if (s_rb != NULL) {
        vRingbufferDelete(s_rb);
        s_rb = NULL;
    }
    if (s_dev != NULL) {
        esp_codec_dev_close(s_dev);
        esp_codec_dev_delete(s_dev);
        s_dev = NULL;
    }
    if (s_tx_handle != NULL) {
        i2s_channel_disable(s_tx_handle);
        i2s_del_channel(s_tx_handle);
        s_tx_handle = NULL;
    }
}
