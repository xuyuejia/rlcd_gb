/*
 * dither.h — 4 灰阶 -> 1bit 有序抖动（Bayer）
 *
 * 纯 C，无 ESP-IDF 依赖，可被固件与 host 单测共用。
 * Game Boy 产生 4 级灰阶（0..3），ST7305 为 1bpp 黑白，
 * 用 8x8 Bayer 有序抖动近似灰阶。
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 将 4 灰阶像素映射为 1bit 黑白（Bayer 8x8 抖动）
 * @param gray 0..3（0=白/最亮，3=黑/最暗；按 DMG 惯例）
 * @param x    屏幕坐标 x（低 3 位用于抖动矩阵）
 * @param y    屏幕坐标 y
 * @return 0 或 1（0=白，1=黑）
 */
uint8_t gb_dither_pixel(uint8_t gray, uint8_t x, uint8_t y);

#ifdef __cplusplus
}
#endif
