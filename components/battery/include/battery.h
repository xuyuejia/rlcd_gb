/*
 * battery.h — 电池电量读取（ADC 电压 → 百分比）
 *
 * 主开发板 (Waveshare S3_RLCD_4_2): GPIO4 = ADC1_CH3，分压 3 倍
 * Cardputer (K132):             GPIO10 = ADC1_CH10，分压 2 倍
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int     gpio;    /* ADC GPIO 号 */
    int     channel; /* ADC1 channel */
    float   ratio;   /* 分压倍率（电池电压 = ADC 电压 × ratio） */
} battery_cfg_t;

/** @brief 初始化 ADC + 校准（幂等） */
esp_err_t battery_init(const battery_cfg_t *cfg);

/** @brief 读取电池电压（V） */
float battery_get_voltage(void);

/** @brief 电池电量百分比 0-100（3.0V=0% / 4.12V=100%） */
uint8_t battery_get_level(void);

/** @brief 充电/满电指示（启发式：电压 ≥ 4.05V 视为充电中或已充满） */
bool battery_is_charging(void);

#ifdef __cplusplus
}
#endif
