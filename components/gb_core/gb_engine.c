/**
 * gb_engine.c — Peanut-GB 模拟器核心集成（Pico-GB → ESP32-S3 移植）
 *
 * ⚠️ 此文件是唯一包含 peanut_gb.h 的翻译单元（该头文件为 header-only 全实现，
 *    多文件包含会导致重复定义）。
 *
 * 配置：ENABLE_LCD=1 / ENABLE_SOUND=1（minigb_apu + audio_out）/ ENABLE_SDCARD=0
 * 性能：HIGH_LCD_ACCURACY=0 + 12_COLOUR=0（简化 LCD 模拟，实测纯 CPU 模拟 100+fps，
 *       瓶颈在精确 LCD 模拟；DMG 四色下视觉无差异）
 */
#define ENABLE_LCD     1
#define ENABLE_SOUND   1
#define ENABLE_SDCARD  0
#define PEANUT_GB_HIGH_LCD_ACCURACY 0
#define PEANUT_GB_12_COLOUR 0
#define PEANUT_GB_USE_BIOS 0

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include "gb_core.h"

/* ENABLE_SOUND=1 时 peanut_gb.h 内部函数会调用 audio_read/audio_write，
 * 必须在包含该头之前给出前置声明（官方 peanut_sdl.c 同样做法）。 */
static uint8_t audio_read(uint16_t addr);
static void audio_write(uint16_t addr, uint8_t val);

#include "peanut_gb.h"
#include "st7305_lcd.h"
#include "dither.h"
#include "minigb_apu.h"
#include "audio_out.h"
#include "battery.h"

static const char *TAG = "gb_core";

/* 游戏区 2x 放大：320x288，横屏 400x300 居中 */
#define GB_OFFSET_X   40u
#define GB_OFFSET_Y   6u

static uint8_t *s_rom = NULL;         /* ROM 数据（PSRAM） */
#define CART_RAM_SIZE (128 * 1024)    /* 存档 RAM：128KB（支持 GBC 大存档如 MBC5），PSRAM */
static uint8_t *s_ram = NULL;         /* 存档 RAM（PSRAM） */
static struct gb_s s_gb;

/* ================= Peanut-GB 回调 ================= */

static uint8_t gb_rom_read(struct gb_s *gb, const uint_fast32_t addr)
{
    (void)gb;
    return s_rom[addr];
}

static uint8_t gb_cart_ram_read(struct gb_s *gb, const uint_fast32_t addr)
{
    (void)gb;
    return s_ram[addr];
}

static void gb_cart_ram_write(struct gb_s *gb, const uint_fast32_t addr,
                              const uint8_t val)
{
    (void)gb;
    s_ram[addr] = val;
}

static void gb_error(struct gb_s *gb, const enum gb_error_e gb_err,
                     const uint16_t addr)
{
    (void)gb;
    ESP_LOGE(TAG, "GB error %d at %04X", (int)gb_err, addr);
}

/* ================= APU 音频（minigb_apu） ================= */

static struct minigb_apu_ctx s_apu;
/* 每帧音频缓冲：立体声交织 int16（AUDIO_SAMPLES_TOTAL = AUDIO_SAMPLES*2） */
static int16_t s_audio_buf[AUDIO_SAMPLES_TOTAL];

/* Peanut-GB ENABLE_SOUND=1 时，0xFF10-0xFF3F 声音寄存器读写转发到这里 */
static uint8_t audio_read(uint16_t addr)
{
    return minigb_apu_audio_read(&s_apu, addr);
}

static void audio_write(uint16_t addr, uint8_t val)
{
    minigb_apu_audio_write(&s_apu, addr, val);
}

/* ================= LCD 行回调（显示管线） ================= */

