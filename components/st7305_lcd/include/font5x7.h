/*
 * font5x7.h — 5x7 点阵字体表（公开领域，经典 GLCD 字体）
 *
 * 每字符 5 字节 = 5 列 x 7 行，LSB 为顶行。
 * 覆盖 ASCII 0x20..0x7F。
 */
#pragma once

#include <stdint.h>

#define FONT5X7_WIDTH   5
#define FONT5X7_HEIGHT  7

extern const uint8_t font5x7[];
