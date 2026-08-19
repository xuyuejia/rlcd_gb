/*
 * main.c — Pico-GB 移植到 ESP32-S3-RLCD-4.2 的入口
 *
 * M0: 项目骨架。提供：
 *   - esp_console 控制台（selftest / version 命令）
 *   - selftest 基础设施的注册与运行
 *
 * 后续里程碑将在此接入：
 *   M1  ST7305 屏幕点亮
 *   M2  绘制库 + TF 卡
 *   M3  模拟器核心 + 显示管线
 *   ...
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_console.h"
#include "esp_heap_caps.h"
#include "esp_clk_tree.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_timer.h"
#include "driver/uart.h"
#include "driver/gpio.h"

#include "selftest.h"
#include "user_config.h"
#include "st7305_lcd.h"
#include "tfcard.h"
#include "gb_core.h"
#include "espnow_kb.h"
#include "audio_out.h"
#include "battery.h"

/* 系统命令键码（Cardputer 特殊键，不入游戏输入） */
#define KB_CMD_VOL_UP   0xF0
#define KB_CMD_VOL_DOWN 0xF1
#define KB_CMD_MUTE     0xF2

/* 闪烁对照实验开关：1=纯静态画面（无 I2C 初始化、无刷新），0=正常 keytest */
#define STATIC_TEST 0

static const char *TAG = "main";

/* ==================== ST7305 自检项（M1） ==================== */

static int test_lcd_refresh_bandwidth(void)
{
    st7305_display();
    uint32_t us = st7305_last_refresh_us();
    ESP_LOGI(TAG, "full refresh = %lu us (SPI %lu MHz)",
             (unsigned long)us, (unsigned long)(st7305_get_spi_clk_hz() / 1000000));
    /* 24MHz 下 15000B 理论 ~5ms；留余量判断 <20ms 算正常 */
    return (us < 20000) ? 0 : -1;
}

/* 测试图案：验证方向/旋转/满屏覆盖 */
static void draw_test_pattern(void)
{
    st7305_fill(ST7305_WHITE);

    /* 外边框 */
    st7305_hline(0, 0, ST7305_WIDTH, ST7305_BLACK);
    st7305_hline(0, ST7305_HEIGHT - 1, ST7305_WIDTH, ST7305_BLACK);
    st7305_vline(0, 0, ST7305_HEIGHT, ST7305_BLACK);
    st7305_vline(ST7305_WIDTH - 1, 0, ST7305_HEIGHT, ST7305_BLACK);

    /* 网格：横向每 40px、纵向每 30px 一条 */
    for (uint16_t x = 0; x < ST7305_WIDTH; x += 40) {
        st7305_vline(x, 0, ST7305_HEIGHT, ST7305_BLACK);
    }
    for (uint16_t y = 0; y < ST7305_HEIGHT; y += 30) {
        st7305_hline(0, y, ST7305_WIDTH, ST7305_BLACK);
    }

    /* 完整对角线：主对角线 (0,0)->(399,299)，反斜线 (399,0)->(0,299)
     * 屏幕 400x300 非正方形，按比例映射保证真正连接对角 */
    for (int x = 0; x < ST7305_WIDTH; x++) {
        int y1 = (x * (ST7305_HEIGHT - 1)) / (ST7305_WIDTH - 1);
        int y2 = ((ST7305_WIDTH - 1 - x) * (ST7305_HEIGHT - 1)) / (ST7305_WIDTH - 1);
        st7305_set_pixel((uint16_t)x, (uint16_t)y1, ST7305_BLACK);
        st7305_set_pixel((uint16_t)x, (uint16_t)y2, ST7305_BLACK);
    }

    /* 四角实心方块（判断镜像/颠倒） */
    st7305_fill_rect(4, 4, 30, 22, ST7305_BLACK);
    st7305_fill_rect(ST7305_WIDTH - 34, 4, 30, 22, ST7305_BLACK);
    st7305_fill_rect(4, ST7305_HEIGHT - 26, 30, 22, ST7305_BLACK);
    st7305_fill_rect(ST7305_WIDTH - 34, ST7305_HEIGHT - 26, 30, 22, ST7305_BLACK);

    /* 中心实心方块 */
    st7305_fill_rect(ST7305_WIDTH / 2 - 40, ST7305_HEIGHT / 2 - 30, 80, 60, ST7305_BLACK);
}

