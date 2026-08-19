# espnow_kb — ESP-NOW 无线输入接收端

ESP-NOW 无线键盘/状态同步**接收端**组件（配合 Cardputer 的 `espnow_tx` 发送端）。

## 特性
- 广播接收，无需配对 MAC
- 按键事件 + 状态快照（丢包自愈）
- **实时连接检测**（最后收包时间）
- 队列解耦（收包回调 → 队列 → 应用任务）

## 协议（与发送端一致）
| 包 | 结构 |
|----|------|
| 按键事件 0x01 | `{0x5A, 0x01, key, pressed, seq}` |
| 状态快照 0x02 | `{0x5A, 0x02, gb_mask, seq}` |
| 复位 | `key=0xFE` → 应用层 `esp_restart()` |

## API
```c
esp_err_t espnow_kb_init(void);
esp_err_t espnow_kb_get_event(espnow_kb_event_t *evt, TickType_t timeout);
bool      espnow_kb_is_linked(void);
uint32_t  espnow_kb_last_rx_age_ms(void);  /* 距最后收包毫秒数 */
```

## 使用示例
```c
espnow_kb_init();
for (;;) {
    espnow_kb_event_t evt;
    if (espnow_kb_get_event(&evt, pdMS_TO_TICKS(100)) == ESP_OK) {
        if (evt.type == ESPNOW_KB_EVT_STATE) {
            set_input(evt.gb_mask);      /* 整体替换，丢包自愈 */
        } else if (evt.key == 0xFE) {
            esp_restart();
        }
    }
    /* 连接检测：age > 12000ms 视为断开 */
}
```

## 发送端配对组件
- 发送端：`espnow_tx`（见 `esp32-common-components/espnow_tx`）

## 依赖
`esp_wifi`、`nvs_flash`、`freertos`、`esp_timer`
