/*
 * audio_out.h — 音频输出（I2S + ES8311 codec，Waveshare ESP32-S3-RLCD-4.2）
 *
 * 硬件（官方 S3_RLCD_4_2 配置）：
 *   I2C:  SDA=GPIO13 SCL=GPIO14（ES8311 @ 0x18）
 *   I2S:  MCLK=GPIO16 BCLK=GPIO9 WS=GPIO45 DOUT=GPIO8
 *   PA:   GPIO46（功放使能）
 *
 * 播放格式：16bit / 32000Hz / 立体声交织（与 minigb_apu 输出一致）。
 */
#pragma once

#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 I2C、I2S、ES8311 codec（幂等：可重复调用）
 */
esp_err_t audio_out_init(void);

/**
 * @brief 阻塞播放一段 PCM（int16 立体声交织）
 * @param data PCM 数据
 * @param size 字节数（须为 4 的倍数）
 * @note 非阻塞：推入内部环形缓冲即返回；缓冲满时丢弃返回 ESP_ERR_TIMEOUT，
 *       由独立 audio 任务写入 I2S（模拟器不被音频拖慢）。
 */
esp_err_t audio_out_write(const void *data, size_t size);

/**
 * @brief 设置输出音量
 * @param volume 0-100
 */
esp_err_t audio_out_set_volume(int volume);

/** @brief 获取当前音量 (0-100) */
int audio_out_get_volume(void);

/** @brief 一键静音/取消静音（audio_task 跳过写入，不占用音量值） */
void audio_out_set_muted(bool muted);

/** @brief 是否静音 */
bool audio_out_is_muted(void);

/**
 * @brief 立即静音并停止音频（复位/回菜单前调用，防止 I2S 持续输出嗡鸣）
 */
void audio_out_stop(void);

/**
 * @brief 重新启用音频输出（回菜单后再进游戏时调用，恢复声音）
 */
void audio_out_resume(void);

/**
 * @brief 关闭并释放音频资源
 */
void audio_out_deinit(void);

#ifdef __cplusplus
}
#endif
