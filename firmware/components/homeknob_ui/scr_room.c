/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_room.c – Raum: Geräte als senkrechte Walze, das gewählte Gerät liegt groß auf einer Karte in der Mitte.
 *
 * Die Karte steht still, die Zeilen gleiten durch sie hindurch (Feder aus ui_list). Damit wird die Glaskarte
 * nur einmal je Tönung gerechnet und nicht bei jedem Bild. Drehen wählt, Tippen auf die Karte öffnet das
 * Gerät (Szene: auslösen), Tippen auf eine Nachbarzeile wählt sie, langes Drücken schaltet direkt.
 * Wischen links/rechts wechselt den Raum.
 */
#include "hk_priv.h"
#include "ui_glassproc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ROWS 7       /* Zeilenobjekte (Mitte ± 3) */
#define PITCH 78     /* px zwischen zwei Zeilen */
#define CY (UI_R + 18)
#define CARD_W 352
#define CARD_H 92
#define ICON 40
#define ROW_W (CARD_W - 28)
#define STATE_W 120 /* höchstens; sonst so breit wie der Text */
#define HIT_CARD 1
#define HIT_ROW 10   /* + Abstand zur Mitte + 3 */

typedef struct {
    lv_obj_t *box, *icon, *name, *state;
} row_t;

static lv_obj_t *s_card_classic, *s_empty;
static ui_glass_t s_card;
static ui_header_t s_head;
static row_t s_rows[ROWS];
static uint16_t s_devs[HK_MAX_DEVICES];
static int s_n;
static char s_key[24];
static int s_last_page = -2;

static ui_list_t *list(void)
{
    snprintf(s_key, sizeof s_key, "hk:room:%d", hk.page);
    return ui_list(s_key, s_n);
}

int scr_room_selected(void)
{
    if (!s_n) return -1;
    ui_list_t *l = list();
    return s_devs[l->sel];
}

