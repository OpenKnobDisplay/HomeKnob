/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_settings.c – Einstellungsseite der eigenständigen Firmware HomeKnob.
 *
 * Liegt rechts neben dem letzten Raum (nach links wischen), wie in SoKnob. Oben stehen die Einträge der App
 * (Server, Neu koppeln), darunter die Geräte-Einstellungen des Kerns (Helligkeit, WLAN, Update …). Mit
 * mehreren Apps (KnobOS) gibt es diese Seite nicht: Dort stehen beide in der App „Einstellungen“.
 */
#include "hk_priv.h"

#include "ui_apps.h"

#define MAX_SHOWN 48

static lv_obj_t *s_box;
static ui_header_t s_head;
static bool s_have;

bool scr_settings_available(void) { return s_have; }

lv_obj_t *scr_settings_obj(void) { return s_box; }

void scr_settings_create(lv_obj_t *parent)
{
    if (ui_apps_running()) return; /* KnobOS: App „Einstellungen“ */
    s_box = ui_plain(parent);
    lv_obj_set_size(s_box, UI_D, UI_D);
    ui_header_create(&s_head, s_box);
    scr_opts_create(s_box);
    scr_opts_set_header(&s_head);
    lv_obj_set_hidden(s_box, true);
    s_have = true;
}

/* Einträge der App zuerst, dann die des Geräts */
static const ui_opt_t *shown(int *n)
{
    static ui_opt_t list[MAX_SHOWN];
    int n_app = 0, n_dev = 0, k = 0;
    const ui_opt_t *app = hk_app_opts(&n_app);
    const ui_opt_t *dev = ui_device_opts(&n_dev, hk.screen == HK_SCR_SETTINGS);
    for (int i = 0; i < n_app && k < MAX_SHOWN; i++) list[k++] = app[i];
    for (int i = 0; i < n_dev && k < MAX_SHOWN; i++) list[k++] = dev[i];
    *n = k;
    return list;
}

void scr_settings_render(uint32_t now, float dt, bool on)
{
    if (!s_have) return;
    ui_vis(s_box, !on);
    if (!on) {
        scr_opts_hide();
        return;
    }
    int n;
    const ui_opt_t *opts = shown(&n);
    const int pages = hk_nav_pages();
    scr_opts_render(TR("Einstellungen"), NULL, "opts:hk", opts, n, pages > 8 ? 8 : pages, pages > 8 ? 7 : pages - 1,
                    "", now, dt);
}

void scr_settings_tap(int y)
{
    int n;
    const ui_opt_t *opts = shown(&n);
    scr_opts_tap("opts:hk", opts, n, y);
}

void scr_settings_turn(int step)
{
    int n;
    const ui_opt_t *opts = shown(&n);
    scr_opts_turn("opts:hk", opts, n, step);
}
