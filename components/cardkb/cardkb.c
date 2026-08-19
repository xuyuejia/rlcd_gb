/*
 * cardkb.c — M5Stack CardKB v1.1 键盘驱动实现
 *
 * I2C 总线与板载传感器共享（GPIO13/14），使用 ESP-IDF 新 I2C 驱动
 * （i2c_master_bus）。板载无外部上拉，开启 ESP32 内部上拉；
 * CardKB 自身 I2C 上拉（接 3.3V）会增强信号。
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/i2c_master.h"

#include "cardkb.h"

static const char *TAG = "cardkb";

/* ⚠️ 重要：选 GPIO 必须避开板载已占用引脚！已验证：
 *   GPIO13/14 = 板载 I2C（ES8311/ES7210/SHTC3/PCF85063）→ 初始化即干扰 LCD
 *   GPIO16   = I2S0_MCLK（ES8311 音频时钟）→ 初始化即干扰 LCD
 *   板上实际排针 = P1（2x8=16针），无 GPIO47/48！可用空闲 GPIO：
 *   GPIO1(P1-7)/GPIO2(P1-9) = 完全空闲（无板载连接）✅ 当前使用
 *   GPIO0/GPIO3 = strapping 引脚勿用；GPIO17/18 = 板载按键；43/44 = UART0
 * CardKB 接 GPIO2(SDA)/GPIO1(SCL)，第二路 I2C，物理隔离。 */
#define CARDKB_SDA_PIN   2
#define CARDKB_SCL_PIN   1
#define CARDKB_I2C_PORT  I2C_NUM_1
#define CARDKB_CLK_HZ    (100 * 1000)

static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;

esp_err_t cardkb_init(void)
{
    if (s_dev != NULL) {
        return ESP_OK;   /* 已初始化 */
    }

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = CARDKB_I2C_PORT,
        .sda_io_num = CARDKB_SDA_PIN,
        .scl_io_num = CARDKB_SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = {
            .enable_internal_pullup = true,   /* 板载无外部上拉，用内部上拉 */
        },
    };
    esp_err_t ret = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 探测 0x5F 是否存在（CardKB 上电启动需要时间，重试 5 次） */
    ret = ESP_ERR_TIMEOUT;
    for (int i = 0; i < 5 && ret != ESP_OK; i++) {
        ret = i2c_master_probe(s_bus, CARDKB_I2C_ADDR, pdMS_TO_TICKS(100));
        if (ret != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "CardKB not found at 0x%02X (check 3.3V/GND/SDA/SCL wiring)",
                 CARDKB_I2C_ADDR);
        return ESP_ERR_NOT_FOUND;   /* 保留 bus 供诊断扫描 */
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CARDKB_I2C_ADDR,
        .scl_speed_hz = CARDKB_CLK_HZ,
    };
    ret = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "i2c_master_bus_add_device failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "CardKB ready (0x%02X, 3.3V safe wiring)", CARDKB_I2C_ADDR);
    return ESP_OK;
}

uint8_t cardkb_read_key(void)
{
    uint8_t key = 0;
    cardkb_read_key_ex(&key);
    return key;
}

esp_err_t cardkb_read_key_ex(uint8_t *key)
{
    if (s_dev == NULL || key == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    *key = 0;
    /* CardKB 协议：requestFrom(0x5F, 1) 纯读 1 字节。
     * 固件无 onReceive（不响应写），故不做写寄存器重试（避免多余总线活动干扰 LCD）。
     * 无按键时固件 requestEvent 不写数据 → NACK/超时，属正常。 */
    return i2c_master_receive(s_dev, key, 1, pdMS_TO_TICKS(5));
}

int cardkb_scan_bus(uint8_t *addrs, int max)
{
    if (s_bus == NULL || addrs == NULL || max <= 0) {
        return -1;
    }
    int n = 0;
    for (uint8_t a = 0x08; a <= 0x77 && n < max; a++) {
        if (i2c_master_probe(s_bus, a, pdMS_TO_TICKS(20)) == ESP_OK) {
            addrs[n++] = a;
        }
    }
    return n;
}

esp_err_t cardkb_i2c_read_reg(uint8_t dev_addr, uint8_t reg, uint8_t *out)
{
    if (s_bus == NULL || out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = dev_addr,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t dev;
    esp_err_t ret = i2c_master_bus_add_device(s_bus, &cfg, &dev);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = i2c_master_transmit_receive(dev, &reg, 1, out, 1, pdMS_TO_TICKS(50));
    i2c_master_bus_rm_device(dev);
    return ret;
}
