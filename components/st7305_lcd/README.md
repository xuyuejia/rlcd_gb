# st7305_lcd — ST7305 TIR 反射屏驱动（1bpp 显示管线）

Waveshare ESP32-S3-RLCD-4.2 的 ST7305 TIR 反射屏驱动，含完整的 1bpp 显示管线优化方案。

## 特性
- 400×300 **1bpp** 单色（TIR 反射屏）
- SPI **40MHz** DMA 刷新（整屏 ~1.6ms）
- 全屏/矩形/线条/文字绘制 API
- **游戏简单行缓冲**：`write_game_line` + `display_game`（查表转换，微秒级）
- 帧率寄存器调节（0xB2）

## 关键引脚（本板）
DC=GPIO5, CS=GPIO40, SCK=GPIO11, MOSI=GPIO12, RST=GPIO41, TE=GPIO6（SPI3）

## 性能优化要点（29→60fps 功臣）
1. **DMA 缓冲必须在内部 SRAM**（PSRAM 缓冲性能断崖）
2. 逐像素写 → **行缓冲 memcpy**（19ms → 微秒级）
3. 转换用**查表** `s_conv_lut[4][4][256]`（3.6 → 1.6ms）
4. 位移公式 `sh = 7-2q`（⚠️ 写 `6-2q` 会列错位产生纵向抽线！）

## TIR 面板注意
- 反射屏**大面积黑场有抽线**（硬件固有，官方固件同样）→ 建议**反色显示**（黑底→白底）
- 避免周期整屏刷新（闪烁）→ 只刷新变化区域

## API 速览
```c
esp_err_t st7305_init(void);
void st7305_fill(uint8_t color);            /* 0=黑 1=白 */
void st7305_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t c);
void st7305_hline/vline(...);
void st7305_draw_text_scaled(...);          /* 5x7 字体 + 放大 */
void st7305_draw_text_utf8(...);            /* 中文 */
void st7305_display(void);                  /* 整屏刷新（全屏缓冲） */
void st7305_write_game_line(uint16_t y, const uint8_t *bits40);  /* 游戏行缓冲 */
void st7305_display_game(void);             /* 游戏缓冲查表刷新 */
void st7305_set_frame_rate(uint8_t b2);
```

## 依赖
`driver`（SPI）、`esp_timer`