/* 纯白 + 四角小黑块（区分掉电画面；验证白色区域无抽线） */
static void draw_white_test(void)
{
    st7305_fill(ST7305_WHITE);
    st7305_fill_rect(6, 6, 20, 15, ST7305_BLACK);                        /* 左上 */
    st7305_fill_rect(ST7305_WIDTH - 26, 6, 20, 15, ST7305_BLACK);        /* 右上 */
    st7305_fill_rect(6, ST7305_HEIGHT - 21, 20, 15, ST7305_BLACK);       /* 左下 */
    st7305_fill_rect(ST7305_WIDTH - 26, ST7305_HEIGHT - 21, 20, 15, ST7305_BLACK); /* 右下 */
}

/* ==================== 信息页（M2）：可随时重绘 ==================== */

#define MAX_GAMES 128
gb_file_t g_files[MAX_GAMES];
static int g_file_count = 0;
static int g_sd_ok = 0;

static void draw_info_screen(void)
{
    /* 白底黑字（正片）：ST7305 黑色区域有扫描抽线，白色区域完全干净。
     * 因此 UI 一律白底黑字，避免大面积纯黑背景。 */
    st7305_fill(ST7305_WHITE);
    st7305_draw_text_scaled(8, 8, "rlcd_gb M2", ST7305_BLACK, 2);
    st7305_draw_text_utf8(8, 28, "游戏列表", ST7305_BLACK, 1);   /* 中文字库验证 */
    if (g_sd_ok) {
        char line[40];
        snprintf(line, sizeof(line), "SD:OK  ROMs:%d", g_file_count);
        st7305_draw_text_scaled(8, 50, line, ST7305_BLACK, 2);
        for (int i = 0; i < g_file_count && i < 10; i++) {
            /* UTF-8 完整文件名（支持中文，16x16 行高 20px） */
            st7305_draw_text_utf8(8, 72 + i * 20, g_files[i].name, ST7305_BLACK, 1);
        }
    } else {
        st7305_draw_text_scaled(8, 50, "SD: FAIL", ST7305_BLACK, 2);
    }
}

/* ==================== 基础自检项（M0 演示） ==================== */

static int test_psram(void)
{
    size_t total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    ESP_LOGI(TAG, "PSRAM total = %u KB", (unsigned)(total / 1024));
    return (total >= 7 * 1024 * 1024) ? 0 : -1;
}

static int test_cpu_freq(void)
{
    uint32_t freq = 0;
    esp_clk_tree_src_get_freq_hz(SOC_MOD_CLK_CPU, ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED,
                                 &freq);
    ESP_LOGI(TAG, "CPU freq = %lu MHz", (unsigned long)(freq / 1000000));
    return (freq >= 200 * 1000000) ? 0 : -1;
}

/* ==================== console 命令 ==================== */

static int cmd_selftest(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return selftest_cmd_handler();
}

static int cmd_version(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    esp_chip_info_t info;
    esp_chip_info(&info);
    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);
    printf("IDF Version: %s\n", esp_get_idf_version());
    printf("Chip: %s, %d cores, rev %d\n",
           CONFIG_IDF_TARGET, info.cores, info.revision);
    printf("Flash: %u MB\n", (unsigned)(flash_size / (1024 * 1024)));
    return 0;
}

/* 显示切换（抽线诊断用）：pat=网格测试图, info=信息页, black/white=纯色 */
static int cmd_screen(int argc, char **argv)
{
    if (argc >= 2) {
        if (strcmp(argv[1], "pat") == 0) {
            draw_test_pattern();
            st7305_display();
            ESP_LOGI(TAG, "screen -> test pattern");
            return 0;
        } else if (strcmp(argv[1], "info") == 0) {
            draw_info_screen();
            st7305_display();
            ESP_LOGI(TAG, "screen -> info");
            return 0;
        } else if (strcmp(argv[1], "black") == 0) {
            st7305_fill(ST7305_BLACK);
            st7305_display();
            ESP_LOGI(TAG, "screen -> black");
            return 0;
        } else if (strcmp(argv[1], "white") == 0) {
            draw_white_test();               /* 纯白 + 四角黑块 */
            st7305_display();
            ESP_LOGI(TAG, "screen -> white (corners black)");
            return 0;
        }
    }
    printf("usage: screen <pat|info|black|white>\n");
    return 1;
}

