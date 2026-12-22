/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * main.c – Einstieg der Firmware HomeKnob auf dem ESP32-P4.
 *
 * ESP-IDF ruft app_main() auf, sobald FreeRTOS läuft. Den allgemeinen Ablauf (Display, Oberfläche,
 * Drehring, WLAN …) übernimmt KnobCore (knob_start im Board); hier steht nur die App (hk_start.h).
 */
#include "esp_app_desc.h"
#include "hk_start.h"
#include "knob_main.h"
#include "sk_ota.h"

#include <stdio.h>

void app_main(void)
{
    static char ua[96];
    snprintf(ua, sizeof ua, "HomeKnob/%s (+https://github.com/OpenKnobDisplay/HomeKnob)", esp_app_get_description()->version);
    sk_ota_set_user_agent(ua);
    knob_app_t app = *hk_knob_app();
    app.hostname = "homeknob"; /* homeknob-<MAC> im Router */
    knob_start(&app);
}
