/*
 * battery.c — ADC 读取电池电压（oneshot + curve_fitting 校准）
 */
#include <string.h>
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#include "battery.h"

static const char *TAG = "battery";

static adc_oneshot_unit_handle_t s_adc = NULL;
static adc_cali_handle_t s_cali = NULL;
static adc_channel_t s_chan = ADC_CHANNEL_0;
static float s_ratio = 1.0f;
static bool s_ready = false;

esp_err_t battery_init(const battery_cfg_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_ready) {
        return ESP_OK;
    }
    s_chan = (adc_channel_t)cfg->channel;
    s_ratio = cfg->ratio;

    adc_oneshot_unit_init_cfg_t init_cfg = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    if (adc_oneshot_new_unit(&init_cfg, &s_adc) != ESP_OK) {
        ESP_LOGE(TAG, "adc unit create failed");
        return ESP_FAIL;
    }
    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    if (adc_oneshot_config_channel(s_adc, s_chan, &chan_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "adc channel config failed");
        return ESP_FAIL;
    }
    /* curve fitting 校准（12bit / 12dB atten） */
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .chan = s_chan,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) != ESP_OK) {
        ESP_LOGE(TAG, "adc cali failed");
        return ESP_FAIL;
    }
    s_ready = true;
    ESP_LOGI(TAG, "battery adc ready: gpio=%d ch=%d ratio=%.1f", cfg->gpio, cfg->channel, cfg->ratio);
    return ESP_OK;
}

float battery_get_voltage(void)
{
    if (!s_ready) {
        return 0.0f;
    }
    int raw = 0;
    if (adc_oneshot_read(s_adc, s_chan, &raw) != ESP_OK) {
        return 0.0f;
    }
    int mv = 0;
    if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) {
        mv = (int)(raw * 3300.0f / 4095.0f);   /* 未校准兜底 */
    }
    return (float)mv * s_ratio / 1000.0f;
}

uint8_t battery_get_level(void)
{
    float v = battery_get_voltage();
    if (v < 3.0f) {
        return 0;
    }
    if (v > 4.12f) {
        return 100;
    }
    return (uint8_t)((v - 3.0f) / 1.12f * 100.0f);
}

bool battery_is_charging(void)
{
    /* 启发式：充电时电压通常 ≥4.05V */
    return battery_get_voltage() >= 4.05f;
}
