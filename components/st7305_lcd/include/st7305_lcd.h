/*
 * st7305_lcd.h — ST7305 全反射黑白屏驱动（Waveshare ESP32-S3-RLCD-4.2）
 *
 * 横屏 400x300，1bpp（每字节 8 像素），整屏缓冲 15000B 于 PSRAM。
 * 移植自 Waveshare 官方 display_bsp.cpp（C++ → C）。
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ST7305_WIDTH   400
#define ST7305_HEIGHT  300

/* 颜色常量（1bpp） */
#define ST7305_BLACK   0u
#define ST7305_WHITE   0xffu

/**
 * @brief 初始化 SPI 总线 + LCD IO + ST7305 初始化序列
 * @return ESP_OK 成功
 */
esp_err_t st7305_init(void);

/**
 * @brief 全屏填充（仅改缓冲，需 st7305_display 刷新）
 * @param color ST7305_BLACK 或 ST7305_WHITE
 */
void st7305_fill(uint8_t color);

/** @brief 设置单个像素（横屏 1bpp 映射，写缓冲） */
void st7305_set_pixel(uint16_t x, uint16_t y, uint8_t color);

/** @brief 写一行打包 1bpp 像素到帧缓冲（用于 GB 2x 放大行 blit）
 * @param y    屏幕行号
 * @param x0   起始列
 * @param bits 打包位（bit0=最左像素），每字节 8 像素
 * @param n    像素数
 */
void st7305_write_mono_line(uint16_t y, uint16_t x0, const uint8_t *bits, uint16_t n);

/** @brief 写 40 字节打包像素到「游戏简单行缓冲」（行宽 400px=50B，从 x=40 起）
 * @param y     屏幕行号（绝对）
 * @param bits40 40 字节（320 像素 2x 放大打包）
 * @note 简单行布局便于 memcpy 高速写入；由 st7305_display_game() 统一转换刷新
 */
void st7305_write_game_line(uint16_t y, const uint8_t *bits40);

/** @brief 将「游戏简单行缓冲」转换为 ST7305 硬件布局（2列×4行交织）并整屏刷新 */
void st7305_display_game(void);

/** @brief 在游戏简单行缓冲中填充矩形（x/y 为屏幕绝对坐标） */
void st7305_fill_rect_game(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color);

/** @brief 在游戏简单行缓冲中绘制放大文本（ASCII，x/y 为屏幕绝对坐标） */
void st7305_draw_text_game(uint16_t x, uint16_t y, const char *str, uint8_t color, uint8_t scale);

/** @brief 水平线 */
void st7305_hline(uint16_t x, uint16_t y, uint16_t len, uint8_t color);

/** @brief 垂直线 */
void st7305_vline(uint16_t x, uint16_t y, uint16_t len, uint8_t color);

/** @brief 填充矩形 */
void st7305_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color);

/** @brief 绘制 5x7 字符（ASCII 0x20-0x7F，其他显示为 '?'） */
void st7305_draw_char(uint16_t x, uint16_t y, char ch, uint8_t color);

/** @brief 绘制 5x7 文本（逐字符，无换行处理） */
void st7305_draw_text(uint16_t x, uint16_t y, const char *str, uint8_t color);

/** @brief 绘制放大倍数的 5x7 字符（每个像素画 scale x scale 块） */
void st7305_draw_char_scaled(uint16_t x, uint16_t y, char ch, uint8_t color, uint8_t scale);

/** @brief 绘制放大倍数的 5x7 文本 */
void st7305_draw_text_scaled(uint16_t x, uint16_t y, const char *str, uint8_t color, uint8_t scale);

/**
 * @brief 绘制 UTF-8 文本（混合 ASCII 5x7 + 简体中文 16x16，GB2312 字库）
 * @param scale 放大倍数（中文 16x16 * scale，ASCII 5x7 * scale）
 * @note 未收录汉字显示为实心方块占位
 */
void st7305_draw_text_utf8(uint16_t x, uint16_t y, const char *str, uint8_t color, uint8_t scale);

/** @brief 整屏刷新到 LCD（DMA 发送 15000B 缓冲） */
void st7305_display(void);

/** @brief 返回最近一次整屏刷新的耗时（微秒，用于 SPI 时钟标定） */
uint32_t st7305_last_refresh_us(void);

/** @brief 当前 SPI 时钟（Hz） */
uint32_t st7305_get_spi_clk_hz(void);

/**
 * @brief 运行时设置帧率寄存器 0xB2（抽线/残影诊断）
 * @param v 取值参考：0x12=U8G2 官方 300x400 调校值、0x05=官方出厂固件、0x02=Waveshare 例程默认
 */
void st7305_set_frame_rate(uint8_t v);

#ifdef __cplusplus
}
#endif
