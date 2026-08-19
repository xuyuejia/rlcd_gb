/*
 * espnow_kb.h — 主开发板 ESP-NOW 无线键盘接收组件
 *
 * 接收 Cardputer 广播的按键事件包，转成 FreeRTOS 队列事件供主任务消费。
 * 包格式（与 Cardputer 端一致）:
 *   [0] magic = 0x5A
 *   [1] type  = 0x01 (按键事件)
 *   [2] key   = 键码（ASCII 或 KB_KEY_* 特殊码）
 *   [3] pressed = 1 按下 / 0 释放
 *   [4] seq   = 序列号
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/* 键码（与 Cardputer kb_scan.h 保持一致） */
#define KB_KEY_NONE      0x00
#define KB_KEY_LEFT      0xB4
#define KB_KEY_UP        0xB5
#define KB_KEY_DOWN      0xB6
#define KB_KEY_RIGHT     0xB7
#define KB_KEY_ENTER     0x0D
#define KB_KEY_TAB       0x09
#define KB_KEY_BACKSPACE 0x08
#define KB_KEY_ESC       0x1B
#define KB_KEY_FN        0xE1
#define KB_KEY_SHIFT     0xE2
#define KB_KEY_CTRL      0xE3
#define KB_KEY_ALT       0xE4
#define KB_KEY_OPT       0xE5

/* GB 按键码（Cardputer 已映射，主开发板直接使用） */
#define GB_KEY_A         0xC1
#define GB_KEY_B         0xC2
#define GB_KEY_START     0xC3
#define GB_KEY_SELECT    0xC4

/* 按键事件类型 */
typedef enum {
    ESPNOW_KB_EVT_KEY = 0,   /* 单键事件（key+pressed） */
    ESPNOW_KB_EVT_STATE = 1, /* 状态快照（gb_mask，整体按键位图） */
} espnow_kb_evt_type_t;

/* 按键事件 */
typedef struct {
    uint8_t type;    /* espnow_kb_evt_type_t */
    uint8_t key;     /* EVT_KEY: 键码 */
    bool    pressed; /* EVT_KEY: true=按下 */
    uint8_t gb_mask; /* EVT_STATE: GB 键位掩码（1=按下，与 GB_INPUT_* 一致） */
} espnow_kb_event_t;

/* 初始化 WiFi + ESP-NOW 接收（广播模式，无需配对 MAC） */
esp_err_t espnow_kb_init(void);

/* 从事件队列取一个按键事件（阻塞 timeout 毫秒） */
esp_err_t espnow_kb_get_event(espnow_kb_event_t *evt, TickType_t timeout);

/* 是否已收到过 Cardputer 的包（连接指示） */
bool espnow_kb_is_linked(void);

/* 距最后一次收到 Cardputer 包已过去的毫秒数（>6000 视为断开；Cardputer 心跳 3s） */
uint32_t espnow_kb_last_rx_age_ms(void);
