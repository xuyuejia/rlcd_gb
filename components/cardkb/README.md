# cardkb — I2C CardKB 键盘驱动（已停用，保留参考）

> ⚠️ **DEPRECATED**：本项目已改用 **ESP-NOW 无线键盘（Cardputer）**，此组件仅作参考保留。

## 为什么停用（重要教训）
- CardKB（ATmega328P 16MHz）设计供电 5V，3.3V 下**超规格**运行
- 3.3V 供电时 I2C 时序异常（读不到键值）
- 连接时干扰 LCD（电气兼容问题，详见 docs/项目经验总结.md 3.x）
- 改用 Cardputer + ESP-NOW 后彻底解决

## 保留价值
- I2C 总线扫描示例（`cardkb_scan_bus`）
- 了解"外设电气不匹配"的典型场景
