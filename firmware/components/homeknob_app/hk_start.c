/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_start.c – App HomeKnob auf dem Gerät starten (hk_start.h).
 *
 * Der Netz-Task (homeknob_link) läuft als pthread mit Stack im PSRAM. Er schreibt selbst nie in den
 * Flash: Den Schlüssel nach dem Koppeln merkt sich hk_app_key_save nur, gespeichert wird er im LVGL-Task.
 */
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "hk_app.h"
#include "hk_start.h"
#include "hk_task.h"
#include "sk_i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "homeknob";

/* Priorität (FreeRTOS, höher = wichtiger): unter dem LVGL-Task (6), über den Zeichenthreads (3) */
#define PRIO_LINK 5

static void hk_start(void)
{
#ifdef CONFIG_HOMEKNOB_WRITE /* ausgeschaltete bool-Optionen fehlen in sdkconfig.h ganz */
    const bool allow_write = true;
#else
    const bool allow_write = false;
#endif
    /* Kennung aus der fest eingebrannten MAC-Adresse: bleibt über Updates und Zurücksetzen gleich */
    static char id[20], fw[48], lang[4]; /* Version höchstens 32 Zeichen */
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    snprintf(id, sizeof id, "hk-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(fw, sizeof fw, "homeknob %s", esp_app_get_description()->version);
    snprintf(lang, sizeof lang, "%.2s", sk_i18n_code());
    const hk_task_config_t cfg = {
        .knob_id = id,
        .fw = fw,
        .lang = lang,
        .allow_write = allow_write,
        .load_key = hk_app_key_load,
        .save_key = hk_app_key_save,
    };
    ESP_LOGI(TAG, "Kennung %s, Schreibzugriff %s", id, allow_write ? "AN" : "aus (nur lesen)");
    knob_threads_in_psram("homeknob", PRIO_LINK);
    hk_task_start(&cfg);

    /* Adresse: Einstellung, sonst menuconfig, sonst selbst suchen (mDNS) */
    char addr[64];
    snprintf(addr, sizeof addr, "%s", hk_app_server()[0] ? hk_app_server() : CONFIG_HOMEKNOB_SERVER);
    if (addr[0]) {
        int port = 8099;
        char *c = strrchr(addr, ':');
        if (c) port = atoi(c + 1), *c = 0;
        hk_task_set_server(addr, port);
    }
    hk_task_set_active(true);
}

const knob_app_t *hk_knob_app(void)
{
    static knob_app_t app = {
        .product = "HomeKnob",
        .start = hk_start,
        .net_online = hk_task_set_online, /* ohne IP wartet der Netz-Task */
    };
    app.module = hk_module();
    return &app;
}
