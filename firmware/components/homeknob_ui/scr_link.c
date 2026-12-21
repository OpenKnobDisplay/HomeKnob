/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_link.c – Verbindung zum Server: suchen, verbinden, koppeln (großer Code), abgelehnt, keine Verbindung.
 *
 * Liegt über den Screens, solange noch kein Layout da ist oder gekoppelt wird. Ist schon ein Layout da und
 * fällt die Verbindung aus (Server aus, Adapter abgestürzt, WLAN weg), bleibt die Bedienung zunächst stehen:
 * die ersten Sekunden ohne Hinweis (nach dem Aufwecken verbindet der Knob meist gleich wieder), dann ein
 * Hinweis unten, nach längerer Zeit die ganze Ansicht „Keine Verbindung“ mit Erklärung und Einstellungen.
 */
#include "hk_priv.h"

#include <stdio.h>
#include <string.h>

#define HIT_RETRY 1
#define HIT_SETTINGS 2

#define QUIET_MS 4000  /* so lange ohne Hinweis (Wiederverbinden nach dem Aufwecken) */
#define LOST_MS 15000  /* ab hier die ganze Ansicht „Keine Verbindung“ */

static lv_obj_t *s_root, *s_title, *s_code, *s_text, *s_where, *s_spin, *s_pill, *s_badge;
static uint32_t s_lost_at; /* seit wann nicht verbunden (0 = verbunden) */
static bool s_lost_known;

void scr_link_wake(void) { s_lost_known = false; }

