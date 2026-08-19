/*
 * st7305_lcd.c — ST7305 全反射黑白屏驱动（C 移植）
 *
 * 移植自 Waveshare display_bsp.cpp：
 *   - SPI3_HOST + DMA，MOSI=12 / SCK=11 / DC=5 / CS=40 / RST=41
 *   - 横屏 400x300，1bpp，整屏缓冲 15000B 于 PSRAM
 *   - 像素映射（Landscape）：
 *       inv_y = 299 - y;  byte_x = x>>1;  block_y = inv_y>>2
 *       index = byte_x*75 + block_y
 *       bit   = 7 - (((inv_y&3)<<1) | (x&1))
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"

#include "st7305_lcd.h"
#include "font5x7.h"
#include "font_gb2312_16.h"

static const char *TAG = "st7305";

/* ---------- 引脚（见 user_config.h，保持一致） ---------- */
#define PIN_DC    5
#define PIN_CS    40
#define PIN_SCK   11
#define PIN_MOSI  12
#define PIN_RST   41

/* SPI 时钟：早期为排查 TIR 抽线降到 10MHz（当时 24MHz 疑时序不稳）。
 * 现显示方案已改为「反色 + 白底黑字 + Bayer 抖动」，抽线问题已通过反色规避，
 * 重新提频到 40MHz 以提升整屏刷新速率（15000B @10MHz=12ms → @40MHz=3ms），
 * 让模拟帧率/音频速度接近原生 GB 速度。若出现花屏/抽线回归可降回 24MHz。 */
#define SPI_CLK_HZ       (40 * 1000 * 1000)
#define LCD_SPI_HOST     SPI3_HOST

/* 横屏 1bpp 布局参数 */
#define H4 ((ST7305_HEIGHT) >> 2)   /* 75 */

static esp_lcd_panel_io_handle_t s_io = NULL;
static uint8_t *s_buf = NULL;                 /* 15000B 1bpp 帧缓冲（硬件布局，菜单/文本用） */
static uint8_t *g_buf = NULL;                 /* 15000B 游戏简单行缓冲（400px/行，memcpy 写入） */
static uint32_t s_last_refresh_us = 0;
static uint32_t s_spi_clk_hz = SPI_CLK_HZ;

/* 布局转换查表 [行r][组q][源字节b] = 该字节第 q 组 2 位放到输出字节 r 位置的贡献 */
static uint8_t s_conv_lut[4][4][256];

static void build_conv_lut(void)
{
    for (int r = 0; r < 4; r++) {
        for (int q = 0; q < 4; q++) {
            for (int b = 0; b < 256; b++) {
                /* 源字节 b 第 q 组 2 位 = 位 (7-2q),(6-2q)；移到输出字节 r 组位置 (7-2r),(6-2r) */
                s_conv_lut[r][q][b] = (uint8_t)(((b >> (6 - 2 * q)) & 3) << (6 - 2 * r));
            }
        }
    }
}

/* ================= 底层 SPI ================= */

static void lcd_set_reset_level(int level)
{
    gpio_set_level((gpio_num_t)PIN_RST, level ? 1 : 0);
}

static void lcd_reset(void)
{
    lcd_set_reset_level(1);
    vTaskDelay(pdMS_TO_TICKS(50));
    lcd_set_reset_level(0);
    vTaskDelay(pdMS_TO_TICKS(20));
    lcd_set_reset_level(1);
    vTaskDelay(pdMS_TO_TICKS(50));
}

static void lcd_send_cmd(uint8_t cmd)
{
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_io, cmd, NULL, 0));
}

static void lcd_send_data(uint8_t data)
{
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_io, -1, &data, 1));
}

static void lcd_send_buffer(const uint8_t *data, size_t len)
{
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(s_io, -1, data, len));
}

/* ================= 初始化序列 ================= */

