# gb_core — Peanut-GB 模拟器集成（DMG）

Peanut-GB（header-only Game Boy 模拟器核心）的 ESP-IDF 集成组件，含 minigb_apu 音频。

## 特性
- **60fps 全速**（CPU1 专用任务 + 完整优化链）
- 固定 CPU1（CPU0 留给 WiFi/系统），需关 CPU1 IDLE 看门狗
- 128KB 存档 RAM（PSRAM，支持大存档 ROM）
- 输入注入（ESP-NOW 无线键盘）
- FPS / 电量 / 音量 overlay

## ⚠️ 重要限制
- **纯 DMG（黑白 Game Boy）核心**，不支持 GBC 硬件（无 KEY1/HDMA/双倍分辨率）
- GBC 游戏无法运行 → 本组件只加载 `.gb`

## 架构要点
- `peanut_gb.h` 为 header-only 全实现，**仅 `gb_engine.c` 可包含**（多文件会重复定义）
- `ENABLE_SOUND=1` 时需在 include 前声明 `audio_read/audio_write`（static）
- 显示回调 `lcd_draw_line` → Bayer 抖动 + 反色 + 2× 放大 → ST7305 行缓冲
- 音频：按实际帧耗时累积 `audio_owed_us` → 生成音频（音画同步）

## API
```c
esp_err_t gb_core_load_rom(const char *path);   /* 加载到 PSRAM */
void      gb_core_start(void);                  /* 启动 gb_emu_task(CPU1) */
void      gb_core_stop(void);                   /* 软停止 */
void      gb_core_set_joypad(uint8_t mask, bool pressed);
void      gb_core_set_joypad_state(uint8_t mask);
```

## 依赖
`st7305_lcd`、`gb_common`、`audio_out`、`battery`、`esp_timer`

## 许可
Peanut-GB 为 MIT License（版权头保留于 peanut_gb.h）
