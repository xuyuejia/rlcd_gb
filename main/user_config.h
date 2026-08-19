/*
 * user_config.h — 硬件引脚与常量配置
 * Waveshare ESP32-S3-RLCD-4.2
 *
 * 引脚依据 Waveshare 官方 ESP-IDF 例程（07_Audio_Test / 06_SD_Card / display_bsp）。
 */
#pragma once

#include "driver/gpio.h"

/* ============ ST7305 RLCD 屏幕（SPI）============ */
#define LCD_WIDTH       400   /* 横屏 400x300 */
#define LCD_HEIGHT      300

#define RLCD_DC_PIN     GPIO_NUM_5
#define RLCD_CS_PIN     GPIO_NUM_40
#define RLCD_SCK_PIN    GPIO_NUM_11
#define RLCD_MOSI_PIN   GPIO_NUM_12
#define RLCD_RST_PIN    GPIO_NUM_41
#define RLCD_TE_PIN     GPIO_NUM_6

/* ============ I2C 总线（SDA/SCL 共享）============ */
/* 板载: ES8311(0x18) ES7210(0x40) SHTC3(0x70) PCF85063(0x51)
 * 外接: M5Stack CardKB v1.1 (0x5F)
 */
#define I2C_SDA_PIN     GPIO_NUM_13
#define I2C_SCL_PIN     GPIO_NUM_14

/* ============ TF 卡（SDMMC 1-bit，官方验证）============ */
#define SD_CLK_PIN      GPIO_NUM_38
#define SD_CMD_PIN      GPIO_NUM_21
#define SD_D0_PIN       GPIO_NUM_39
#define SD_MOUNT_POINT  "/sdcard"

/* ============ 板载按键 ============ */
#define KEY_BUTTON_PIN  GPIO_NUM_0    /* BOOT（占位，M 阶段核实） */
