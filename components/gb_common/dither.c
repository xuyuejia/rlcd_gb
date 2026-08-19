/*
 * dither.c — 4 灰阶 -> 1bit 有序抖动（Bayer 8x8）
 */
#include "dither.h"

/* 8x8 Bayer 矩阵（值 0..63，用于阈值比较） */
static const uint8_t s_bayer8[8][8] = {
    {  0, 32,  8, 40,  2, 34, 10, 42 },
    { 48, 16, 56, 24, 50, 18, 58, 26 },
    { 12, 44,  4, 36, 14, 46,  6, 38 },
    { 60, 28, 52, 20, 62, 30, 54, 22 },
    {  3, 35, 11, 43,  1, 33,  9, 41 },
    { 51, 19, 59, 27, 49, 17, 57, 25 },
    { 15, 47,  7, 39, 13, 45,  5, 37 },
    { 63, 31, 55, 23, 61, 29, 53, 21 },
};

uint8_t gb_dither_pixel(uint8_t gray, uint8_t x, uint8_t y)
{
    if (gray >= 4) {
        gray = 3;
    }
    if (gray == 0) {
        return 0;   /* 最亮 -> 全白 */
    }
    if (gray == 3) {
        return 1;   /* 最暗 -> 全黑 */
    }
    /* 中间灰阶用阈值比较：
     * gray=1 -> 阈值 ~21 (约 1/3 黑)
     * gray=2 -> 阈值 ~42 (约 2/3 黑) */
    uint8_t threshold = (uint8_t)((gray * 64u) / 3u);
    uint8_t t = s_bayer8[y & 7][x & 7];
    return (t < threshold) ? 1 : 0;
}
