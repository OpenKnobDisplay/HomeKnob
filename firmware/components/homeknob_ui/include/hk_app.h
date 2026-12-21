/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_app.h – die App HomeKnob als Modul von KnobCore (ui_module_t).
 *
 * Gleich für die eigene Firmware, den Simulator und KnobOS. Die Daten kommen vom Netz-Task (hk_task.h)
 * oder, im Simulator mit --demo, aus erfundenen Beispieldaten (hk_app_demo).
 */
#pragma once

#include <stdbool.h>

#include "ui_module.h"

const ui_module_t *hk_module(void);

/** Serveradresse aus den Einstellungen ("host" oder "host:port"), leer = keine. */
const char *hk_app_server(void);
void hk_app_set_server(const char *addr);

/** Schlüssel aus dem Koppeln: für hk_task_config_t.load_key/save_key. Gespeichert wird in den
 *  Einstellungen; save darf aus dem Netz-Task kommen (übernommen wird im LVGL-Thread). */
bool hk_app_key_load(char *server, int server_len, char *key, int key_len);
void hk_app_key_save(const char *server, const char *key);

/** Demo: Layout und Werte (JSON wie vom Server) statt Netz; Befehle wirken nur auf dem Knob.
 *  Vor ui_init aufrufen. */
void hk_app_demo(const char *layout_json, const char *snap_json);
