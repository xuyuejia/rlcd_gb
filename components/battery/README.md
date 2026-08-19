# battery — 通用锂电池检测组件

基于 ESP32 ADC 的锂电池电压/电量/充电检测，参数化配置，即插即用。

## 特性
- 单次 ADC 采集 → 电压 → 电量百分比（线性映射）
- 充电检测（电压启发式）
- 支持任意 GPIO/ADC 通道/分压比

## 硬件依赖
- 任意 ESP32 系列（内部 ADC）
- 分压电路（本板：GPIO4 = ADC1_CH3，分压 3×）

## API
```c
typedef struct {
    int  gpio;      /* 采样 GPIO */
    int  channel;   /* ADC 通道（如 ADC_CHANNEL_3） */
    float ratio;    /* 分压倍数（3.0 = 三倍分压） */
} battery_cfg_t;

esp_err_t battery_init(const battery_cfg_t *cfg);
float     battery_get_voltage(void);   /* 伏特 */
uint8_t   battery_get_level(void);     /* 0-100% */
bool      battery_is_charging(void);   /* ≥4.05V 启发式 */
```

## 使用示例
```c
battery_init(&(battery_cfg_t){.gpio = 4, .channel = 3, .ratio = 3.0f});
printf("BAT %u%% %s\n", battery_get_level(),
       battery_is_charging() ? "CHG" : "");
```

## 注意
- 电量映射：3.0V=0% / 4.12V=100%（可自行调整）
- 充电检测为电压启发式（≥4.05V），无充电 IC PG 引脚时可用
- ⚠️ ESP32-S3 只支持 `curve_fitting` 校准（无 `line_fitting`）

## 依赖
`driver`、`esp_adc`、`log`