/* 动态调整 ST7305 帧率寄存器 0xB2（抽线/残影诊断） */
static int cmd_freq(int argc, char **argv)
{
    if (argc >= 2) {
        unsigned v = (unsigned)strtoul(argv[1], NULL, 16);
        if (v <= 0xff) {
            st7305_set_frame_rate((uint8_t)v);
            return 0;
        }
    }
    printf("usage: freq <hex>\n"
           "  freq 12  -> U8G2 官方 300x400 调校值（推荐）\n"
           "  freq 5   -> 官方出厂固件值\n"
           "  freq 2   -> Waveshare 例程默认（疑似低频→抽线）\n");
    return 1;
}

static void register_console_commands(void)
{
    const esp_console_cmd_t selftest_cmd = {
        .command = "selftest",
        .help = "Run all registered device self-tests",
        .hint = NULL,
        .func = &cmd_selftest,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&selftest_cmd));

    const esp_console_cmd_t version_cmd = {
        .command = "version",
        .help = "Print chip / IDF version info",
        .hint = NULL,
        .func = &cmd_version,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&version_cmd));

    const esp_console_cmd_t screen_cmd = {
        .command = "screen",
        .help = "Switch display: screen pat|info (pattern / info page)",
        .hint = NULL,
        .func = &cmd_screen,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&screen_cmd));
    const esp_console_cmd_t freq_cmd = {
        .command = "freq",
        .help = "Set ST7305 frame rate reg 0xB2: freq <hex> (12/5/2)",
        .hint = NULL,
        .func = &cmd_freq,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&freq_cmd));}

/* ==================== M6: ESP-NOW 键盘 → 模拟器输入 ==================== */
/* Cardputer 已映射好 GB 键码(方向/WASD→0xB4-0xB7, K/X→A, J/Z→B, 1/Enter→START, 2/Tab→SELECT)
 * 这里把协议键码转成 gb_core 的 GB_INPUT_* 位掩码，注入模拟器（边沿由 Cardputer 端保证） */
static uint8_t espnow_key_to_gb_input(uint8_t key)
{
    switch (key) {
        case KB_KEY_UP:     return GB_INPUT_UP;
        case KB_KEY_DOWN:   return GB_INPUT_DOWN;
        case KB_KEY_LEFT:   return GB_INPUT_LEFT;
        case KB_KEY_RIGHT:  return GB_INPUT_RIGHT;
        case GB_KEY_A:      return GB_INPUT_A;
        case GB_KEY_B:      return GB_INPUT_B;
        case GB_KEY_START:  return GB_INPUT_START;
        case GB_KEY_SELECT: return GB_INPUT_SELECT;
        default:            return 0;
    }
}

/* 系统命令处理：音量+/音量-/静音（菜单和游戏共用）
 * 步进 ±5 与 Cardputer 端一致（两端音量数值同步） */
static void handle_system_cmd(uint8_t key)
{
    switch (key) {
    case KB_CMD_VOL_UP:
        audio_out_set_volume(audio_out_get_volume() + 5);
        ESP_LOGI(TAG, "VOL+ -> %d", audio_out_get_volume());
        break;
    case KB_CMD_VOL_DOWN:
        audio_out_set_volume(audio_out_get_volume() - 5);
        ESP_LOGI(TAG, "VOL- -> %d", audio_out_get_volume());
        break;
    case KB_CMD_MUTE:
        audio_out_set_muted(!audio_out_is_muted());
        ESP_LOGI(TAG, "MUTE -> %s", audio_out_is_muted() ? "ON" : "OFF");
        break;
    default:
        break;
    }
}

static void input_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "input task started (ESP-NOW -> gb_engine)");
    while (1) {
        espnow_kb_event_t evt;
        if (espnow_kb_get_event(&evt, pdMS_TO_TICKS(100)) == ESP_OK) {
            if (evt.type == ESPNOW_KB_EVT_STATE) {
                /* 状态快照：整体替换，解决丢包导致按键卡住 */
                gb_core_set_joypad_state(evt.gb_mask);
            } else if (evt.type == ESPNOW_KB_EVT_KEY) {
                /* 复位命令（Cardputer 按 '=' 触发） */
                if (evt.key == 0xFE) {
                    ESP_LOGW(TAG, "RESET command received, restarting...");
                    audio_out_stop();
                    vTaskDelay(pdMS_TO_TICKS(200));
                    esp_restart();
                }
                if (evt.pressed) {
                    handle_system_cmd(evt.key);
                }
                uint8_t mask = espnow_key_to_gb_input(evt.key);
                if (mask != 0) {
                    gb_core_set_joypad(mask, evt.pressed);
                }
            }
        }
    }
}

