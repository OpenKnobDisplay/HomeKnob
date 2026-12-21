/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_link.c – Verbindung zum Server: verbinden, koppeln (großer Code), abgelehnt, keine Adresse.
 *
 * Liegt über den Screens, solange noch kein Layout da ist oder gekoppelt wird. Ist schon ein Layout da
 * und die Verbindung fällt kurz aus, bleibt die Bedienung sichtbar (Werte blass, siehe Raum-Screen);
 * dann zeigt nur ein kleiner Hinweis oben den Zustand.
 */
#include "hk_priv.h"

#include <stdio.h>
#include <string.h>

#define HIT_RETRY 1

static lv_obj_t *s_root, *s_title, *s_code, *s_text, *s_spin, *s_pill, *s_badge;

void scr_link_create(lv_obj_t *parent)
{
    s_root = ui_plain(parent);
    lv_obj_set_size(s_root, UI_D, UI_D);
    lv_obj_set_style_bg_color(s_root, UI_COL_BLACK, 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    s_title = ui_label(s_root, 26, UI_FONT_SEMIBOLD, UI_COL_WHITE);
    s_code = ui_label(s_root, 76, UI_FONT_LIGHT, UI_COL_WHITE);
    lv_obj_set_style_text_letter_space(s_code, 4, 0);
    s_text = ui_label(s_root, 19, UI_FONT_REGULAR, UI_COL_GREY);
    lv_label_set_long_mode(s_text, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(s_text, 330);
    lv_obj_set_style_text_align(s_text, LV_TEXT_ALIGN_CENTER, 0);
    s_spin = ui_spinner_create(s_root, UI_R, UI_R - 22, 30);
    s_pill = ui_pill_create(s_root, 20, 48);
    /* kleiner Hinweis über der Bedienung bei kurzer Unterbrechung */
    s_badge = ui_label(parent, 16, UI_FONT_REGULAR, UI_COL_GREY);
    lv_obj_set_hidden(s_root, true);
    lv_obj_set_hidden(s_badge, true);
}

bool scr_link_render(uint32_t now)
{
    (void)now;
    const hk_status_t *st = &hk.st;
    const bool have = hk.npages > 0;
    bool full = false;
    const char *title = "", *text = "";
    char code[12] = "";
    bool spin = false, retry = false;
    if (hk.demo) {
        full = false;
    } else if (!st->configured && !st->found && !have) {
        /* keine Adresse eingetragen: der Knob sucht den Adapter selbst */
        full = true;
        title = TR("Suche Adapter …");
        text = st->searches >= 6 ? TR("Nichts gefunden. Läuft der Adapter im selben Netz? Sonst die Adresse in den Einstellungen eintragen.")
                                 : TR("Der Adapter im selben Netz meldet sich von selbst.");
        spin = true;
    } else if (st->state == HK_LINK_PAIRING) {
        full = true;
        title = TR("Koppeln");
        /* in Dreiergruppen, leichter abzulesen: „638 986“ */
        size_t n = strlen(st->code);
        if (n == 6) snprintf(code, sizeof code, "%.3s %.3s", st->code, st->code + 3);
        else snprintf(code, sizeof code, "%s", st->code);
        text = TR("Code im Adapter bestätigen");
    } else if (st->state == HK_LINK_REJECTED) {
        full = true;
        title = TR("Abgelehnt");
        text = TR("Der Server hat diesen Knob gesperrt.");
        retry = true;
    } else if (st->state == HK_LINK_VERSION) {
        full = true;
        title = TR("Bitte aktualisieren");
        text = TR("Server und Knob sprechen verschiedene Protokolle.");
    } else if (st->state != HK_LINK_READY && !have) {
        full = true;
        title = TR("Verbinde …");
        text = st->error[0] ? st->error : st->found_name[0] ? st->found_name : st->host;
        spin = true;
    }
    ui_vis(s_root, !full);
    /* Unterbrechung bei vorhandenem Layout: kleiner Hinweis */
    bool badge = !hk.demo && !full && st->state != HK_LINK_READY && have;
    ui_vis(s_badge, !badge);
    if (badge) {
        ui_text(s_badge, TR("Getrennt – verbinde …"));
        ui_label_center(s_badge, 22, 120, false);
    }
    if (!full) return false;
    ui_text(s_title, title);
    ui_label_center(s_title, code[0] ? 118 : spin ? 140 : 150, 24, false); /* über dem Kreisel */
    ui_vis(s_code, !code[0]);
    if (code[0]) {
        ui_text(s_code, code);
        ui_label_center(s_code, UI_R - 8, 16, false);
    }
    ui_text(s_text, text);
    lv_obj_align(s_text, LV_ALIGN_TOP_MID, 0, code[0] ? UI_R + 60 : UI_R + 20);
    ui_vis(s_spin, !spin);
    ui_vis(s_pill, !retry);
    if (retry) {
        ui_pill_set(s_pill, TR("Neu koppeln"), UI_R, UI_D - 110);
        ui_hit_add(HIT_RETRY, UI_R, UI_D - 110, 40);
    }
    return true;
}

void scr_link_tap(int x, int y)
{
    if (ui_hit_test(x, y) == HIT_RETRY) {
        hk_task_forget_key();
        hk_task_retry();
    }
}
