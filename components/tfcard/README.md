# tfcard — TF 卡挂载 / 目录浏览 / 热插拔

通用 TF 卡（SDMMC 1-bit）组件：挂载、递归扫描、**目录列表**、**热插拔检测**。

## 特性
- SDMMC 1-bit 挂载（可重复调用，失败自动清理主机资源 → 循环挂载安全）
- 目录浏览：列出指定目录的**文件夹 + .gb 游戏文件**
- **热插拔**：CMD13 软件探测卡在位（无 CD 引脚时）
- 卸载 / 重挂载

## API
```c
esp_err_t tfcard_init(void);                    /* 挂载（可重试） */
bool      tfcard_is_mounted(void);
bool      tfcard_check(void);                   /* CMD13 探测卡在位 */
esp_err_t tfcard_unmount(void);                 /* 卸载（拔卡） */

/* 目录条目：文件夹 或 游戏文件 */
typedef struct { bool is_dir; char name[64]; } tf_dir_item_t;
int tfcard_list_dir(const char *rel_path, tf_dir_item_t *items, int max);
```

## 使用示例（热插拔检测循环）
```c
if (tfcard_init() == ESP_OK) { ... 正常 ... }
for (;;) {
    if (mounted && !tfcard_check()) {   /* 拔卡 */
        tfcard_unmount();
        show_prompt("请插入TF卡");
    } else if (!mounted && tfcard_init() == ESP_OK) {  /* 插卡恢复 */
        reload_menu();
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
}
```

## 关键机制
- **无 CD 引脚**：板上无卡检测引脚，用 `sdmmc_get_status()`（CMD13）软件探测
- **循环挂载安全**：`esp_vfs_fat_sdmmc_mount` 失败自动 `deinit` 主机
  （已核实 ESP-IDF v5.4 源码），可安全反复调用
- 目录列表先文件夹后文件，文件后缀 `.gb`（按需扩展）

## 依赖
`esp_vfs_fat`、`sdmmc_cmd`、`driver/sdmmc_host`