static void lcd_init_sequence(void)
{
    lcd_reset();

    lcd_send_cmd(0xD6); lcd_send_data(0x17); lcd_send_data(0x02); /* NVM Load (Waveshare) */
    lcd_send_cmd(0xD1); lcd_send_data(0x01);                       /* Booster */
    lcd_send_cmd(0xC0); lcd_send_data(0x11); lcd_send_data(0x04);  /* Gate (Waveshare) */
    lcd_send_cmd(0xC1); lcd_send_data(0x69); lcd_send_data(0x69);
                        lcd_send_data(0x69); lcd_send_data(0x69);  /* VSHP (Waveshare) */
    lcd_send_cmd(0xC2); lcd_send_data(0x19); lcd_send_data(0x19);
                        lcd_send_data(0x19); lcd_send_data(0x19);
    lcd_send_cmd(0xC4); lcd_send_data(0x4B); lcd_send_data(0x4B);
                        lcd_send_data(0x4B); lcd_send_data(0x4B);
    lcd_send_cmd(0xC5); lcd_send_data(0x19); lcd_send_data(0x19);
                        lcd_send_data(0x19); lcd_send_data(0x19);
    lcd_send_cmd(0xD8); lcd_send_data(0x80); lcd_send_data(0xE9);
    lcd_send_cmd(0xB2); lcd_send_data(0x12);
    /* 帧率寄存器 0xB2 保持 U8G2 官方 300x400 调校值 0x12（HPM=32Hz,LPM=1Hz，三档对比最轻微）。
     * 可用 `freq <hex>` 命令运行时切换（2=Waveshare/5=出厂/12=U8G2）。 */
    lcd_send_cmd(0xB3); lcd_send_data(0xE5); lcd_send_data(0xF6);
                        lcd_send_data(0x05); lcd_send_data(0x46);
                        lcd_send_data(0x77); lcd_send_data(0x77);
                        lcd_send_data(0x77); lcd_send_data(0x77);
                        lcd_send_data(0x76); lcd_send_data(0x45);
    /* Update Period Gate EQ in HPM（Waveshare 参数：黑字略灰，但白底无白线。
     * U8G2 高对比度版会使黑字更深，但对比度提升后白底会显现 4 条 Common 线
     * 边界白线（位置固定）→ 用户选择接受略灰，回退 Waveshare 参数。
     * 后续显示开发需考虑此面板 4 条固定横线特性：避免大面积纯色、用抖动打散。） */
    lcd_send_cmd(0xB4); lcd_send_data(0x05); lcd_send_data(0x46);
                        lcd_send_data(0x77); lcd_send_data(0x77);
                        lcd_send_data(0x77); lcd_send_data(0x77);
                        lcd_send_data(0x76); lcd_send_data(0x45);
    lcd_send_cmd(0x62); lcd_send_data(0x32); lcd_send_data(0x03); lcd_send_data(0x1F);
    lcd_send_cmd(0xB7); lcd_send_data(0x13);
    lcd_send_cmd(0xB0); lcd_send_data(0x64);
    lcd_send_cmd(0x11); vTaskDelay(pdMS_TO_TICKS(200));            /* Sleep Out */
    lcd_send_cmd(0xC9); lcd_send_data(0x00);
    lcd_send_cmd(0x36); lcd_send_data(0x48);                       /* MADCTL 横屏 */
    lcd_send_cmd(0x3A); lcd_send_data(0x11);                       /* 1bpp */
    lcd_send_cmd(0xB9); lcd_send_data(0x20);
    lcd_send_cmd(0xB8); lcd_send_data(0x29);
    lcd_send_cmd(0x21);                                            /* Inv off */
    lcd_send_cmd(0x2A); lcd_send_data(0x12); lcd_send_data(0x2A);   /* Col 18..42 */
    lcd_send_cmd(0x2B); lcd_send_data(0x00); lcd_send_data(0xC7);   /* Page 0..199 */
    lcd_send_cmd(0x35); lcd_send_data(0x00);
    lcd_send_cmd(0xD0); lcd_send_data(0xFF);
    lcd_send_cmd(0x38);                                            /* Idle off */
    lcd_send_cmd(0x29);                                            /* Display ON */

    memset(s_buf, 0xff, ST7305_WIDTH * ST7305_HEIGHT / 8);         /* 清白 */
}

/* ================= 像素映射（Landscape 1bpp） ================= */

