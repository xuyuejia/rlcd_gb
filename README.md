# rlcd_gb — Pico-GB 移植到 Waveshare ESP32-S3-RLCD-4.2

把 [YouMakeTech/Pico-GB](https://github.com/YouMakeTech/Pico-GB)（Game Boy DMG 模拟器，Peanut-GB 核心）
移植到 Waveshare **ESP32-S3-RLCD-4.2** 开发板，使用 **ESP-IDF v5.4** 框架，按键用 **M5Stack CardKB v1.1**（I2C）。

## 里程碑

| # | 内容 | 状态 |
|---|------|------|
| M0 | 项目骨架 + 测试基础设施（host 单测 / selftest / SD 镜像 / CI） | ✅ 完成 |
| M1 | ST7305 点亮 + 测试图案 | ✅ 完成 |
| M2 | 1bpp 绘制库（5x7 字体+放大）+ TF 卡（SDMMC） | ✅ 完成 |
| M2.1 | 完整文件名（LFN+UTF-8）+ 简体中文（GB2312 16x16 字库） | ✅ 完成 |
| M3 | 模拟器核心（Peanut-GB）+ 显示管线（1bpp 抖动 + 2x 放大 + 反色） | ✅ 完成 |
| M4 | ROM 选择菜单 | ⏳ |
| M5 | CardKB 驱动 + 键值回显 | ⏳ |
| M6 | 键盘控制游戏 + 按键映射 | ⏳ |
| M7 | 热键 + 存档 | ⏳ |
| M8 | 音频通路（ES8311 + I2S 测试音） | ⏳ |
| M9 | 游戏音频（minigb_apu） | ⏳ |
| M10 | 显示与性能优化 | ⏳ |

## 构建（本机）

```bash
# 设置 IDF 环境（Windows PowerShell）
$env:IDF_PATH = "C:\Users\ThinkPad\esp-idf-v5.4"
$pyenv = Get-ChildItem $env:USERPROFILE\.espressif\python_env -Directory | Select-Object -First 1
& (Join-Path $pyenv.FullName "Scripts\python.exe") "$env:IDF_PATH\tools\idf.py" set-target esp32s3
& (Join-Path $pyenv.FullName "Scripts\python.exe") "$env:IDF_PATH\tools\idf.py" build
& (Join-Path $pyenv.FullName "Scripts\python.exe") "$env:IDF_PATH\tools\idf.py" -p COM5 flash monitor
```

（推荐在 VS Code 中使用 ESP-IDF 扩展，一键 build/flash。）

## host 单测

本机（Windows + MinGW，一次性安装）：

```powershell
# 首次：winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
$env:PATH = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin;" + $env:PATH
cmake -S tests/host -B tests/host/build -G "MinGW Makefiles" -DCMAKE_C_COMPILER=gcc
cmake --build tests/host/build
tests/host/build/test_main.exe
```

CI（Linux runner）会自动执行同一套 host 单测。

## 设备自检

烧录后连串口，输入 `selftest` 命令，输出 `[SELFTEST] <name>: PASS/FAIL`，可用
`scripts/run_selftest.py` 自动解析。

## 目录结构

```
rlcd_gb/
├── main/                 # app_main 入口、控制台、引脚配置
├── components/
│   ├── selftest/         # 设备自检协议
│   ├── gb_common/        # 纯 C 通用逻辑（抖动等，可 host 测试）
│   ├── st7305_lcd/       # ST7305 驱动 + 5x7 字体 + GB2312 16x16 中文字库
│   └── tfcard/           # TF 卡（SDMMC 1-bit）挂载 + .gb 扫描
├── tests/host/           # 无硬件单元测试
├── scripts/              # SD 镜像、selftest 解析、字库生成脚本
└── .github/workflows/    # CI
```

## 已知硬件特性（ST7305 反射屏）

大面积均匀黑色区域有轻微横向抽线（位置固定）——**经与官方出厂固件对比确认为面板固有特性**，
非驱动/软件问题，无法消除。复杂画面（如游戏画面）天然打散均匀性，不受影响。


## 许可

移植自 Pico-GB（RP2040-GB fork），保留各源文件的版权头（自由/ISC 风格许可）。
游戏 ROM 需用户自行提供合法副本。
