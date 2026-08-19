/*
 * tfcard.c — TF 卡（SDMMC 1-bit）实现
 *
 * 引脚/配置复用 Waveshare 官方 sdcard_bsp.cpp：
 *   CLK=GPIO38, CMD=GPIO21, D0=GPIO39, width=1
 */
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"

#include "tfcard.h"

/* 引脚（与 Waveshare 官方 sdcard_bsp 一致） */
#define SD_CLK_PIN  GPIO_NUM_38
#define SD_CMD_PIN  GPIO_NUM_21
#define SD_D0_PIN   GPIO_NUM_39

static const char *TAG = "tfcard";

static sdmmc_card_t *s_card = NULL;
static bool s_mounted = false;

esp_err_t tfcard_init(void)
{
    if (s_mounted) {
        return ESP_OK;
    }

    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 8,
        .allocation_unit_size = 16 * 1024,
    };

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
#if CONFIG_IDF_TARGET_ESP32S3
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
#endif

    sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_config.width = 1;
    slot_config.clk    = SD_CLK_PIN;
    slot_config.cmd    = SD_CMD_PIN;
    slot_config.d0     = SD_D0_PIN;

    esp_err_t ret = esp_vfs_fat_sdmmc_mount(TF_MOUNT_POINT, &host, &slot_config,
                                            &mount_config, &s_card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "mount failed: %s (check TF card inserted/FAT32)",
                 esp_err_to_name(ret));
        s_card = NULL;
        return ret;
    }
    s_mounted = true;
    sdmmc_card_print_info(stdout, s_card);
    ESP_LOGI(TAG, "mounted at %s", TF_MOUNT_POINT);
    return ESP_OK;
}

bool tfcard_is_mounted(void)
{
    return s_mounted;
}

/* 探测卡是否在位：发 CMD13（读卡状态）。卡拔出/接触不良时命令失败。
 * 注意：卡拔出后该命令可能耗时（SDMMC 超时），调用方应控制检测频率。 */
bool tfcard_check(void)
{
    if (!s_mounted || s_card == NULL) {
        return false;
    }
    return sdmmc_get_status(s_card) == ESP_OK;
}

/* 卸载：释放 FAT VFS + SDMMC 主机。esp_vfs_fat_sdmmc_unmount 内部
 * 会 deinit 主机并清理上下文，之后可安全再次 tfcard_init（循环挂载安全）。 */
esp_err_t tfcard_unmount(void)
{
    if (!s_mounted) {
        return ESP_OK;
    }
    esp_err_t ret = esp_vfs_fat_sdmmc_unmount();
    s_mounted = false;
    s_card = NULL;
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "unmount failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

/* 递归扫描 /sdcard 下所有子目录的 .gb 文件（平铺收集）。
 * name = 文件名（菜单显示），path = 相对 /sdcard 路径（加载 ROM 用）。
 * 用 stat 判断目录（不依赖 readdir 的 d_type，兼容性更好）。 */
static int scan_gb_dir(const char *dir_path, gb_file_t *files, int max, int depth)
{
    if (!s_mounted || max <= 0 || depth > 5) {
        return 0;
    }
    DIR *dir = opendir(dir_path);
    if (dir == NULL) {
        return 0;
    }
    int n = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && n < max) {
        const char *name = ent->d_name;
        if (name[0] == '.') {
            continue;   /* 跳过 . .. 及隐藏文件 */
        }
        size_t len = strlen(name);
        char full[256];
        /* 拼接 dir_path/name（memcpy 避免 snprintf 截断告警） */
        size_t dl = strlen(dir_path), nl2 = strlen(name);
        size_t total = dl + 1 + nl2;
        if (total >= sizeof(full)) {
            total = sizeof(full) - 1;
        }
        memcpy(full, dir_path, dl);
        full[dl] = '/';
        memcpy(full + dl + 1, name, total - dl - 1);
        full[total] = '\0';
        struct stat st;
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) {
            /* 子目录：递归 */
            n += scan_gb_dir(full, files + n, max - n, depth + 1);
        } else if (len >= 3 && strcasecmp(name + len - 3, ".gb") == 0) {
            snprintf(files[n].name, sizeof(files[n].name), "%s", name);
            /* 相对路径：去掉 "/sdcard" 前缀，拼接子目录 + 文件名 */
            const char *rel = dir_path + strlen(TF_MOUNT_POINT);
            if (*rel == '/') {
                rel++;
            }
            size_t rl = strlen(rel);
            size_t nl = strlen(name);
            char *dst = files[n].path;
            if (rl > 0) {
                /* "dir/game.gb"（memcpy 避免 snprintf 截断告警） */
                size_t total = rl + 1 + nl;
                if (total >= GB_PATH_MAX) {
                    total = GB_PATH_MAX - 1;
                }
                memcpy(dst, rel, rl);
                dst[rl] = '/';
                memcpy(dst + rl + 1, name, total - rl - 1);
                dst[total] = '\0';
            } else {
                /* "game.gb"（根目录） */
                size_t total = nl < GB_PATH_MAX - 1 ? nl : GB_PATH_MAX - 1;
                memcpy(dst, name, total);
                dst[total] = '\0';
            }
            n++;
        }
    }
    closedir(dir);
    return n;
}

