# host 单测

无硬件依赖的单元测试，验证纯 C 逻辑（抖动算法、按键映射、存档逻辑等）。

## 运行（Linux / macOS / Windows + Git Bash 或 WSL）

```bash
cmake -S tests/host -B tests/host/build
cmake --build tests/host/build
tests/host/build/test_main
```

## 说明

- 与被测固件**共用同一份源码**（通过相对路径引用 `components/gb_common` 等），保证单一事实来源。
- 当前覆盖：`gb_common/dither.c`（4 灰阶 → 1bit 有序抖动）。
- 新增纯 C 逻辑时，优先放入 `components/*` 的纯 C 组件，并在本测试工程里补充用例。
- 设备侧 `selftest` 只保留无法在主机验证的硬件相关检查。