static void pixel_set(uint16_t x, uint16_t y, uint8_t color)
{
    if (x >= ST7305_WIDTH || y >= ST7305_HEIGHT) {
        return;
    }
    uint16_t inv_y = (ST7305_HEIGHT - 1) - y;
    uint32_t index = (uint32_t)(x >> 1) * H4 + (inv_y >> 2);
    uint8_t  bit   = 7 - (((inv_y & 3) << 1) | (x & 1));
    uint8_t  mask  = (uint8_t)(1u << bit);
    if (color) {
        s_buf[index] |= mask;
    } else {
        s_buf[index] &= (uint8_t)~mask;
    }
}

/* ================= 公开 API ================= */

esp_err_t st7305_init(void)
{
    spi_bus_config_t buscfg = {
        .sclk_io_num     = PIN_SCK,
        .mosi_io_num     = PIN_MOSI,
        .miso_io_num     = -1,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = ST7305_WIDTH * ST7305_HEIGHT,
    };
    esp_err_t ret = spi_bus_initialize(LCD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
        return ret;
    }

    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num      = PIN_DC,
        .cs_gpio_num      = PIN_CS,
        .pclk_hz          = SPI_CLK_HZ,
        .lcd_cmd_bits     = 8,
        .lcd_param_bits   = 8,
        .spi_mode         = 0,
        .trans_queue_depth = 10,
    };
    ret = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST,
                                   &io_config, &s_io);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_panel_io_spi failed: %s", esp_err_to_name(ret));
        return ret;
    }

    gpio_config_t gpio_conf = {
        .pin_bit_mask  = (1ULL << PIN_RST),
        .mode          = GPIO_MODE_OUTPUT,
        .pull_up_en    = GPIO_PULLUP_ENABLE,
        .pull_down_en  = GPIO_PULLDOWN_DISABLE,
        .intr_type     = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpio_conf));
    lcd_set_reset_level(1);

    /* 帧缓冲优先放内部 SRAM（DMA capable）：st7305_write_mono_line 每帧
     * 约 10 万次逐像素读-改-写，PSRAM 延迟 ~200ns/次 → 20ms+（帧率瓶颈）；
     * 内部 SRAM 快 10-50 倍，且 SPI DMA 从内部读取也更快。不足时回退 PSRAM。 */
    s_buf = heap_caps_malloc(ST7305_WIDTH * ST7305_HEIGHT / 8,
                             MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (s_buf == NULL) {
        s_buf = heap_caps_malloc(ST7305_WIDTH * ST7305_HEIGHT / 8, MALLOC_CAP_SPIRAM);
    }
    if (s_buf == NULL) {
        ESP_LOGE(TAG, "framebuffer alloc failed (%d B)",
                 ST7305_WIDTH * ST7305_HEIGHT / 8);
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "framebuffer in %s",
             esp_ptr_internal(s_buf) ? "internal SRAM" : "PSRAM");

    /* 游戏简单行缓冲：行宽 50B（400px），供 GB 行回调 memcpy 高速写入 */
    g_buf = heap_caps_malloc(ST7305_WIDTH * ST7305_HEIGHT / 8,
                             MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (g_buf == NULL) {
        g_buf = heap_caps_malloc(ST7305_WIDTH * ST7305_HEIGHT / 8, MALLOC_CAP_SPIRAM);
    }
    if (g_buf == NULL) {
        ESP_LOGE(TAG, "game buffer alloc failed (%d B)",
                 ST7305_WIDTH * ST7305_HEIGHT / 8);
        return ESP_ERR_NO_MEM;
    }
    memset(g_buf, 0xff, ST7305_WIDTH * ST7305_HEIGHT / 8);   /* 0xff=白（bit1=白） */
    build_conv_lut();

    lcd_init_sequence();
    ESP_LOGI(TAG, "init ok (SPI %lu MHz, %dx%d 1bpp)",
             (unsigned long)(SPI_CLK_HZ / 1000000), ST7305_WIDTH, ST7305_HEIGHT);
    return ESP_OK;
}

void st7305_fill(uint8_t color)
{
    memset(s_buf, color, ST7305_WIDTH * ST7305_HEIGHT / 8);
}

void st7305_set_pixel(uint16_t x, uint16_t y, uint8_t color)
{
    pixel_set(x, y, color);
}

void st7305_write_mono_line(uint16_t y, uint16_t x0, const uint8_t *bits, uint16_t n)
{
    if (y >= ST7305_HEIGHT) {
        return;
    }
    uint16_t inv_y = (ST7305_HEIGHT - 1) - y;
    for (uint16_t i = 0; i < n; i++) {
        uint16_t x = x0 + i;
        if (x >= ST7305_WIDTH) {
            break;
        }
        uint8_t color = (uint8_t)((bits[i >> 3] >> (7 - (i & 7))) & 1u);
        uint32_t index = (uint32_t)(x >> 1) * H4 + (inv_y >> 2);
        uint8_t  bit   = 7 - (((inv_y & 3) << 1) | (x & 1));
        uint8_t  mask  = (uint8_t)(1u << bit);
        if (color) {
            s_buf[index] |= mask;
        } else {
            s_buf[index] &= (uint8_t)~mask;
        }
    }
}

/* 游戏简单行缓冲：40 字节（320 像素）memcpy 到 x=40 起（第 5 字节） */
void st7305_write_game_line(uint16_t y, const uint8_t *bits40)
{
    if (y >= ST7305_HEIGHT || g_buf == NULL) {
        return;
    }
    memcpy(&g_buf[y * (ST7305_WIDTH / 8) + 5], bits40, 40);
}

/* 简单行布局 → ST7305 硬件布局（2列×4行交织，H4=75），再整屏刷新
 * 按「源字节」驱动：每源字节 8 像素 = 4 个输出对，展开 4 行合并成 1 字节，
 * 迭代 75×50×4=15000 次（原 60000 次）。 */
void st7305_display_game(void)
{
    if (g_buf == NULL || s_buf == NULL) {
        return;
    }
    uint32_t t0 = esp_timer_get_time();
    for (uint16_t row4 = 0; row4 < H4; row4++) {
        const uint8_t *rows[4];
        for (uint8_t r = 0; r < 4; r++) {
            uint16_t y = (ST7305_HEIGHT - 1) - (uint16_t)(row4 * 4 + r);
            rows[r] = &g_buf[y * (ST7305_WIDTH / 8)];
        }
        for (uint16_t sb = 0; sb < (ST7305_WIDTH / 8); sb++) {
            uint8_t b0 = rows[0][sb], b1 = rows[1][sb];
            uint8_t b2 = rows[2][sb], b3 = rows[3][sb];
            for (uint8_t q = 0; q < 4; q++) {
                /* 查表：4 行各自第 q 组 2 位 → 输出字节（r=0..3 位置） */
                uint8_t v = (uint8_t)(s_conv_lut[0][q][b0] |
                                      s_conv_lut[1][q][b1] |
                                      s_conv_lut[2][q][b2] |
                                      s_conv_lut[3][q][b3]);
                s_buf[row4 + (uint16_t)(sb * 4 + q) * H4] = v;
            }
        }
    }
    lcd_send_cmd(0x2A);                      /* Column Address Set */
    lcd_send_data(0x12);
    lcd_send_data(0x2A);
    lcd_send_cmd(0x2B);                      /* Page Address Set */
    lcd_send_data(0x00);
    lcd_send_data(0xC7);
    lcd_send_cmd(0x2C);                      /* Memory Write */
    lcd_send_buffer(s_buf, ST7305_WIDTH * ST7305_HEIGHT / 8);
    s_last_refresh_us = (uint32_t)(esp_timer_get_time() - t0);
}

/* ================= 游戏简单行缓冲绘制（右侧栏 fps 等） ================= */

static void gbuf_set_pixel(uint16_t x, uint16_t y, uint8_t color)
{
    if (x >= ST7305_WIDTH || y >= ST7305_HEIGHT || g_buf == NULL) {
        return;
    }
    uint32_t idx = (uint32_t)y * (ST7305_WIDTH / 8) + (x >> 3);
    uint8_t mask = (uint8_t)(0x80u >> (x & 7u));
    if (color != 0u) {
        g_buf[idx] |= mask;              /* 白 */
    } else {
        g_buf[idx] &= (uint8_t)~mask;    /* 黑 */
    }
}

void st7305_fill_rect_game(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color)
{
    for (uint16_t j = 0; j < h; j++) {
        for (uint16_t i = 0; i < w; i++) {
            gbuf_set_pixel((uint16_t)(x + i), (uint16_t)(y + j), color);
        }
    }
}

void st7305_draw_text_game(uint16_t x, uint16_t y, const char *str, uint8_t color, uint8_t scale)
{
    if (scale < 1) {
        scale = 1;
    }
    uint16_t cx = x;
    while (*str != '\0') {
        char ch = *str;
        if (ch < 0x20 || ch > 0x7f) {
            ch = '?';
        }
        const uint8_t *glyph = &font5x7[(uint8_t)(ch - 0x20) * FONT5X7_WIDTH];
        for (int col = 0; col < FONT5X7_WIDTH; col++) {
            uint8_t line = glyph[col];
            for (int row = 0; row < FONT5X7_HEIGHT; row++) {
                if (line & (1u << row)) {
                    st7305_fill_rect_game((uint16_t)(cx + col * scale),
                                          (uint16_t)(y + row * scale),
                                          scale, scale, color);
                }
            }
        }
        cx += (uint16_t)((FONT5X7_WIDTH + 1) * scale);
        str++;
    }
}

void st7305_hline(uint16_t x, uint16_t y, uint16_t len, uint8_t color)
{
    for (uint16_t i = 0; i < len; i++) {
        pixel_set(x + i, y, color);
    }
}

void st7305_vline(uint16_t x, uint16_t y, uint16_t len, uint8_t color)
{
    for (uint16_t i = 0; i < len; i++) {
        pixel_set(x, y + i, color);
    }
}

void st7305_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color)
{
    for (uint16_t j = 0; j < h; j++) {
        for (uint16_t i = 0; i < w; i++) {
            pixel_set(x + i, y + j, color);
        }
    }
}