/* ==================== M4: ROM 选择菜单 ==================== */
/* 启动时扫描 TF 卡 .gb 文件，用 Cardputer 键盘选择（白底黑字，变化时刷新） */
static int g_menu_idx = 0;
static int g_menu_scroll = 0;

/* TF 卡热插拔状态（菜单中拔卡→提示；插卡→自动恢复进菜单） */
static bool s_sd_present = true;   /* 启动进菜单时卡必然在（wait_sd_task 保证） */
static int  s_sd_retry = 0;

/* 目录浏览状态：当前目录（相对 /sdcard）+ 当前目录条目 */
static char g_cur_dir[128] = "";
static tf_dir_item_t g_items[MAX_GAMES];
static int g_item_count = 0;
/* 目录浏览栈：记录每层进入时的路径与选中索引（B 返回时恢复光标位置） */
#define DIR_STACK_MAX 8
static char g_dir_stack[DIR_STACK_MAX][128];
static int  g_dir_stack_idx[DIR_STACK_MAX];
static int  g_dir_depth = 0;

/* 游戏运行状态（板载按键返回菜单用） */
static bool s_in_game = false;
static TaskHandle_t s_input_handle = NULL;

/* 图形测试模式状态 */
static bool s_test_mode = false;
static int  s_test_pattern = 0;   /* 0=网格 1=全黑 2=全白 3=棋盘格 */

static const char *const s_pattern_names[] = { "GRID", "BLACK", "WHITE", "CHECK" };

/* 菜单底部状态栏：连接状态 + 电量 + 音量/静音（Cardputer 心跳 3s） */
static void draw_kb_status(void)
{
    char line[24];
    uint32_t age = espnow_kb_last_rx_age_ms();
    bool on = (age < 12000);   /* 心跳 5s，>12s 视为断开 */
    /* 行1：连接状态 + 音量 */
    st7305_fill_rect(230, 260, 162, 16, ST7305_BLACK);
    snprintf(line, sizeof(line), "%s  VOL:%d%s",
             on ? "KB:ON" : "KB:OFF",
             audio_out_get_volume(),
             audio_out_is_muted() ? " MUT" : "");
    st7305_draw_text_scaled(236, 261, line, ST7305_WHITE, 1);
    /* 行2：电量（电压启发式：≥4.05V 显示 CHG） */
    st7305_fill_rect(230, 278, 162, 16, ST7305_BLACK);
    snprintf(line, sizeof(line), "BAT:%u%%%s",
             battery_get_level(),
             battery_is_charging() ? " CHG" : "");
    st7305_draw_text_scaled(236, 279, line, ST7305_WHITE, 1);
}

static void draw_menu(void);          /* 前置声明（目录浏览辅助函数调用） */
static void draw_no_sd_screen(void);  /* 前置声明（start_selected_game 调用） */

/* 重新扫描当前目录到 g_items（进入/返回/插卡时调用） */
static void reload_dir(void)
{
    g_item_count = tfcard_list_dir(g_cur_dir, g_items, MAX_GAMES);
    if (g_item_count < 0) {
        g_item_count = 0;
    }
    g_menu_idx = 0;
    g_menu_scroll = 0;
}

/* 进入选中的文件夹（A）：压栈记录父目录与选中索引，返回时可恢复 */
static void enter_selected_dir(void)
{
    if (g_item_count <= 0 || g_menu_idx >= g_item_count || !g_items[g_menu_idx].is_dir) {
        return;
    }
    if (g_dir_depth >= DIR_STACK_MAX) {
        return;
    }
    /* 压栈：父目录路径 + 进入前选中的文件夹索引 */
    memcpy(g_dir_stack[g_dir_depth], g_cur_dir, sizeof(g_dir_stack[0]));
    g_dir_stack_idx[g_dir_depth] = g_menu_idx;
    g_dir_depth++;
    /* 进入子目录 */
    size_t need = strlen(g_cur_dir) + strlen(g_items[g_menu_idx].name) + 2;
    if (need >= sizeof(g_cur_dir)) {
        return;
    }
    if (g_cur_dir[0]) {
        strcat(g_cur_dir, "/");
    }
    strcat(g_cur_dir, g_items[g_menu_idx].name);
    reload_dir();
    draw_menu();
}