/* 8x8 Bayer 阈值（同 dither.c），内联查表避免函数调用开销 */
static const uint8_t s_bayer8[8][8] = {
    {  0, 32,  8, 40,  2, 34, 10, 42 },
    { 48, 16, 56, 24, 50, 18, 58, 26 },
    { 12, 44,  4, 36, 14, 46,  6, 38 },
    { 60, 28, 52, 20, 62, 30, 54, 22 },
    {  3, 35, 11, 43,  1, 33,  9, 41 },
    { 51, 19, 59, 27, 49, 17, 57, 25 },
    { 15, 47,  7, 39, 13, 45,  5, 37 },
    { 63, 31, 55, 23, 61, 29, 53, 21 },
};

static void lcd_draw_line(struct gb_s *gb, const uint8_t pixels[LCD_WIDTH],
                          const uint_fast8_t line)
{
    (void)gb;
    uint8_t bits[40];                     /* 320 像素（2x 放大） */
    memset(bits, 0, sizeof(bits));
    const uint8_t *brow = s_bayer8[line & 7u];
    for (uint16_t x = 0; x < LCD_WIDTH; x++) {
        uint8_t g = (uint8_t)(pixels[x] & 0x03u);
        uint8_t c;                        /* 反色后 1bit：1=白 */
        if (g == 0u) {
            c = 1u;
        } else if (g == 3u) {
            c = 0u;
        } else {
            /* 中间灰阶阈值比较（gray1→21, gray2→42） */
            uint8_t thr = (g == 1u) ? 21u : 42u;
            c = (brow[x & 7u] < thr) ? 0u : 1u;
        }
        if (c) {
            bits[(x * 2u) >> 3]      |= (uint8_t)(0x80u >> ((x * 2u) & 7u));
            bits[(x * 2u + 1u) >> 3] |= (uint8_t)(0x80u >> ((x * 2u + 1u) & 7u));
        }
    }
    /* 简单行缓冲：2 次 memcpy（微秒级），替代逐像素 PSRAM 读改写（~19ms） */
    st7305_write_game_line(GB_OFFSET_Y + line * 2u,      bits);
    st7305_write_game_line(GB_OFFSET_Y + line * 2u + 1u, bits);
}

/* ================= ROM 加载（TF 卡 VFS → PSRAM） ================= */

esp_err_t gb_core_load_rom(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        ESP_LOGE(TAG, "open %s failed", path);
        return ESP_ERR_NOT_FOUND;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 2 * 1024 * 1024) {
        ESP_LOGE(TAG, "bad ROM size %ld", size);
        fclose(f);
        return ESP_ERR_INVALID_SIZE;
    }
    if (s_rom != NULL) {
        heap_caps_free(s_rom);
        s_rom = NULL;
    }
    /* 存档 RAM：首次分配 128KB PSRAM（支持 GBC 大存档；复用不释放） */
    if (s_ram == NULL) {
        s_ram = heap_caps_malloc(CART_RAM_SIZE, MALLOC_CAP_SPIRAM);
        if (s_ram == NULL) {
            ESP_LOGE(TAG, "cart RAM alloc failed (%d B)", CART_RAM_SIZE);
            fclose(f);
            return ESP_ERR_NO_MEM;
        }
        ESP_LOGI(TAG, "cart RAM: %d KB PSRAM", CART_RAM_SIZE / 1024);
    }
    s_rom = heap_caps_malloc((size_t)size, MALLOC_CAP_SPIRAM);
    if (s_rom == NULL) {
        ESP_LOGE(TAG, "PSRAM alloc failed (%ld B)", size);
        fclose(f);
        return ESP_ERR_NO_MEM;
    }
    size_t rd = fread(s_rom, 1, (size_t)size, f);
    fclose(f);
    if (rd != (size_t)size) {
        heap_caps_free(s_rom);
        s_rom = NULL;
        ESP_LOGE(TAG, "read %zu/%ld bytes", rd, size);
        return ESP_ERR_INVALID_RESPONSE;
    }
    ESP_LOGI(TAG, "ROM loaded: %s (%ld B, PSRAM)", path, size);
    return ESP_OK;
}