void st7305_draw_char(uint16_t x, uint16_t y, char ch, uint8_t color)
{
    if (ch < 0x20 || ch > 0x7f) {
        ch = '?';
    }
    const uint8_t *glyph = &font5x7[(uint8_t)(ch - 0x20) * FONT5X7_WIDTH];
    for (int col = 0; col < FONT5X7_WIDTH; col++) {
        uint8_t line = glyph[col];
        for (int row = 0; row < FONT5X7_HEIGHT; row++) {
            if (line & (1u << row)) {
                pixel_set(x + (uint16_t)col, y + (uint16_t)row, color);
            }
        }
    }
}

void st7305_draw_text(uint16_t x, uint16_t y, const char *str, uint8_t color)
{
    uint16_t cx = x;
    while (*str != '\0') {
        st7305_draw_char(cx, y, *str, color);
        cx += FONT5X7_WIDTH + 1;   /* 1px 字间距 */
        str++;
    }
}

void st7305_draw_char_scaled(uint16_t x, uint16_t y, char ch, uint8_t color, uint8_t scale)
{
    if (scale < 1) {
        scale = 1;
    }
    if (ch < 0x20 || ch > 0x7f) {
        ch = '?';
    }
    const uint8_t *glyph = &font5x7[(uint8_t)(ch - 0x20) * FONT5X7_WIDTH];
    for (int col = 0; col < FONT5X7_WIDTH; col++) {
        uint8_t line = glyph[col];
        for (int row = 0; row < FONT5X7_HEIGHT; row++) {
            if (line & (1u << row)) {
                st7305_fill_rect(x + (uint16_t)(col * scale),
                                 y + (uint16_t)(row * scale),
                                 scale, scale, color);
            }
        }
    }
}