/* 返回上级目录（B）：弹栈恢复父目录，并让光标回到进入前选中的文件夹 */
static void go_back_dir(void)
{
    if (g_dir_depth <= 0) {
        return;   /* 已在根目录，无上级 */
    }
    g_dir_depth--;
    memcpy(g_cur_dir, g_dir_stack[g_dir_depth], sizeof(g_cur_dir));
    reload_dir();
    /* 恢复进入前的选中索引（防御越界） */
    g_menu_idx = g_dir_stack_idx[g_dir_depth];
    if (g_menu_idx >= g_item_count) {
        g_menu_idx = g_item_count - 1;
    }
    if (g_menu_idx < 0) {
        g_menu_idx = 0;
    }
    /* 调整滚动使选中的文件夹可见 */
    if (g_menu_idx < g_menu_scroll) {
        g_menu_scroll = g_menu_idx;
    } else if (g_menu_idx >= g_menu_scroll + 10) {
        g_menu_scroll = g_menu_idx - 9;
    }
    draw_menu();
}

/* 启动选中的游戏（A/START，须为文件） */
static void start_selected_game(void)
{
    if (g_item_count <= 0 || g_menu_idx >= g_item_count || g_items[g_menu_idx].is_dir) {
        return;
    }
    char path[256];
    memcpy(path, "/sdcard/", 8);
    size_t off = 8;
    if (g_cur_dir[0]) {
        size_t dl = strlen(g_cur_dir);
        memcpy(path + off, g_cur_dir, dl);
        off += dl;
        path[off++] = '/';
    }
    size_t nl = strlen(g_items[g_menu_idx].name);
    memcpy(path + off, g_items[g_menu_idx].name, nl);
    off += nl;
    path[off] = '\0';
    ESP_LOGI(TAG, "loading ROM: %s", path);
    if (gb_core_load_rom(path) == ESP_OK) {
        audio_out_resume();   /* 回菜单后再次进游戏，恢复声音 */
        gb_core_start();
        xTaskCreate(input_task, "input", 3072, NULL, 6, &s_input_handle);
        s_in_game = true;
        vTaskDelete(NULL);   /* 菜单任务结束 */
    } else {
        ESP_LOGE(TAG, "gb_core_load_rom failed");
        /* 卡被拔或 ROM 损坏：提示后回菜单 */
        draw_no_sd_screen();
        vTaskDelay(pdMS_TO_TICKS(1500));
        draw_menu();
    }
}

static void draw_menu(void)
{
    st7305_fill(ST7305_WHITE);
    /* 标题：当前路径 */
    char title[140];
    if (g_cur_dir[0]) {
        title[0] = '/';
        memcpy(title + 1, g_cur_dir, strlen(g_cur_dir) + 1);
    } else {
        memcpy(title, "SD ROOT", sizeof("SD ROOT"));
    }
    st7305_draw_text_scaled(8, 8, title, ST7305_BLACK, 2);
    const int visible = 10;
    for (int i = 0; i < visible; i++) {
        int idx = g_menu_scroll + i;
        if (idx >= g_item_count) break;
        int y = 44 + i * 20;
        char disp[48];
        if (g_items[idx].is_dir) {
            /* 文件夹：[名称] */
            size_t nl = strlen(g_items[idx].name);
            size_t cp = nl < 42 ? nl : 42;
            disp[0] = '[';
            memcpy(disp + 1, g_items[idx].name, cp);
            disp[1 + cp] = ']';
            disp[2 + cp] = '\0';
        } else {
            size_t nl = strlen(g_items[idx].name);
            size_t cp = nl < 44 ? nl : 44;
            memcpy(disp, g_items[idx].name, cp);
            disp[cp] = '\0';
        }
        if (idx == g_menu_idx) {
            st7305_fill_rect(8, y, 360, 18, ST7305_BLACK);      /* 反色选中 */
            st7305_draw_text_utf8(10, y + 1, disp, ST7305_WHITE, 1);
        } else {
            st7305_draw_text_utf8(8, y + 1, disp, ST7305_BLACK, 1);
        }
    }
    char nav[48];
    snprintf(nav, sizeof(nav), "A=enter/play B=back %d/%d", g_menu_idx + 1, g_item_count);
    st7305_draw_text_scaled(8, 44 + visible * 20, nav, ST7305_BLACK, 1);
    st7305_draw_text_scaled(8, 260, "SEL=TEST", ST7305_BLACK, 1);
    draw_kb_status();
    st7305_display();
}

