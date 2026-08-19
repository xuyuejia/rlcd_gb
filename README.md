# rlcd_gb — ESP32-S3 掌上 Game Boy 模拟器

<div align="center">

**在 Waveshare ESP32-S3-RLCD-4.2（TIR 反射屏）上，用 M5Stack Cardputer 无线键盘，
流畅运行经典 Game Boy (DMG) 游戏。**

**60fps 全速 · 板载扬声器 · 无线操控 · TF 卡热插拔 · 完整中文文档 · 零门槛上手**

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
![Platform](https://img.shields.io/badge/Platform-ESP32--S3-blue)
![Framework](https://img.shields.io/badge/Framework-ESP--IDF%20v5.4-green)

</div>

---

## 📖 目录

- [项目简介](#-项目简介)
- [功能特性](#-功能特性)
- [技术规格](#-技术规格)
- [硬件需求](#-硬件需求)
- [零门槛快速上手](#-零门槛快速上手)
- [操作指南](#-操作指南)
- [常见问题 FAQ](#-常见问题-faq)
- [目录结构](#-目录结构)
- [参考资料](#-参考资料)
- [性能与优化](#-性能与优化)
- [开发信息](#-开发信息)
- [贡献指南](#-贡献指南)
- [致谢与许可](#-致谢与许可)

---

## 🎮 项目简介

本项目把经典 **Game Boy (DMG)** 模拟器完整移植到 **Waveshare ESP32-S3-RLCD-4.2**
开发板——一块带 **TIR 反射屏**（阳光下清晰可见、无需背光）的开发板。

- **模拟器核心**：基于开源 [Peanut-GB](https://github.com/deltabeard/Peanut-GB)（MIT）
- **架构参考**：移植自树莓派 Pico 上的 [Pico-GB](https://github.com/YouMakeTech/Pico-GB)
- **无线控制**：M5Stack **Cardputer** 迷你键盘（ESP-NOW 协议，无需配对）
- **性能**：经过完整的优化链（29→60fps），全速运行且带音频

> 这是把"嵌入式开发 + 模拟器移植 + 无线通信 + 显示优化"结合在一起的完整实战项目，
> 代码全部经过真机验证，文档面向零基础新手。

---

## ✨ 功能特性

### 🕹️ 模拟器
- **Peanut-GB 核心**：DMG（Game Boy 黑白）完整模拟，60fps 全速
- 2× 放大居中显示（160×144 → 320×288，适配 400×300 屏）
- **Bayer 抖动灰阶**：4 级灰阶细腻呈现
- **反色显示**：规避 TIR 反射屏黑场抽线（详见文档）
- 128KB 存档 RAM（PSRAM），支持大存档 ROM

### 🔊 音频
- **ES8311 + I2S** 32kHz 16bit 立体声
- **minigb_apu** 芯片级音效仿真（完整游戏音乐/音效）
- **音量 ±5 精确调节** + **一键静音**（无嗡嗡声）
- **音量 NVS 持久化**：复位/重启后保留设置

### ⌨️ 无线键盘（Cardputer）
- ESP-NOW 广播协议，**无需配对**
- 完整 GB 按键：方向 + A/B + START/SELECT
- **丢包自愈**：状态快照整体同步
- **心跳连接检测**：状态栏实时显示 `KB:ON/OFF`

### 📁 ROM 管理
- TF 卡**目录浏览**：文件夹 A 进 / B 出 / 位置记忆 / 分页（128 项）
- 支持多级子文件夹
- **热插拔**：拔卡提示 / 插卡自动恢复，无需重启
- 开机无卡：显示"请插入TF卡"，插入自动进菜单

### 🔋 电源与系统
- 双端**电量显示** + **充电指示**（电压启发式）
- 板载按键：返回菜单 / 一键静音
- 图形测试模式（4 种图案）
- console 诊断命令（selftest / screen / freq / version）

---

## 📊 技术规格

| 项 | 规格 |
|----|------|
| **主控** | ESP32-S3（双核 Xtensa LX7 @ 240MHz） |
| **内存** | 16MB Flash + **8MB PSRAM**（N16R8 模组） |
| **屏幕** | ST7305 TIR 反射屏，400×300，**1bpp 黑白**，SPI 40MHz |
| **音频** | ES8311 Codec + I2S，32kHz 立体声，功放 GPIO46 |
| **存储** | TF 卡（SDMMC 1-bit），FAT32 |
| **无线** | ESP-NOW（广播，信道 1） |
| **模拟帧率** | **60fps 锁定**（sim≈14ms + disp≈1.6ms + audio≈0.8ms/帧） |
| **整屏刷新** | ~1.6ms（SPI DMA 40MHz） |
| **ROM 支持** | `.gb`（DMG），≤2MB |

---

## 🧰 硬件需求

| 硬件 | 说明 | 参考 |
|------|------|------|
| **主开发板** | Waveshare ESP32-S3-RLCD-4.2（16MB Flash + 8MB PSRAM 版） | [Waveshare 官网](https://www.waveshare.com/wiki/ESP32-S3-RLCD-4.2) |
| **无线键盘** | M5Stack Cardputer（ESP32-S3 迷你键盘） | [M5Stack 文档](https://docs.m5stack.com/en/core/Cardputer) |
| **TF 卡** | 任意容量（建议 ≥1GB），FAT32 格式 | — |
| **电脑** | Windows / Linux / macOS（装 ESP-IDF） | — |
| **数据线** | USB-C × 2（主开发板 + Cardputer 各一根） | — |

> 💡 **只想先体验？** 有 Cardputer 才能玩（无线键盘是唯一输入方式），两者都需具备。
> 也可以只烧主开发板看菜单/图形测试（无键盘时仅能看界面）。

---

## 🚀 零门槛快速上手

### 第 1 步：准备 TF 卡

把游戏 ROM 拷到 TF 卡（FAT32），`.gb` 格式：

```text
TF卡/
├── 超级玛丽.gb
├── 俄罗斯方块.gb
└── 我的游戏/              ← 支持子文件夹
    └── 冒险岛.gb
```

> 📥 **哪里找游戏？** 请只使用你拥有版权或允许分发的 ROM（如自制游戏、公版软件）。
> 不要下载/传播盗版 ROM。

### 第 2 步：安装工具链（ESP-IDF）

**方式 A：VS Code + 扩展（推荐新手）**

1. 安装 [VS Code](https://code.visualstudio.com/)
2. 安装 [ESP-IDF 扩展](https://marketplace.visualstudio.com/items?itemName=espressif.esp-idf-extension)
3. 按扩展向导安装 **ESP-IDF v5.4**（选 ESP32-S3 target）
4. 扩展自带一键 build / flash / monitor

**方式 B：命令行（Windows）**

```powershell
# 1. 安装 ESP-IDF v5.4（官方 espressif/idf-installer 或源码安装）
# 2. 打开 "ESP-IDF PowerShell" 快捷方式（已配置环境）
cd rlcd_gb
idf.py set-target esp32s3
idf.py build
```

**方式 C：命令行（Linux / macOS）**

```bash
. $HOME/esp/esp-idf/export.sh
cd rlcd_gb
idf.py set-target esp32s3
idf.py build
```

### 第 3 步：构建固件

```bash
# 主开发板
cd rlcd_gb
idf.py build            # 产出 build/rlcd_gb.bin

# Cardputer（键盘端，另一个目录）
cd ../cardputer_kb
idf.py build            # 产出 build/cardputer_kb.bin
```

### 第 4 步：烧录

```bash
# 主开发板（COM 口按实际，见下方说明）
idf.py -p COM5 flash

# Cardputer
idf.py -p COM17 flash
```

> 🔌 **找 COM 口**：Windows 设备管理器 → 端口(COM和LPT)；插上开发板看新增的 COM 号。
> 端口可能变化（拔插后），用 `esptool --chip esp32s3 -p COMx flash_id` 探测。
> 若无法自动进入下载模式：按住 BOOT 键的同时上电/复位。

### 第 5 步：开机即玩

1. 主开发板开机 → 自动扫描 TF 卡 → **ROM 菜单**（目录浏览）
2. Cardputer 开机 → 自动无线连接（状态栏 `KB:ON`）
3. 方向键选游戏 → 按 **A** 启动
4. 尽情玩！🎮

---

## 🎮 操作指南

### 菜单操作

| 按键 | 功能 |
|------|------|
| **A** | 进入文件夹 / 启动游戏 |
| **B** | 返回上级目录（光标回到原位） |
| **↑↓** | 选择 / 翻页（每屏 10 项） |
| **START**（1 / Enter） | 同 A（进入/启动） |
| **SELECT**（2 / Tab） | 图形测试模式 |

### 游戏操作

| 按键 | 功能 |
|------|------|
| **方向键** | 游戏方向（E/A/S/D 或 `;` `,` `.` `/` 也行） |
| **K / X** | A 键 |
| **J / Z** | B 键 |
| **1 / Enter** | START |
| **2 / Tab** | SELECT |

### 系统功能

| 按键 | 功能 |
|------|------|
| **`[` / `]`** | 音量 - / +（每次 ±5，重启保留） |
| **`\`** | 静音切换 |
| **`=`** | 整机复位 |
| **板载左键**（GPIO18） | 游戏中返回菜单 |
| **板载右键**（GPIO0） | 静音切换 |

### 图形测试模式（SELECT 进入）

`←` / `→` 切换 4 种图案：**网格 / 全黑 / 全白 / 棋盘格**，`SELECT` 退出。

---

## ❓ 常见问题 FAQ

### 开机花屏 / 卡死？
- 确认 **TF 卡已插入**（无卡会显示"请插入TF卡"提示，属正常）
- 检查供电（建议 USB 供电，电池弱电可能异常）
- 串口看启动日志（`idf.py -p COM5 monitor`）

### 游戏没声音 / 嗡嗡声？
- 检查音量是否 0 / 是否静音（状态栏 `V:xx` / `MUT`）
- 嗡嗡声问题已在当前固件修复（静音写 0 保持数据流）

### 无线键盘连不上？
- 状态栏应显示 `KB:ON`；确认 Cardputer 已开机
- 关 Cardputer 再开，或按 `=` 复位主开发板
- 关机约 12 秒后主开发板显示 `KB:OFF`（正常断开检测）

### GBC 游戏不显示 / 卡死？
- 本机**仅支持 `.gb`**（DMG 黑白），`.gbc` 已被扫描排除
- 原因：Peanut-GB 为纯 DMG 核心，不支持 GBC 硬件（详见 [代码说明](docs/代码说明.md)）

### 音量重启后变了？
- 音量已 **NVS 持久化**（`audio` 命名空间），正常应保留
- 若仍重置，检查 NVS 分区是否被擦除

### 构建报错？
- `not in requirements list` → 组件 CMakeLists 的 REQUIRES 缺依赖
- `format-truncation` 硬错误 → 避免 snprintf 拼接路径，用 memcpy
- 构建卡住 → 杀 ninja/cmake 进程 + 删 `build/.ninja_lock`

### 想玩彩色 GBC 游戏？
- 当前黑白屏 + DMG 核心无法实现；需换 CGB 核心 + 彩色屏（见 [ROADMAP](ROADMAP.md)）

---

## 📂 目录结构

```
rlcd_gb/
├── main/                  # 应用入口：菜单 / 输入 / 热插拔 / 状态栏 / 系统命令
├── components/
│   ├── gb_core/           # Peanut-GB 模拟器核心 + minigb_apu 音频
│   ├── st7305_lcd/        # ST7305 反射屏驱动（1bpp 显示管线）
│   ├── audio_out/         # I2S + ES8311 音频输出（环形缓冲/音量/静音/NVS）
│   ├── espnow_kb/         # ESP-NOW 无线键盘接收
│   ├── battery/           # 锂电池检测（电压/电量/充电）
│   ├── tfcard/            # TF 卡挂载 / 目录浏览 / 热插拔
│   ├── gb_common/         # 公共字体/绘制工具
│   ├── selftest/          # 设备自检框架
│   └── cardkb/            # I2C CardKB 键盘（已停用，保留参考）
├── docs/                  # 完整中文文档
├── tests/host/            # host 单元测试（Bayer 抖动等纯逻辑）
└── .github/               # CI/CD + Issue 模板
```

---

## 📚 参考资料

### 硬件资料
| 资料 | 链接 |
|------|------|
| Waveshare ESP32-S3-RLCD-4.2 Wiki（原理图/官方例程/FAQ） | https://www.waveshare.com/wiki/ESP32-S3-RLCD-4.2 |
| Waveshare 官方 GitHub（demo 源码） | https://github.com/waveshareteam/e-Paper-Master |
| M5Stack Cardputer 文档 | https://docs.m5stack.com/en/core/Cardputer |
| ESP32-S3 技术参考手册 | https://www.espressif.com/sites/default/files/documentation/esp32-s3_technical_reference_manual_en.pdf |

### 软件 / 框架
| 资料 | 链接 |
|------|------|
| ESP-IDF 官方文档（中文） | https://docs.espressif.com/projects/esp-idf/zh_CN/latest/esp32s3/ |
| ESP-IDF GitHub | https://github.com/espressif/esp-idf |

### 模拟器 / 核心库
| 资料 | 链接 | 说明 |
|------|------|------|
| **Peanut-GB** | https://github.com/deltabeard/Peanut-GB | 本项目模拟核心（MIT） |
| **minigb_apu** | https://github.com/deltabeard/Peanut-GB/tree/master/other/minigb_apu | APU 音效库 |
| **Pico-GB** | https://github.com/YouMakeTech/Pico-GB | 移植架构参考（GPL-3.0） |

### 相关文档（本仓库）
| 文档 | 内容 |
|------|------|
| [docs/代码说明.md](docs/代码说明.md) | 架构、启动流程、组件 API、关键实现详解 |
| [docs/开发履历.md](docs/开发履历.md) | 开发里程碑时间线与决策记录 |
| [docs/项目经验总结.md](docs/项目经验总结.md) | 20+ 条踩坑记录与可复用经验 |
| [docs/实操指导.md](docs/实操指导.md) | 环境搭建、构建烧录、调试、FAQ |
| [docs/PLAN.md](docs/PLAN.md) | 项目收尾规划 |
| [ROADMAP.md](ROADMAP.md) | 未来功能规划 |

### 可复用组件库
通用 ESP32 组件已整理为独立仓库：
**[esp32-common-components](https://github.com/xuyuejia/esp32-common-components)**
（battery / audio_out / espnow / tfcard + 6 个通用设计模式，任何 ESP32 项目可直接借用）

---

## ⚡ 性能与优化

实测数据（60fps 锁定）：

| 项目 | 耗时/帧 | 优化手段 |
|------|---------|---------|
| 模拟 (sim) | ~14ms | 抖动内联查表、精度配置 |
| 显示 (disp) | ~1.6ms | SPI 40MHz + 行缓冲 + 查表转换 |
| 音频 (audio) | ~0.8ms | 环形缓冲 + 独立任务解耦 |

**完整优化链（29→60fps）** 详见 [docs/开发履历.md](docs/开发履历.md)。

---

## 🛠️ 开发信息

### 构建 / 测试 / CI
```bash
idf.py build                 # 构建固件
idf.py -p COM5 flash         # 烧录
idf.py -p COM5 monitor       # 串口监控

# host 单元测试（Linux/CI）
cmake -S tests/host -B tests/host/build
cmake --build tests/host/build
./tests/host/build/test_main
```

- **CI**：`.github/workflows/build.yml` —— push 自动跑 host 单测 + ESP-IDF 构建固件；
  打 `v*` tag 自动发布 Release（附固件下载）
- **版本管理**：Git + 语义化版本 tag

### 分支与发布
```bash
git tag v1.0 && git push origin v1.0   # 触发自动 Release
```

---

## 🤝 贡献指南

欢迎贡献！你可以：

- 🐛 提交 [Bug 报告](.github/ISSUE_TEMPLATE/bug_report.md)
- 💡 提交 [功能建议](.github/ISSUE_TEMPLATE/feature_request.md)
- 🔧 提 PR：fork → 修改 → PR（附上修改说明和测试结果）
- 📚 完善文档

开发约定：
- 所有新任务栈默认 ≥4096（防栈溢出）
- UI 只在内容变化时刷新（TIR 屏特性）
- 构建前杀 ninja/cmake + 删 `build/.ninja_lock`

---

## 🤝 致谢与许可

### 致谢
- [Peanut-GB](https://github.com/deltabeard/Peanut-GB)（MIT）——模拟器核心
- [minigb_apu](https://github.com/deltabeard/Peanut-GB/tree/master/other/minigb_apu)（MIT）——APU 音效
- [YouMakeTech/Pico-GB](https://github.com/YouMakeTech/Pico-GB)（GPL-3.0）——移植架构参考
- Waveshare 官方例程——硬件驱动参考

### 许可
本项目代码基于 **MIT License** 发布（见 [LICENSE](LICENSE)）。
第三方组件许可：Peanut-GB / minigb_apu 为 MIT，esp_codec_dev 为 Apache-2.0。
Pico-GB 仅作架构参考（GPL-3.0），本项目代码为原创，不受其传染。

> ⚠️ 游戏 ROM 版权归各自权利人所有，请仅使用合法授权的 ROM。