/* ================= 状态栏显示（右侧栏 40px 宽） ================= */
/* FPS / 电量 / 音量三行，画到游戏简单行缓冲（display_game 一并上屏） */
static void draw_fps_overlay(uint32_t fps)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "FPS:%lu", (unsigned long)fps);
    st7305_fill_rect_game(ST7305_WIDTH - 40, 6, 40, 12, ST7305_WHITE);
    st7305_draw_text_game(ST7305_WIDTH - 40, 6, buf, ST7305_BLACK, 1);

    snprintf(buf, sizeof(buf), "BAT:%u", (unsigned)battery_get_level());
    st7305_fill_rect_game(ST7305_WIDTH - 40, 20, 40, 12, ST7305_WHITE);
    st7305_draw_text_game(ST7305_WIDTH - 40, 20, buf, ST7305_BLACK, 1);

    snprintf(buf, sizeof(buf), audio_out_is_muted() ? "MUT" : "V:%d",
             audio_out_get_volume());
    st7305_fill_rect_game(ST7305_WIDTH - 40, 34, 40, 12, ST7305_WHITE);
    st7305_draw_text_game(ST7305_WIDTH - 40, 34, buf, ST7305_BLACK, 1);
}

/* ================= 模拟主循环（专用任务） ================= */

/* 当前按下的键位掩码（1=按下，多任务原子更新） */
static volatile uint8_t s_input_mask = 0;
/* 停止标志（软返回菜单） */
static volatile bool s_stop = false;

void gb_core_stop(void)
{
    s_stop = true;
}

void gb_core_set_joypad(uint8_t joypad, bool pressed)
{
    if (pressed) {
        s_input_mask |= joypad;
    } else {
        s_input_mask &= (uint8_t)~joypad;
    }
}

void gb_core_set_joypad_state(uint8_t joypad_mask)
{
    s_input_mask = joypad_mask;
}