/* 图形测试图案（菜单 SELECT 进入）：0=网格 1=全黑 2=全白 3=棋盘格 */
static void draw_test_page(void)
{
    st7305_fill(ST7305_WHITE);
    switch (s_test_pattern) {
    case 0:   /* 网格：20px 间隔 1px 黑线 */
        for (uint16_t x = 0; x <= ST7305_WIDTH; x += 20) {
            st7305_vline(x, 0, ST7305_HEIGHT, ST7305_BLACK);
        }
        for (uint16_t y = 0; y <= ST7305_HEIGHT; y += 20) {
            st7305_hline(0, y, ST7305_WIDTH, ST7305_BLACK);
        }
        break;
    case 1:   /* 全黑 */
        st7305_fill(ST7305_BLACK);
        break;
    case 2:   /* 全白 */
        st7305_fill(ST7305_WHITE);
        break;
    case 3:   /* 棋盘格：25px 黑白块 */
        for (uint16_t y = 0; y < ST7305_HEIGHT; y += 25) {
            for (uint16_t x = 0; x < ST7305_WIDTH; x += 25) {
                if (((x / 25) + (y / 25)) & 1) {
                    st7305_fill_rect(x, y, 25, 25, ST7305_BLACK);
                }
            }
        }
        break;
    }
    char line[40];
    snprintf(line, sizeof(line), "TEST: %s   < > switch  SEL=exit",
             s_pattern_names[s_test_pattern]);
    st7305_draw_text_scaled(8, 8, line, ST7305_BLACK, 1);
    st7305_display();
}

/* 无 TF 卡提示页（启动时卡未插入/接触不良） */
static void draw_no_sd_screen(void)
{
    st7305_fill(ST7305_WHITE);
    st7305_draw_text_scaled(8, 8, "NO TF CARD", ST7305_BLACK, 2);
    st7305_draw_text_scaled(8, 44, "Please insert TF card", ST7305_BLACK, 1);
    st7305_draw_text_scaled(8, 56, "waiting...", ST7305_BLACK, 1);
    st7305_display();
}