void st7305_draw_text_scaled(uint16_t x, uint16_t y, const char *str, uint8_t color, uint8_t scale)
{
    uint16_t cx = x;
    while (*str != '\0') {
        st7305_draw_char_scaled(cx, y, *str, color, scale);
        cx += (uint16_t)((FONT5X7_WIDTH + 1) * scale);
        str++;
    }
}

/* ================= UTF-8 简体中文渲染（GB2312 16x16 字库） ================= */

/* 解析一个 UTF-8 字符，返回 Unicode 码点与字节数 */
static uint32_t utf8_decode(const char *s, int *len)
{
    uint8_t c = (uint8_t)s[0];
    if (c < 0x80) {
        *len = 1;
        return c;
    }
    if ((c & 0xE0) == 0xC0) {
        *len = 2;
        return (((uint32_t)(c & 0x1F)) << 6) | ((uint32_t)(uint8_t)s[1] & 0x3F);
    }
    if ((c & 0xF0) == 0xE0) {
        *len = 3;
        return ((uint32_t)(c & 0x0F) << 12) |
               (((uint32_t)(uint8_t)s[1] & 0x3F) << 6) |
               ((uint32_t)(uint8_t)s[2] & 0x3F);
    }
    if ((c & 0xF8) == 0xF0) {
        *len = 4;
        return ((uint32_t)(c & 0x07) << 18) |
               (((uint32_t)(uint8_t)s[1] & 0x3F) << 12) |
               (((uint32_t)(uint8_t)s[2] & 0x3F) << 6) |
               ((uint32_t)(uint8_t)s[3] & 0x3F);
    }
    *len = 1;
    return c;
}