/* 列出 rel_path（相对 /sdcard，空=根目录）下的文件夹与 .gb 文件。
 * 两遍扫描：先文件夹（目录序），再游戏文件。 */
int tfcard_list_dir(const char *rel_path, tf_dir_item_t *items, int max)
{
    if (!s_mounted || items == NULL || max <= 0) {
        return -1;
    }
    char full[160];
    if (rel_path == NULL || rel_path[0] == '\0') {
        snprintf(full, sizeof(full), "%s", TF_MOUNT_POINT);
    } else {
        size_t fl = strlen(TF_MOUNT_POINT), rl = strlen(rel_path);
        size_t total = fl + 1 + rl;
        if (total >= sizeof(full)) total = sizeof(full) - 1;
        memcpy(full, TF_MOUNT_POINT, fl);
        full[fl] = '/';
        memcpy(full + fl + 1, rel_path, total - fl - 1);
        full[total] = '\0';
    }
    DIR *dir = opendir(full);
    if (dir == NULL) {
        ESP_LOGE(TAG, "opendir %s failed", full);
        return -1;
    }
    int n = 0;
    struct dirent *ent;
    /* 第一遍：文件夹 */
    while ((ent = readdir(dir)) != NULL) {
        const char *name = ent->d_name;
        if (name[0] == '.') continue;
        char child[256];
        size_t fl = strlen(full), nl = strlen(name);
        size_t total = fl + 1 + nl;
        if (total >= sizeof(child)) total = sizeof(child) - 1;
        memcpy(child, full, fl);
        child[fl] = '/';
        memcpy(child + fl + 1, name, total - fl - 1);
        child[total] = '\0';
        struct stat st;
        if (stat(child, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (n >= max) break;
            items[n].is_dir = true;
            snprintf(items[n].name, sizeof(items[n].name), "%s", name);
            n++;
        }
    }
    /* 第二遍：游戏文件 */
    rewinddir(dir);
    while ((ent = readdir(dir)) != NULL && n < max) {
        const char *name = ent->d_name;
        if (name[0] == '.') continue;
        size_t len = strlen(name);
        if (len >= 3 && strcasecmp(name + len - 3, ".gb") == 0) {
            items[n].is_dir = false;
            snprintf(items[n].name, sizeof(items[n].name), "%s", name);
            n++;
        }
    }
    closedir(dir);
    return n;
}

/* 递归平铺扫描所有子目录的 .gb（供自检/信息页使用） */
int tfcard_scan_gb_files(gb_file_t *files, int max)
{
    if (!s_mounted || files == NULL || max <= 0) {
        return -1;
    }
    return scan_gb_dir(TF_MOUNT_POINT, files, max, 0);
}