static void menu_task(void *arg)
{
    (void)arg;
    g_cur_dir[0] = '\0';      /* 从根目录开始浏览 */
    g_dir_depth = 0;
    reload_dir();
    draw_menu();
    ESP_LOGI(TAG, "menu started, %d item(s)", g_item_count);

    uint8_t prev_mask = 0;
    uint32_t last_status_ms = 0;
    while (1) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        espnow_kb_event_t evt;
        if (espnow_kb_get_event(&evt, pdMS_TO_TICKS(50)) == ESP_OK) {
            if (evt.type == ESPNOW_KB_EVT_STATE) {
                uint8_t cur = evt.gb_mask;
                uint8_t pressed = (uint8_t)(cur & ~prev_mask);   /* 边沿：新按下 */
                if (s_test_mode) {
                    /* 图形测试：方向键切换图案，SELECT 退出 */
                    if (pressed & GB_INPUT_LEFT) {
                        s_test_pattern = (s_test_pattern + 3) % 4;
                        draw_test_page();
                    }
                    if (pressed & GB_INPUT_RIGHT) {
                        s_test_pattern = (s_test_pattern + 1) % 4;
                        draw_test_page();
                    }
                    if (pressed & GB_INPUT_SELECT) {
                        s_test_mode = false;
                        draw_menu();
                    }
                } else if (s_sd_present) {
                    /* 无卡（s_sd_present=false）时不响应菜单操作，仅等待插卡 */
                    if (pressed & GB_INPUT_SELECT) {
                        s_test_mode = true;
                        s_test_pattern = 0;
                        draw_test_page();
                    }
                    if (pressed & GB_INPUT_UP) {
                        if (g_menu_idx > 0) {
                            g_menu_idx--;
                            if (g_menu_idx < g_menu_scroll) { g_menu_scroll--; }
                            draw_menu();
                        }
                    }
                    if (pressed & GB_INPUT_DOWN) {
                        if (g_menu_idx < g_item_count - 1) {
                            g_menu_idx++;
                            if (g_menu_idx >= g_menu_scroll + 10) { g_menu_scroll++; }
                            draw_menu();
                        }
                    }
                    /* A：进入文件夹 / 启动游戏 */
                    if (pressed & GB_INPUT_A) {
                        if (g_item_count > 0 && g_menu_idx < g_item_count) {
                            if (g_items[g_menu_idx].is_dir) {
                                enter_selected_dir();
                            } else {
                                start_selected_game();
                            }
                        }
                    }
                    /* B：返回上级目录 */
                    if (pressed & GB_INPUT_B) {
                        go_back_dir();
                    }
                    /* START：兼容（进入/启动） */
                    if (pressed & GB_INPUT_START) {
                        if (g_item_count > 0 && g_menu_idx < g_item_count) {
                            if (g_items[g_menu_idx].is_dir) {
                                enter_selected_dir();
                            } else {
                                start_selected_game();
                            }
                        }
                    }
                }
                prev_mask = cur;
            } else if (evt.type == ESPNOW_KB_EVT_KEY) {
                if (evt.key == 0xFE) {
                    ESP_LOGW(TAG, "RESET command received, restarting...");
                    audio_out_stop();
                    vTaskDelay(pdMS_TO_TICKS(100));
                    esp_restart();
                }
                if (evt.pressed) {
                    handle_system_cmd(evt.key);
                }
            }
        }
        /* 每 1s：刷新键盘状态 + TF 卡热插拔检测 */
        if (!s_test_mode && (now_ms - last_status_ms >= 1000)) {
            last_status_ms = now_ms;
            if (!s_sd_present) {
                /* 无卡：每 2s 尝试重挂载并重新扫描，成功自动回菜单 */
                if (++s_sd_retry >= 2) {
                    s_sd_retry = 0;
                    if (tfcard_init() == ESP_OK) {
                        /* 插卡后回根目录重新浏览（目录栈重置） */
                        g_cur_dir[0] = '\0';
                        g_dir_depth = 0;
                        reload_dir();
                        if (g_item_count > 0) {
                            ESP_LOGI(TAG, "TF card re-inserted");
                            s_sd_present = true;
                            draw_menu();
                        } else {
                            ESP_LOGW(TAG, "TF card mounted but empty");
                        }
                    }
                }
            } else if (!tfcard_check()) {
                /* 卡被拔出：卸载 + 显示提示 */
                ESP_LOGW(TAG, "TF card removed");
                tfcard_unmount();
                s_sd_present = false;
                draw_no_sd_screen();
            } else {
                draw_kb_status();
                st7305_display();
            }
        }
    }
}

/* ==================== 板载按键 ==================== */
/* 以屏幕正面为准：正面左侧键(GPIO18)=回到菜单；正面右侧键(GPIO0)=一键静音
 * 中间键连 CHIP_PU = 硬件电源键（按下掉电/松手上电，天然开关机，无需软件） */
#define KEY_LEFT_GPIO    18    /* 正面左侧 → 返回菜单 */
#define KEY_RIGHT_GPIO   0     /* 正面右侧 → 静音切换 */

static void return_to_menu(void)
{
    if (!s_in_game) {
        return;
    }
    ESP_LOGI(TAG, "left key: return to menu");
    gb_core_stop();
    audio_out_stop();
    if (s_input_handle != NULL) {
        vTaskDelete(s_input_handle);
        s_input_handle = NULL;
    }
    s_in_game = false;
    vTaskDelay(pdMS_TO_TICKS(300));   /* 等 gb_emu 任务退出 */
    xTaskCreate(menu_task, "menu", 4096, NULL, 5, NULL);
}

