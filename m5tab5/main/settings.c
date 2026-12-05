/*
 * settings.c -- see settings.h.
 *
 * SPDX-License-Identifier: MIT
 */
#include "settings.h"

#include "nvs.h"

/* 0032: the launcher's old name, kept, so a Tab5 updated from
 * Duplicitous keeps its settings and its record of app2. */
#define NVS_NS      "duplicitous"   /* install.c's namespace */
#define KEY_LOG     "loglevel"
#define KEY_LANG    "lang"          /* u-avoidant-0016: i18n_lang_t, a byte */

esp_log_level_t settings_log_level(void)
{
    uint8_t v = ESP_LOG_WARN;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, KEY_LOG, &v);
        nvs_close(h);
    }
    return v <= ESP_LOG_VERBOSE ? (esp_log_level_t)v : ESP_LOG_WARN;
}

i18n_lang_t settings_lang(void)
{
    uint8_t v = I18N_EN;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, KEY_LANG, &v);
        nvs_close(h);
    }
    return v < I18N_LANG_COUNT ? (i18n_lang_t)v : I18N_EN;
}

void settings_set_lang(i18n_lang_t lang)
{
    i18n_set_lang(lang);
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, KEY_LANG, (uint8_t)i18n_lang());
        nvs_commit(h);
        nvs_close(h);
    }
}

void settings_set_log_level(esp_log_level_t level)
{
    esp_log_level_set("*", level);
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, KEY_LOG, (uint8_t)level);
        nvs_commit(h);
        nvs_close(h);
    }
}