void scr_link_render_off(void)
{
    ui_vis(s_root, true);
    ui_vis(s_badge, true);
}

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
    s_where = ui_label(s_root, 15, UI_FONT_REGULAR, UI_COL_GREY); /* Adresse bzw. letzter Fehler */
    s_spin = ui_spinner_create(s_root, UI_R, UI_R - 58, 26);
    s_pill = ui_pill_create(s_root, 20, 48);
    /* Hinweis unten über der Bedienung bei kurzer Unterbrechung (oben ist der Kreis zu schmal) */
    s_badge = ui_label(parent, 16, UI_FONT_SEMIBOLD, UI_COL_LIGHT);
    lv_obj_set_style_bg_color(s_badge, UI_COL_BLACK, 0);
    lv_obj_set_style_bg_opa(s_badge, LV_OPA_70, 0);
    lv_obj_set_style_radius(s_badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_align(s_badge, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_hidden(s_root, true);
    lv_obj_set_hidden(s_badge, true);
}

bool scr_link_render(uint32_t now)
{
    const hk_status_t *st = &hk.st;
    const bool have = hk.npages > 0;
    /* Dauer der Unterbrechung (Koppeln, abgelehnt usw. zählen nicht: dafür gibt es eigene Ansichten) */
    const bool down = !hk.demo && (st->state == HK_LINK_OFF || st->state == HK_LINK_HELLO);
    if (!down) s_lost_known = false;
    else if (!s_lost_known) s_lost_known = true, s_lost_at = now;
    const uint32_t lost = down ? lv_tick_diff(now, s_lost_at) : 0;

    bool full = false;
    const char *title = "", *text = "", *where = "";
    char code[12] = "", where_buf[128] = "";
    bool spin = false, retry = false, settings = false;
    if (hk.demo) {
        full = false;
    } else if (st->state == HK_LINK_PAIRING) {
        full = true;
        title = TR("Koppeln");
        /* in Dreiergruppen, leichter abzulesen: „638 986“ */
        size_t n = strlen(st->code);
        if (n == 6) snprintf(code, sizeof code, "%.3s %.3s", st->code, st->code + 3);
        else snprintf(code, sizeof code, "%s", st->code);
        text = TR("Diesen Code im Adapter eingeben (Reiter Test)");
    } else if (st->state == HK_LINK_REJECTED) {
        full = true;
        title = TR("Abgelehnt");
        text = TR("Der Server hat diesen Knob gesperrt.");
        retry = true;
    } else if (st->state == HK_LINK_VERSION) {
        full = true;
        title = TR("Bitte aktualisieren");
        text = TR("Server und Knob sprechen verschiedene Protokolle.");
    } else if (st->foreign && down && (!have || lost >= LOST_MS)) {
        /* nur ein anderer Adapter antwortet (z. B. ein Testsystem), der eigene nicht */
        full = true, spin = true, settings = true;
        title = TR("Eigener Adapter fehlt");
        text = TR("Gefunden wurde nur ein anderer Adapter. Zum Wechseln: Einstellungen → Neu koppeln.");
    } else if (!st->configured && !st->found && down && (!have || lost >= LOST_MS)) {
        /* keine Adresse eingetragen: der Knob sucht den Adapter selbst */
        full = true, spin = true, settings = true;
        title = have ? TR("Keine Verbindung") : TR("Suche Adapter …");
        text = have || st->searches >= 6
                   ? TR("Kein Adapter im Netz. Läuft ioBroker mit der Instanz homeknob?")
                   : TR("Der Adapter im selben Netz meldet sich von selbst.");
    } else if (down && (!have || lost >= LOST_MS)) {
        full = true, spin = true, settings = lost >= LOST_MS;
        title = lost >= LOST_MS ? TR("Keine Verbindung") : TR("Verbinde …");
        text = lost >= LOST_MS ? TR("Der Adapter antwortet nicht. Läuft ioBroker mit der Instanz homeknob?") : "";
        snprintf(where_buf, sizeof where_buf, "%s%s%s", st->found_name[0] ? st->found_name : st->host,
                 st->error[0] ? " · " : "", st->error);
        where = where_buf;
    }
    if (settings && !scr_settings_available()) settings = false; /* KnobOS: über die Gehäusetaste */
    ui_vis(s_root, !full);
    /* kurze Unterbrechung bei vorhandenem Layout: Hinweis unten */
    const bool badge = !full && down && have && lost >= QUIET_MS;
    ui_vis(s_badge, !badge);
    if (badge) {
        ui_text(s_badge, TR("Verbinde …"));
        lv_obj_set_style_pad_hor(s_badge, 14, 0);
        lv_obj_set_style_pad_ver(s_badge, 4, 0);
        lv_obj_set_size(s_badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_align(s_badge, LV_ALIGN_BOTTOM_MID, 0, -34);
    }
    if (down && have && lost < LOST_MS) hk.dirty = true; /* Zeit läuft: weiter prüfen */
    if (!full) return false;
    ui_text(s_title, title);
    ui_label_center(s_title, code[0] ? 118 : spin ? 112 : 150, 24, false); /* über dem Kreisel */
    ui_vis(s_code, !code[0]);
    if (code[0]) {
        ui_text(s_code, code);
        ui_label_center(s_code, UI_R - 8, 16, false);
    }
    ui_text(s_text, text);
    lv_obj_align(s_text, LV_ALIGN_TOP_MID, 0, code[0] ? UI_R + 60 : spin ? UI_R - 14 : UI_R + 20);
    ui_vis(s_where, !where[0]);
    if (where[0]) {
        ui_text(s_where, where);
        ui_label_center(s_where, UI_R + 92, 60, false);
    }
    ui_vis(s_spin, !spin);
    ui_vis(s_pill, !retry && !settings);
    if (retry) {
        ui_pill_set(s_pill, TR("Neu koppeln"), UI_R, UI_D - 80);
        ui_hit_add(HIT_RETRY, UI_R, UI_D - 80, 40);
    } else if (settings) {
        ui_pill_set(s_pill, TR("Einstellungen"), UI_R, UI_D - 80);
        ui_hit_add(HIT_SETTINGS, UI_R, UI_D - 80, 40);
    }
    return true;
}

void scr_link_tap(int x, int y)
{
    const int hit = ui_hit_test(x, y);
    if (hit == HIT_RETRY) {
        hk_task_forget_key();
        hk_task_retry();
    } else if (hit == HIT_SETTINGS) {
        hk_nav_open_settings();
    }
}