static void gpio_key_task(void *arg)
{
    (void)arg;
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << KEY_LEFT_GPIO) | (1ULL << KEY_RIGHT_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    ESP_LOGI(TAG, "gpio keys ready (GPIO0=menu, GPIO18=reset)");

    bool prev_l = true, prev_r = true;
    while (1) {
        bool l = gpio_get_level(KEY_LEFT_GPIO) == 1;
        bool r = gpio_get_level(KEY_RIGHT_GPIO) == 1;
        if (!l && prev_l) {
            ESP_LOGI(TAG, "GPIO0 pressed");
            return_to_menu();
        }
        if (!r && prev_r) {
            ESP_LOGI(TAG, "GPIO18 pressed -> mute toggle");
            audio_out_set_muted(!audio_out_is_muted());
        }
        prev_l = l;
        prev_r = r;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/* ==================== 等待 TF 卡任务 ==================== */
/* 启动时若卡未插入：显示"请插入TF卡"提示，每 2 秒自动重试挂载
 * （esp_vfs_fat_sdmmc_mount 失败会自行 deinit 主机，重复调用安全）；
 * 插入成功后自动进入 ROM 菜单。 */
static void wait_sd_task(void *arg)
{
    (void)arg;
    int sec = 0;
    while (1) {
        if (tfcard_init() == ESP_OK) {
            ESP_LOGI(TAG, "TF card ready, starting menu");
            xTaskCreate(menu_task, "menu", 4096, NULL, 5, NULL);
            xTaskCreate(gpio_key_task, "gpio_key", 4096, NULL, 7, NULL);
            vTaskDelete(NULL);
            return;
        }
        /* 每 2 秒重试挂载，同时刷新提示页 */
        if ((sec & 1) == 0) {
            draw_no_sd_screen();
        }
        sec++;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* ==================== app_main ==================== */

void app_main(void)
{
    printf("\n==========================================\n");
    printf("  rlcd_gb — Pico-GB for ESP32-S3-RLCD-4.2\n");
    printf("  M1: ST7305 点亮 (build: %s %s)\n", __DATE__, __TIME__);
    printf("==========================================\n");

    /* 注册基础自检项（M0 基础设施；后续组件自行注册） */
    selftest_register("core_psram", test_psram);
    selftest_register("core_cpu_freq", test_cpu_freq);

    /* ---- M1: ST7305 初始化 ---- */
    if (st7305_init() == ESP_OK) {
        selftest_register("lcd_refresh_bandwidth", test_lcd_refresh_bandwidth);

#if STATIC_TEST
        /* 闪烁对照实验：纯静态画面（无 I2C、无刷新），验证闪烁是否与
         * CardKB I2C 读取活动（GPIO13/14 紧邻 SPI 引脚）相关 */
        st7305_fill(ST7305_WHITE);
        st7305_draw_text_scaled(8, 8, "STATIC V5.2", ST7305_BLACK, 2);
        st7305_draw_text_scaled(8, 36, "no i2c, no refresh", ST7305_BLACK, 1);
        st7305_draw_text_scaled(8, 64, "Key: --", ST7305_BLACK, 2);
        st7305_display();
        ESP_LOGI(TAG, "STATIC V5.2 screen (no I2C, no refresh)");
#else
        /* M4: ROM 菜单 → 选择游戏 → 模拟器
         * M6: Cardputer 无线键盘（ESP-NOW）控制
         * M8: 音频（I2S + ES8311）——失败不阻塞，游戏静音继续 */
        if (audio_out_init() != ESP_OK) {
            ESP_LOGW(TAG, "audio init failed, playing silent");
        }
        /* 电池（GPIO4 = ADC1_CH3，分压 3 倍） */
        battery_init(&(battery_cfg_t){.gpio = 4, .channel = 3, .ratio = 3.0f});
        ESP_ERROR_CHECK(espnow_kb_init());
        /* TF 卡：有卡直接进 ROM 菜单；没卡显示"请插入TF卡"并自动检测，插入后进入 */
        xTaskCreate(wait_sd_task, "wait_sd", 4096, NULL, 5, NULL);
#endif
    } else {
        ESP_LOGE(TAG, "ST7305 init failed");
    }

    /* 控制台 */
    register_console_commands();

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "rlcd_gb>";
    repl_config.max_cmdline_length = 128;

    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    esp_console_repl_t *repl = NULL;
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart_config, &repl_config, &repl));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));

    ESP_LOGI(TAG, "Console started. Type 'help' or 'selftest'.");
}