/* Unicode -> 字库索引（二分查找） */
static int16_t gb2312_lookup(uint16_t unicode)
{
    int lo = 0, hi = gb2312_map_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (gb2312_map[mid].unicode == unicode) {
            return (int16_t)gb2312_map[mid].index;
        }
        if (gb2312_map[mid].unicode < unicode) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return -1;
}

/* 绘制 16x16 汉字（HZK16 布局：前 16 字节左 8 列，后 16 字节右 8 列） */
static void draw_gb2312_glyph(uint16_t x, uint16_t y, uint16_t index,
                              uint8_t color, uint8_t scale)
{
    const uint8_t *g = &font_gb2312_16[(uint32_t)index * 32u];
    for (int row = 0; row < 16; row++) {
        uint8_t l = g[row];
        uint8_t r = g[16 + row];
        for (int col = 0; col < 8; col++) {
            if (l & (0x80u >> col)) {
                st7305_fill_rect(x + (uint16_t)(col * scale),
                                 y + (uint16_t)(row * scale), scale, scale, color);
            }
            if (r & (0x80u >> col)) {
                st7305_fill_rect(x + (uint16_t)((col + 8) * scale),
                                 y + (uint16_t)(row * scale), scale, scale, color);
            }
        }
    }
}

void st7305_draw_text_utf8(uint16_t x, uint16_t y, const char *str, uint8_t color, uint8_t scale)
{
    if (scale < 1) {
        scale = 1;
    }
    uint16_t cx = x;
    while (*str != '\0') {
        int len;
        uint32_t unicode = utf8_decode(str, &len);
        if (unicode < 0x80) {
            /* ASCII(5x7) 在 16px 字体框内垂直居中，与中文对齐 */
            st7305_draw_char_scaled(cx, (uint16_t)(y + 4 * scale), (char)unicode, color, scale);
            cx += (uint16_t)((FONT5X7_WIDTH + 1) * scale);
        } else {
            int16_t idx = gb2312_lookup((uint16_t)unicode);
            if (idx >= 0) {
                draw_gb2312_glyph(cx, y, (uint16_t)idx, color, scale);
            } else {
                /* 未收录：空心方块占位 */
                st7305_fill_rect(cx, y, (uint16_t)(16 * scale), (uint16_t)(16 * scale), color);
            }
            cx += (uint16_t)(16 * scale);
        }
        str += len;
    }
}

void st7305_display(void)
{
    uint32_t t0 = esp_timer_get_time();
    lcd_send_cmd(0x2A);                      /* Column Address Set */
    lcd_send_data(0x12);
    lcd_send_data(0x2A);
    lcd_send_cmd(0x2B);                      /* Page Address Set */
    lcd_send_data(0x00);
    lcd_send_data(0xC7);
    lcd_send_cmd(0x2C);                      /* Memory Write */
    lcd_send_buffer(s_buf, ST7305_WIDTH * ST7305_HEIGHT / 8);
    s_last_refresh_us = (uint32_t)(esp_timer_get_time() - t0);
}

uint32_t st7305_last_refresh_us(void)
{
    return s_last_refresh_us;
}

uint32_t st7305_get_spi_clk_hz(void)
{
    return s_spi_clk_hz;
}

void st7305_set_frame_rate(uint8_t v)
{
    lcd_send_cmd(0xB2);
    lcd_send_data(v);
    ESP_LOGI(TAG, "frame rate reg 0xB2 = 0x%02X", v);
}
