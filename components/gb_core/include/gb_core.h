/*
 * gb_core.h — Peanut-GB 模拟器核心对外 API（Pico-GB 移植）
 *
 * 显示管线：模拟帧 → lcd_draw_line 行回调 → 2x 放大 + Bayer 抖动 → ST7305。
 * 注意：peanut_gb.h 为 header-only 全实现，仅 gb_engine.c 可包含。
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 从 TF 卡（VFS 已挂载 /sdcard）加载 ROM 到 PSRAM
 * @param path 如 "/sdcard/xxx.gb"
 */
esp_err_t gb_core_load_rom(const char *path);

/**
 * @brief 启动模拟任务（创建专用 FreeRTOS 任务，运行主循环，不返回）
 * @note 需先调用 gb_core_load_rom()
 */
void gb_core_start(void);

/* ---- GB 输入位掩码（与 peanut_gb JOYPAD_* 一致） ---- */
#define GB_INPUT_A       0x01
#define GB_INPUT_B       0x02
#define GB_INPUT_SELECT  0x04
#define GB_INPUT_START   0x08
#define GB_INPUT_RIGHT   0x10
#define GB_INPUT_LEFT    0x20
#define GB_INPUT_UP      0x40
#define GB_INPUT_DOWN    0x80

/**
 * @brief 设置 GB 按键状态（M6 无线键盘输入）
 * @param joypad  GB_INPUT_* 位掩码组合
 * @param pressed true=按下 false=释放
 * @note 可随时从任意任务调用（内部为原子位操作）
 */
void gb_core_set_joypad(uint8_t joypad, bool pressed);

/**
 * @brief 整体设置 GB 按键状态（状态快照，用于无线键盘丢包自愈）
 * @param joypad_mask GB_INPUT_* 位掩码，1=按下
 */
void gb_core_set_joypad_state(uint8_t joypad_mask);

/**
 * @brief 停止模拟（软返回菜单用，停止 gb_emu 任务）
 * @note 调用后 gb_emu 任务自行退出；再次 gb_core_start() 可重新启动
 */
void gb_core_stop(void);

#ifdef __cplusplus
}
#endif
