/*
 * tfcard.h — TF 卡（SDMMC 1-bit）挂载与 ROM 扫描
 *
 * 依据 Waveshare 官方 sdcard_bsp：CLK=38, CMD=21, D0=39, 1-bit。
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TF_MOUNT_POINT  "/sdcard"
#define GB_FILE_NAME_MAX  64
#define GB_PATH_MAX     128

typedef struct {
    char name[GB_FILE_NAME_MAX];   /* 显示名：文件名（含扩展名） */
    char path[GB_PATH_MAX];        /* 加载路径：相对 /sdcard 的子路径（含子目录，如 "dir/game.gb"） */
} gb_file_t;

/* 目录浏览条目：文件夹或游戏文件 */
typedef struct {
    bool is_dir;                   /* true=文件夹 */
    char name[GB_FILE_NAME_MAX];   /* 名称 */
} tf_dir_item_t;

/** @brief 挂载 TF 卡（可重复调用，已挂载则直接成功） */
esp_err_t tfcard_init(void);

/** @brief 是否已挂载 */
bool tfcard_is_mounted(void);

/** @brief 探测卡是否在位（板上无 CD 引脚，通过 SDMMC 命令探测） */
bool tfcard_check(void);

/** @brief 卸载 TF 卡（拔卡时调用；之后可再次 tfcard_init 重新挂载） */
esp_err_t tfcard_unmount(void);

/**
 * @brief 扫描根目录下 *.gb 文件（供 ROM 菜单）
 * @param files 输出缓冲区
 * @param max   缓冲区容量
 * @return 找到的文件数；<0 表示失败
 */
int tfcard_scan_gb_files(gb_file_t *files, int max);

/**
 * @brief 列出 rel_path（相对 /sdcard，空=根目录）下的文件夹与 .gb 文件
 * @param rel_path 相对路径，如 ""（根）或 "RPG"
 * @param items    输出缓冲区（文件夹在前，游戏文件在后）
 * @param max      缓冲区容量
 * @return 条目数；<0 表示失败
 */
int tfcard_list_dir(const char *rel_path, tf_dir_item_t *items, int max);

#ifdef __cplusplus
}
#endif
