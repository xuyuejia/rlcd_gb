/*
 * selftest.h — 设备自检协议（自动测试基础设施）
 *
 * 各 BSP 组件在初始化时注册自检项；运行 selftest 命令后，
 * 每个测试项输出结构化结果，供脚本解析（见 scripts/）。
 *
 * 输出格式：
 *   [SELFTEST] <name>: PASS
 *   [SELFTEST] <name>: FAIL (<detail>)
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 测试项函数：返回 0 表示通过，非 0 表示失败 */
typedef int (*selftest_fn_t)(void);

/**
 * @brief 注册一个自检项（在组件初始化时调用）
 * @param name 唯一名称（无空格，字母数字下划线）
 * @param fn   测试函数
 */
void selftest_register(const char *name, selftest_fn_t fn);

/** @brief 运行全部已注册的自检项 */
void selftest_run_all(void);

/** @brief 注册到 esp_console 的命令处理函数（供 main 调用） */
int selftest_cmd_handler(void);

#ifdef __cplusplus
}
#endif
