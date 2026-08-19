/*
 * espnow_kb.c — 主开发板 ESP-NOW 无线键盘接收组件
 *
 * 接收 Cardputer 广播的按键事件，放入 FreeRTOS 队列。
 * recv_cb 在 WiFi 任务上下文执行，仅做轻量解析 + 入队（不碰 LCD）。
 */
#include <string.h>
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_now.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "espnow_kb.h"

static const char *TAG = "espnow_kb";

#define ESPNOW_CHANNEL     1
#define ESPNOW_PKT_MAGIC   0x5A
#define ESPNOW_PKT_TYPE_KEY 0x01
#define EVT_QUEUE_LEN      16

/* 与 Cardputer 发送端一致的包格式 */
typedef struct {
    uint8_t magic;
    uint8_t type;
    uint8_t key;
    uint8_t pressed;
    uint8_t seq;
} __attribute__((packed)) espnow_kb_pkt_t;

/* 状态快照包（type=0x02） */
typedef struct {
    uint8_t magic;
    uint8_t type;
    uint8_t gb_mask;
    uint8_t seq;
} __attribute__((packed)) espnow_kb_state_pkt_t;

#define ESPNOW_PKT_TYPE_KEY   0x01
#define ESPNOW_PKT_TYPE_STATE 0x02

static QueueHandle_t s_evt_q = NULL;
static volatile bool s_linked = false;
/* 最后收到 Cardputer 包的时刻（毫秒），用于实时连接检测 */
static volatile uint32_t s_last_rx_ms = 0;

/* ESP-NOW 接收回调（WiFi 任务上下文） */
static void espnow_recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    (void)info;
    if (data == NULL || len < 4 || data[0] != ESPNOW_PKT_MAGIC) {
        return;
    }

    s_linked = true;
    s_last_rx_ms = (uint32_t)(esp_timer_get_time() / 1000);
    espnow_kb_event_t evt;
    memset(&evt, 0, sizeof(evt));

    if (data[1] == ESPNOW_PKT_TYPE_STATE && len == (int)sizeof(espnow_kb_state_pkt_t)) {
        const espnow_kb_state_pkt_t *pkt = (const espnow_kb_state_pkt_t *)data;
        evt.type = ESPNOW_KB_EVT_STATE;
        evt.gb_mask = pkt->gb_mask;
    } else if (data[1] == ESPNOW_PKT_TYPE_KEY && len == (int)sizeof(espnow_kb_pkt_t)) {
        const espnow_kb_pkt_t *pkt = (const espnow_kb_pkt_t *)data;
        evt.type = ESPNOW_KB_EVT_KEY;
        evt.key = pkt->key;
        evt.pressed = pkt->pressed ? true : false;
    } else {
        return;
    }

    BaseType_t need_yield = pdFALSE;
    xQueueSendFromISR(s_evt_q, &evt, &need_yield);
    if (need_yield) {
        portYIELD_FROM_ISR();
    }
}

esp_err_t espnow_kb_init(void)
{
    if (s_evt_q != NULL) {
        return ESP_OK;
    }

    s_evt_q = xQueueCreate(EVT_QUEUE_LEN, sizeof(espnow_kb_event_t));
    if (s_evt_q == NULL) {
        ESP_LOGE(TAG, "queue create failed");
        return ESP_ERR_NO_MEM;
    }

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    /* WiFi STA（ESP-NOW 无需连 AP） */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* ESP-NOW 接收 */
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_recv_cb));

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "ESP-NOW rx ready, MAC=%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return ESP_OK;
}

esp_err_t espnow_kb_get_event(espnow_kb_event_t *evt, TickType_t timeout)
{
    if (s_evt_q == NULL || evt == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return (xQueueReceive(s_evt_q, evt, timeout) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

bool espnow_kb_is_linked(void)
{
    return s_linked;
}

uint32_t espnow_kb_last_rx_age_ms(void)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t last = s_last_rx_ms;
    return (now >= last) ? (now - last) : 0;
}
