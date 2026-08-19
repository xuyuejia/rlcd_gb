/*
 * cardkb.h — M5Stack CardKB v1.1 键盘驱动
 *
 * 硬件：Grove PORT.A（GND/VCC/SDA/SCL），I2C 地址 0x5F
 * 安全：VCC 必须接 3.3V（I2C 高电平=3.3V 匹配 ESP32-S3，零烧板风险）
 * 接线：GND→GND, VCC(红)→3.3V, SDA(黄)→GPIO13, SCL(白)→GPIO14
 * 协议：向 0x5F 读 1 字节 = 当前按键键值；无键 = 0
 *      键值：方向 0xB4=左/0xB5=上/0xB6=下/0xB7=右，Enter=0x0D，Tab=0x09
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CARDKB_I2C_ADDR   0x5Fu

/* 方向键键值 */
#define CARDKB_KEY_LEFT   0xB4u
#define CARDKB_KEY_UP     0xB5u
#define CARDKB_KEY_DOWN   0xB6u
#define CARDKB_KEY_RIGHT  0xB7u

/**
 * @brief 初始化 I2C 总线（GPIO13/14，100kHz，内部上拉）+ CardKB 设备
 * @return ESP_OK 成功；ESP_ERR_NOT_FOUND 未检测到 0x5F
 */
esp_err_t cardkb_init(void);

/**
 * @brief 读取一次按键（轮询）
 * @return 键值（0 = 无键），读取失败返回 0
 */
uint8_t cardkb_read_key(void);

/**
 * @brief 读取一次按键并返回 I2C 状态（诊断用）
 * @param key 输出键值（无键 = 0）
 * @return ESP_OK 读取成功；其他 = I2C 错误码
 */
esp_err_t cardkb_read_key_ex(uint8_t *key);

/**
 * @brief 诊断：扫描 I2C 总线上所有有应答的地址（含 0x5F）
 * @param addrs 输出已找到的设备地址数组
 * @param max   数组容量
 * @return 找到的设备数；bus 未初始化返回 -1
 * @note 需先调用 cardkb_init()（即使它返回错误，bus 也会保留）
 */
int cardkb_scan_bus(uint8_t *addrs, int max);

/**
 * @brief 诊断：用同一 I2C 总线读取任意设备单个寄存器（验证 I2C 总线与显示共存）
 * @param dev_addr 设备地址（如 PCF85063=0x51, SHTC3=0x70）
 * @param reg 寄存器地址
 * @param out 输出值
 */
esp_err_t cardkb_i2c_read_reg(uint8_t dev_addr, uint8_t reg, uint8_t *out);

#ifdef __cplusplus
}
#endif