static void gb_emu_task(void *arg)
{
    (void)arg;
    memset(s_ram, 0, CART_RAM_SIZE);

    enum gb_init_error_e ret = gb_init(&s_gb, &gb_rom_read, &gb_cart_ram_read,
                                       &gb_cart_ram_write, &gb_error, NULL);
    if (ret != GB_INIT_NO_ERROR) {
        ESP_LOGE(TAG, "gb_init error %d", (int)ret);
        vTaskDelete(NULL);
        return;
    }
#if ENABLE_LCD
    gb_init_lcd(&s_gb, &lcd_draw_line);
#endif

    /* 初始白屏（避免启动残影） */
    st7305_fill(ST7305_WHITE);
    st7305_display();

    ESP_LOGI(TAG, "emulator started");
    minigb_apu_audio_init(&s_apu);
    uint_fast32_t frames = 0;
    uint64_t t0 = esp_timer_get_time();       /* 音频帧计时 */
    uint64_t t_total = t0;                    /* 全程平均帧率基准 */
    uint64_t t_last64 = t0;                   /* 最近 64 帧帧率基准 */
    uint64_t t_last30 = t0;                   /* 最近 30 帧帧率基准（屏幕显示） */
    /* 帧率目标：GB 原生 59.7fps 取整 60fps */
    const uint64_t frame_target_us = 1000000ull / 60;
    /* 音频欠账（微秒）：按每帧实际耗时累积，决定该生成多少帧音频 */
    uint64_t audio_owed_us = 0;
    const uint64_t frame_us = (uint64_t)AUDIO_SAMPLES * 1000000u / AUDIO_SAMPLE_RATE;
    /* 分段计时累计（每 64 帧打印平均） */
    uint64_t acc_sim_us = 0, acc_disp_us = 0, acc_audio_us = 0;

    while (1) {
        uint64_t f_start = esp_timer_get_time();
        if (s_stop) {
            ESP_LOGI(TAG, "emulator stopped");
            vTaskDelete(NULL);
            return;
        }
        s_gb.gb_frame = 0;
        do {
            __gb_step_cpu(&s_gb);
        } while (s_gb.gb_frame == 0);
        uint64_t t_sim_end = esp_timer_get_time();

        /* 应用真实输入（M6: Cardputer 无线键盘，按下=0/释放=1） */
        s_gb.direct.joypad_bits.a      = (s_input_mask & GB_INPUT_A)      ? 0 : 1;
        s_gb.direct.joypad_bits.b      = (s_input_mask & GB_INPUT_B)      ? 0 : 1;
        s_gb.direct.joypad_bits.select = (s_input_mask & GB_INPUT_SELECT) ? 0 : 1;
        s_gb.direct.joypad_bits.start  = (s_input_mask & GB_INPUT_START)  ? 0 : 1;
        s_gb.direct.joypad_bits.right  = (s_input_mask & GB_INPUT_RIGHT)  ? 0 : 1;
        s_gb.direct.joypad_bits.left   = (s_input_mask & GB_INPUT_LEFT)   ? 0 : 1;
        s_gb.direct.joypad_bits.up     = (s_input_mask & GB_INPUT_UP)     ? 0 : 1;
        s_gb.direct.joypad_bits.down   = (s_input_mask & GB_INPUT_DOWN)   ? 0 : 1;

        /* 整屏刷新（SPI DMA）：游戏简单行缓冲转换刷新；FPS 显示最近 30 帧瞬时 */
        if (frames % 30u == 0) {
            uint64_t now_d = esp_timer_get_time();
            uint32_t fps = (uint32_t)(30u * 1000000u /
                                      (uint32_t)(now_d - t_last30));
            t_last30 = now_d;
            draw_fps_overlay(fps);
        }
        st7305_display_game();
        uint64_t t_disp_end = esp_timer_get_time();

        /* ---- 音频：按实际帧耗时补足生成量，速度跟随模拟速度 ---- */
        uint64_t now_us = esp_timer_get_time();
        audio_owed_us += (now_us - t0);
        t0 = now_us;
        while (audio_owed_us >= frame_us) {
            minigb_apu_audio_callback(&s_apu, s_audio_buf);
            audio_out_write(s_audio_buf, sizeof(s_audio_buf));
            audio_owed_us -= frame_us;
        }
        /* 上限保护：若长时间落后（如显示极慢），丢弃欠账避免一次性填满 */
        if (audio_owed_us > frame_us * 8u) {
            audio_owed_us = frame_us * 8u;
        }
        uint64_t t_audio_end = esp_timer_get_time();

        /* 帧率限制到 60fps（GB 原生速度）：不占满 CPU1，音频速度随之正常 */
        {
            uint64_t spent = esp_timer_get_time() - f_start;
            if (spent < frame_target_us) {
                vTaskDelay(pdMS_TO_TICKS((uint32_t)((frame_target_us - spent) / 1000)));
            }
        }

        /* CPU1 的 IDLE 看门狗已关闭(sdkconfig) */
        frames++;
        acc_sim_us += (t_sim_end - f_start);
        acc_disp_us += (t_disp_end - t_sim_end);
        acc_audio_us += (t_audio_end - t_disp_end);
        if ((frames & 0x3Fu) == 0) {
            uint64_t now_l = esp_timer_get_time();
            uint32_t fps_inst = (uint32_t)(64u * 1000000u /
                                           (uint32_t)(now_l - t_last64));
            uint32_t fps_avg = (uint32_t)(frames * 1000000u /
                                          (uint32_t)(now_l - t_total));
            ESP_LOGI(TAG, "frames=%lu avg=%lu inst=%lu fps | sim=%luus disp=%luus "
                          "audio=%luus refresh=%luus",
                     (unsigned long)frames, (unsigned long)fps_avg,
                     (unsigned long)fps_inst,
                     (unsigned long)(acc_sim_us / 64),
                     (unsigned long)(acc_disp_us / 64),
                     (unsigned long)(acc_audio_us / 64),
                     (unsigned long)st7305_last_refresh_us());
            t_last64 = now_l;
            acc_sim_us = acc_disp_us = acc_audio_us = 0;
        }
    }
}

void gb_core_start(void)
{
    s_stop = false;
    /* 固定 CPU1：CPU0 留给 WiFi/ESP-NOW/控制台/输入任务，避免模拟死循环饿死系统 */
    xTaskCreatePinnedToCore(gb_emu_task, "gb_emu", 8192, NULL, 5, NULL, 1);
}
