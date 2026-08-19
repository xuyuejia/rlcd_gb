# rlcd_gb — ESP32-S3 掌上 Game Boy 模拟器

<div align="center">

把 **Game Boy (DMG) 模拟器**移植到 **Waveshare ESP32-S3-RLCD-4.2** 开发板（TIR 反射屏），
用 **M5Stack Cardputer** 做无线键盘，实现在黑白屏幕上流畅玩 GB 游戏。

**60fps 全速 · 板载扬声器 · 无线控制 · 热插拔 TF 卡 · 完整中文文档**

</div>

---

## ✨ 功能特性

| 类别 | 特性 |
|------|------|
| 🎮 **模拟器** | Peanut-GB 核心（DMG），**60fps 全速**（CPU1 专用任务 + 性能优化） |
| 🔊 **音频** | ES8311 + I2S 32kHz 立体声，minigb_apu 芯片级仿真，**音量 ±5 精确调节 + 一键静音**，音量设置 **NVS 持久化**（重启保留） |
| 🖥️ **显示** | ST7305 TIR 反射屏 400×300 1bpp，**Bayer 抖动灰阶 + 反色显示**（规避 TIR 黑场抽线），2× 放大居中 |
| ⌨️ **无线键盘** | M5Stack Cardputer 经 **ESP-NOW** 无线控制（方向 + A/B + START/SELECT），**心跳连接检测 + 丢包自愈** |
| 📁 **ROM 管理** | TF 卡 **目录浏览**（A 进入 / B 返回 / 位置记忆 / 分页），支持子文件夹，`.gb` 格式 |
| 🔌 **热插拔** | TF 卡**拔卡提示 / 插卡自动恢复**（无需重启），无卡开机自动等待 |
| 🔋 **电源** | 双端**电量显示 + 充电指示**（电压启发式） |
| 🎛️ **系统** | 板载按键（返回菜单 / 一键静音）、图形测试模式、console 诊断命令 |

## 🖥️ 硬件需求

| 硬件 | 说明 |
|------|------|
| **主开发板** | Waveshare ESP32-S3-RLCD-4.2（ESP32-S3-WROOM-1-N16R8：16MB Flash + 8MB PSRAM） |
| **键盘** | M5Stack Cardputer（ESP32-S3，ESP-NOW 发送端） |
| **存储** | 任意 TF 卡（FAT32），放 `.gb` 游戏 ROM |
| **工具链** | ESP-IDF v5.4（Windows / Linux / macOS 均可） |

> ⚠️ 本机为 **DMG（Game Boy 黑白）模拟器**，不支持 GBC 彩色游戏（核心限制，详见 [docs/代码说明.md](docs/代码说明.md)）。

## 🚀 快速上手

### 1. 准备 TF 卡
```text
TF 卡（FAT32）/
├── 游戏1.gb
├── 游戏2.gb
└── 子文件夹/
    └── 游戏3.gb
```

### 2. 构建固件
```bash
# 主开发板（ESP-IDF v5.4）
idf.py set-target esp32s3
idf.py build
idf.py -p COM5 flash

# Cardputer（无线键盘端）
cd cardputer_kb
idf.py build
idf.py -p COM17 flash
```

### 3. 开机即玩
1. 主开发板开机 → ROM 菜单（目录浏览）
2. Cardputer 开机 → 自动无线连接
3. 选游戏按 **A** 启动，**B** 返回目录

## 🎮 操作说明

| 按键 | 菜单 | 游戏 |
|------|------|------|
| **A** | 进入文件夹 / 启动游戏 | 游戏 A 键 |
| **B** | 返回上级目录 | 游戏 B 键 |
| **↑↓←→** | 选择 / 翻页 | 游戏方向 |
| **START**（1） | 进入 / 启动 | 开始 |
| **SELECT**（2） | 图形测试模式 | 选择 |
| **`[` / `]`** | 音量 - / + | 音量 - / + |
| **`\`** | 静音切换 | 静音切换 |
| **`=`** | 整机复位 | 整机复位 |
| **板载左键** | — | 返回菜单 |
| **板载右键** | — | 静音切换 |

## 📂 目录结构

```
rlcd_gb/
├── main/                  # 应用入口：菜单 / 输入 / 热插拔 / 状态栏
├── components/
│   ├── gb_core/           # Peanut-GB 模拟器核心 + minigb_apu
│   ├── st7305_lcd/        # ST7305 反射屏驱动（1bpp 显示管线）
│   ├── audio_out/         # I2S + ES8311 音频输出（环形缓冲/音量/静音）
│   ├── espnow_kb/         # ESP-NOW 无线键盘接收
│   ├── battery/           # 锂电池检测（电压/电量/充电）
│   ├── tfcard/            # TF 卡挂载 / 目录浏览 / 热插拔
│   ├── gb_common/         # 公共字体/绘制工具
│   ├── selftest/          # 设备自检框架
│   └── cardkb/            # I2C CardKB（已停用，保留参考）
├── docs/                  # 完整中文文档
└── tests/host/            # host 单元测试
```

## 📚 文档

| 文档 | 内容 |
|------|------|
| [docs/代码说明.md](docs/代码说明.md) | 架构、启动流程、组件 API、关键实现详解 |
| [docs/开发履历.md](docs/开发履历.md) | 开发里程碑时间线与决策记录 |
| [docs/项目经验总结.md](docs/项目经验总结.md) | 踩坑记录与可复用经验 |
| [docs/实操指导.md](docs/实操指导.md) | 环境搭建、构建烧录、调试、FAQ |
| [docs/PLAN.md](docs/PLAN.md) | 项目收尾规划 |

## 🧩 可复用组件库

通用 ESP32 组件（`battery` / `audio_out` 音频模式 / `espnow` 无线 / `tfcard` 热插拔等）已整理为
**独立可复用库** [esp32-common-components](../esp32-common-components)，供其他项目直接借用。

## 🤝 致谢与许可

- 模拟器核心 [Peanut-GB](https://github.com/deltabeard/Peanut-GB)（MIT License）
- APU 库 [minigb_apu](https://github.com/Dooskington/minigb_apu)（Peanut-GB 官方配套）
- 移植参考 [YouMakeTech/Pico-GB](https://github.com/YouMakeTech/Pico-GB)（GPL-3.0，仅参考）
- 硬件参考 Waveshare ESP32-S3-RLCD-4.2 官方例程

本项目代码许可见 [LICENSE](LICENSE)。