void scr_room_create(lv_obj_t *parent)
{
    s_card_classic = ui_plain(parent);
    lv_obj_set_size(s_card_classic, CARD_W, CARD_H);
    lv_obj_set_pos(s_card_classic, UI_R - CARD_W / 2, CY - CARD_H / 2);
    lv_obj_set_style_radius(s_card_classic, CARD_H / 2, 0);
    lv_obj_set_style_bg_opa(s_card_classic, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_card_classic, lv_color_make(24, 24, 28), 0);
    lv_obj_set_style_border_width(s_card_classic, 1, 0);
    lv_obj_set_style_border_color(s_card_classic, lv_color_make(52, 52, 58), 0);
    ui_glass_create(&s_card, parent);
    for (int i = 0; i < ROWS; i++) {
        row_t *r = &s_rows[i];
        r->box = ui_plain(parent);
        lv_obj_set_size(r->box, ROW_W, PITCH);
        r->icon = hk_icon_create(r->box, ICON);
        lv_obj_align(r->icon, LV_ALIGN_LEFT_MID, 8, 0);
        r->name = ui_label(r->box, 22, UI_FONT_SEMIBOLD, UI_COL_WHITE);
        lv_label_set_long_mode(r->name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(r->name, ROW_W - 8 - ICON - 18 - STATE_W - 8,
                        lv_font_get_line_height(ui_font(22, UI_FONT_SEMIBOLD))); /* eine Zeile, sonst „…“ */
        lv_obj_set_style_text_align(r->name, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(r->name, LV_ALIGN_LEFT_MID, 8 + ICON + 18, 0);
        r->state = ui_label(r->box, 20, UI_FONT_REGULAR, UI_COL_GREY);
        lv_label_set_long_mode(r->state, LV_LABEL_LONG_MODE_CLIP);
        lv_obj_set_size(r->state, STATE_W, lv_font_get_line_height(ui_font(20, UI_FONT_REGULAR)));
        lv_obj_set_style_text_align(r->state, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(r->state, LV_ALIGN_RIGHT_MID, -8, 0);
    }
    ui_header_create(&s_head, parent);
    s_empty = ui_label(parent, 22, UI_FONT_REGULAR, UI_COL_GREY);
    ui_label_center(s_empty, CY, 60, false);
}

void scr_room_turn(int n)
{
    if (!s_n) return;
    ui_list_t *l = list();
    int before = l->sel;
    ui_list_move(l, s_n, n);
    if (l->sel != before) ui_haptic(0);
    hk.dirty = true;
}

/* Schnelle Aktion: Licht/Schalter umschalten, Szene auslösen */
static bool quick(int dev)
{
    const hk_device_t *d = &hk.m->devices[dev];
    if (d->type == HK_T_SCENE && hk_ui_writable(dev, HK_K_TRIGGER)) {
        hk_ui_set(dev, HK_K_TRIGGER, hk_val_bool(true));
        ui_haptic(2);
        ui_toast(d->name);
        return true;
    }
    if ((d->type == HK_T_LIGHT || d->type == HK_T_SWITCH) && hk_ui_writable(dev, HK_K_ON)) {
        hk_ui_set(dev, HK_K_ON, hk_val_bool(!hk_ui_dev_active(dev)));
        ui_haptic(2);
        return true;
    }
    return false;
}

void scr_room_tap(int x, int y)
{
    int hit = ui_hit_test(x, y);
    if (hit == HIT_CARD) {
        int dev = scr_room_selected();
        if (dev < 0) return;
        if (hk.m->devices[dev].type == HK_T_SCENE) quick(dev);
        else hk_nav_open_device(dev);
    } else if (hit >= HIT_ROW) {
        scr_room_turn(hit - HIT_ROW - 3);
    }
}

void scr_room_long_press(int x, int y)
{
    (void)x, (void)y;
    int dev = scr_room_selected();
    if (dev >= 0 && !quick(dev)) ui_haptic(1);
}

void scr_room_render(uint32_t now, float dt, bool shown)
{
    (void)now, (void)dt;
    if (!shown) {
        ui_glass_hide(&s_card);
        return;
    }
    s_n = hk_ui_page_devices(hk.page, s_devs, HK_MAX_DEVICES);
    ui_list_t *l = list();
    if (hk.page != s_last_page) { /* anderer Raum: Liste blendet gestaffelt ein */
        s_last_page = hk.page;
        l->appear_t = UI_APPEAR_NEXT;
    }
    const bool glass = ui_glass_on();
    const int sel_dev = s_n ? s_devs[l->sel] : -1;
    if (hk.screen == HK_SCR_ROOM) hk_glass_tint(sel_dev >= 0 ? hk.m->devices[sel_dev].type : HK_T_UNKNOWN);

    /* Kopfzeile: Raumname, darunter Anzahl aktiver Geräte */
    int active = 0;
    for (int i = 0; i < s_n; i++) active += hk_ui_dev_active(s_devs[i]);
    char sub[48];
    if (active) snprintf(sub, sizeof sub, TR("%d aktiv"), active);
    else snprintf(sub, sizeof sub, "%s", s_n ? TR("Alles aus") : "");
    const int pages = hk_nav_pages();
    ui_header_set(&s_head, hk_ui_page_title(hk.page), sub, pages > 8 ? 8 : pages, hk.page > 7 ? 7 : hk.page);

    /* Karte in der Mitte */
    if (s_n && glass) {
        ui_glass_style_t st;
        lv_color_t acc = sel_dev >= 0 ? hk_type_color(hk.m->devices[sel_dev].type) : UI_COL_WHITE;
        ui_glass_style(&st, ui_glass_lv()->sel_dark, acc, ui_glass_lv()->sel_tint);
        ui_glass_place(&s_card, UI_R - CARD_W / 2, CY - CARD_H / 2, CARD_W, CARD_H, CARD_H / 2, &st, 1);
    } else {
        ui_glass_hide(&s_card);
    }
    ui_vis(s_card_classic, !s_n || glass);
    if (s_n) ui_hit_add(HIT_CARD, UI_R, CY, CARD_H / 2 + 20);

    /* Zeilen: Lage aus der Feder, Größe und Helligkeit nach Abstand zur Mitte */
    const int base = (int)floorf(l->pos + 0.5f);
    for (int i = 0; i < ROWS; i++) {
        row_t *r = &s_rows[i];
        int idx = base + i - ROWS / 2;
        if (idx < 0 || idx >= s_n) {
            ui_vis(r->box, true);
            continue;
        }
        float off = (float)idx - l->pos; /* Zeilen von der Mitte */
        float dist = fabsf(off);
        if (dist > 2.6f) {
            ui_vis(r->box, true);
            continue;
        }
        float dy = 0, appear = ui_list_appear(l, idx - l->sel, &dy);
        /* auf einer gedachten Trommel: zum Rand hin enger und kleiner */
        float y = CY + sinf(off * 0.52f) / 0.52f * PITCH + dy;
        float scale = 1.0f - 0.14f * fminf(dist, 2.0f);
        float opa = (dist < 1 ? 1.0f - 0.45f * dist : 0.55f - 0.22f * (dist - 1)) * appear;
        int dev = s_devs[idx];
        const hk_device_t *d = &hk.m->devices[dev];
        bool on = hk_ui_dev_active(dev);
        lv_color_t tc = hk_type_color(d->type);
        char st[24];
        hk_ui_dev_state(dev, st, sizeof st);
        ui_vis(r->box, false);
        int32_t w = ROW_W;
        lv_obj_set_pos(r->box, UI_R - w / 2, (int32_t)(y - PITCH / 2.0f));
        ui_style_num(r->box, LV_STYLE_TRANSFORM_SCALE_X, (int32_t)(256 * scale), 0);
        ui_style_num(r->box, LV_STYLE_TRANSFORM_SCALE_Y, (int32_t)(256 * scale), 0);
        ui_style_num(r->box, LV_STYLE_TRANSFORM_PIVOT_X, w / 2, 0);
        ui_style_num(r->box, LV_STYLE_TRANSFORM_PIVOT_Y, PITCH / 2, 0);
        ui_opa(r->box, opa);
        ui_text(r->name, d->name);
        if (!ui_label_text_is(r->state, st)) { /* Zustand so breit wie nötig, der Name bekommt den Rest */
            lv_point_t sz;
            lv_text_get_size(&sz, st, ui_font(20, UI_FONT_REGULAR), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            int32_t sw = sz.x + 2 > STATE_W ? STATE_W : sz.x + 2;
            lv_obj_set_width(r->state, sw);
            lv_obj_set_width(r->name, ROW_W - 8 - ICON - 18 - sw - 8 - 12);
            lv_label_set_text(r->state, st);
        }
        const hk_value_t *pending = NULL;
        if (d->nprops) pending = hk_ui_val(dev, d->props[0].key);
        ui_color(r->state, on ? tc : (glass ? UI_COL_GLASS_SUB : UI_COL_GREY));
        ui_opa(r->state, pending && pending->kind != HK_V_NONE && !pending->ack ? 0.6f : 1.0f);
        hk_icon_set(r->icon, d->type, on ? tc : (glass ? UI_COL_LIGHT : UI_COL_GREY), on);
        if (dist < 2.2f && fabsf(off) > 0.5f) ui_hit_add(HIT_ROW + (idx - l->sel) + 3, UI_R, (int32_t)y, PITCH / 2 - 4);
    }

    /* leerer Raum */
    ui_vis(s_empty, s_n != 0);
    if (!s_n) ui_text(s_empty, hk.m->ndevices ? TR("Keine Geräte in diesem Raum") : TR("Noch keine Geräte"));
}
