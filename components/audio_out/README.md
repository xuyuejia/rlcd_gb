# audio_out — I2S + Codec 音频输出（生产者-消费者模式）

通用 ESP32 音频输出组件：I2S + 音频 Codec（如 ES8311），
**环形缓冲 + 独立任务**解耦，提供音量/静音/NVS 持久化。

## 特性
- 32kHz / 16bit / 立体声（可配置）
- **非阻塞写入**：推入环形缓冲即返回，满则丢弃
- 独立消费任务（CPU0），模拟器不被音频拖慢
- 音量 0-100 + **NVS 持久化**（重启保留）
- 静音：写 0 保持数据流（无嗡嗡声）
- `stop`/`resume` 用于整机静音/恢复

## API
```c
esp_err_t audio_out_init(void);                       /* I2S + Codec + NVS 恢复音量 */
esp_err_t audio_out_write(const void *data, size_t size);  /* 非阻塞 */
esp_err_t audio_out_set_volume(int vol);              /* 0-100，写硬件 + NVS */
int       audio_out_get_volume(void);
void      audio_out_set_muted(bool m);  bool audio_out_is_muted(void);
void      audio_out_stop(void);   /* 清缓冲 + 停 I2S */
void      audio_out_resume(void);  /* 重启用 + 恢复音量 */
```

## 使用示例
```c
audio_out_init();
/* 模拟循环中： */
audio_out_write(pcm_buf, pcm_bytes);   /* 非阻塞，绝不阻塞游戏 */
```

## 设计要点（重要）
1. **绝不阻塞写入**：I2S 阻塞写会锁死生产者（实测模拟器 30fps）
2. **静音写 0 而非跳过**：跳过写入 → FIFO 空 → DMA 重复数据 = 嗡嗡声
3. **不要调 `esp_codec_dev_set_out_mute()`**：其 read-modify-write 寄存器有风险
   （曾致开机花屏），软件静音更可控
4. 环形缓冲 32KB（约 15 帧音频），满则丢（音频不被拖慢）

## 配置
- I2S 引脚、Codec 地址、采样率：见文件头部宏定义
- 依赖 `espressif/esp_codec_dev`（idf_component.yml）

## 依赖
`driver`、`esp_driver_i2s`、`esp_driver_i2c`、`esp_codec_dev`、`nvs_flash`
