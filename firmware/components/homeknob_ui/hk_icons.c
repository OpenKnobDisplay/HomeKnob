/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_icons.c – Gerätesymbole als Vektorzeichnung (feine Linien, runde Enden), in jeder Größe scharf.
 *
 * Gezeichnet wird im Zeichen-Ereignis des Objekts mit den Grundformen von LVGL (Linie, Bogen, Rechteck);
 * das kostet nur beim Neuzeichnen etwas und braucht keine Bilddateien. „active“ füllt Teile mit Farbe
 * (Licht an: leuchtender Kolben), sonst nur Umriss.
 */
#include "hk_priv.h"

#include <stdlib.h>

typedef struct {
    hk_type_t type;
    lv_color_t color;
    bool active;
} icon_t;

static void line(lv_layer_t *L, const lv_area_t *a, float s, float x1, float y1, float x2, float y2, lv_color_t c,
                 float w)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = c;
    d.width = (int32_t)(w * s + 0.5f);
    if (d.width < 1) d.width = 1;
    d.round_start = d.round_end = 1;
    d.p1.x = a->x1 + x1 * s, d.p1.y = a->y1 + y1 * s;
    d.p2.x = a->x1 + x2 * s, d.p2.y = a->y1 + y2 * s;
    lv_draw_line(L, &d);
}

static void arc(lv_layer_t *L, const lv_area_t *a, float s, float cx, float cy, float r, int a0, int a1, lv_color_t c,
                float w)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = c;
    d.width = (int32_t)(w * s + 0.5f);
    if (d.width < 1) d.width = 1;
    d.rounded = 1;
    d.center.x = a->x1 + (int32_t)(cx * s);
    d.center.y = a->y1 + (int32_t)(cy * s);
    d.radius = (uint16_t)(r * s);
    d.start_angle = a0;
    d.end_angle = a1;
    lv_draw_arc(L, &d);
}

static void disc(lv_layer_t *L, const lv_area_t *a, float s, float cx, float cy, float r, lv_color_t c, lv_opa_t opa)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = opa;
    d.radius = LV_RADIUS_CIRCLE;
    lv_area_t r2 = {a->x1 + (int32_t)((cx - r) * s), a->y1 + (int32_t)((cy - r) * s), a->x1 + (int32_t)((cx + r) * s),
                    a->y1 + (int32_t)((cy + r) * s)};
    lv_draw_rect(L, &d, &r2);
}

static void rrect(lv_layer_t *L, const lv_area_t *a, float s, float x1, float y1, float x2, float y2, float rad,
                  lv_color_t c, float w, lv_opa_t fill)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = (int32_t)(rad * s);
    d.bg_opa = fill;
    d.bg_color = c;
    d.border_color = c;
    d.border_width = (int32_t)(w * s + 0.5f);
    d.border_opa = LV_OPA_COVER;
    lv_area_t r = {a->x1 + (int32_t)(x1 * s), a->y1 + (int32_t)(y1 * s), a->x1 + (int32_t)(x2 * s),
                   a->y1 + (int32_t)(y2 * s)};
    lv_draw_rect(L, &d, &r);
}

/* Alle Symbole auf einem Raster von 24 × 24 Einheiten, Strichstärke 1,7 */
static void draw_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target(e);
    icon_t *ic = lv_obj_get_user_data(o);
    if (!ic) return;
    lv_layer_t *L = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_content_coords(o, &a);
    const float s = (float)lv_area_get_width(&a) / 24.0f;
    const lv_color_t c = ic->color;
    const float W = 1.7f;
    switch (ic->type) {
    case HK_T_LIGHT: /* Glühbirne: Kolben, Hals, Sockel; an = Kolben leuchtet */
        if (ic->active) disc(L, &a, s, 12, 9.5f, 7.6f, c, LV_OPA_40);
        arc(L, &a, s, 12, 9.5f, 6.5f, 145, 35, c, W);
        line(L, &a, s, 7.2f, 14.0f, 9.2f, 16.6f, c, W);
        line(L, &a, s, 16.8f, 14.0f, 14.8f, 16.6f, c, W);
        line(L, &a, s, 9.2f, 18.4f, 14.8f, 18.4f, c, W);
        line(L, &a, s, 10.2f, 21.0f, 13.8f, 21.0f, c, W);
        break;
    case HK_T_SWITCH: /* Steckdose: Rahmen, zwei Kontakte */
        rrect(L, &a, s, 4, 4, 20, 20, 5, c, W, ic->active ? LV_OPA_30 : LV_OPA_TRANSP);
        disc(L, &a, s, 9, 12, 1.4f, c, LV_OPA_COVER);
        disc(L, &a, s, 15, 12, 1.4f, c, LV_OPA_COVER);
        break;
    case HK_T_BLIND: /* Rollladen: Kasten oben, Lamellen */
        line(L, &a, s, 4, 4.5f, 20, 4.5f, c, W + 0.4f);
        for (int i = 0; i < 4; i++) line(L, &a, s, 5.5f, 8.5f + 3.2f * (float)i, 18.5f, 8.5f + 3.2f * (float)i, c, W);
        if (ic->active) line(L, &a, s, 12, 20.5f, 12, 22.0f, c, W);
        break;
    case HK_T_THERMOSTAT: /* Thermometer */
        rrect(L, &a, s, 9.5f, 2.5f, 14.5f, 15.5f, 2.5f, c, W, LV_OPA_TRANSP);
        arc(L, &a, s, 12, 17.5f, 4.3f, 300, 240, c, W);
        disc(L, &a, s, 12, 17.5f, 2.2f, c, LV_OPA_COVER);
        if (ic->active) line(L, &a, s, 12, 8, 12, 15.5f, c, W);
        break;
    case HK_T_SCENE: /* Funkeln: großer und kleiner Stern */
        line(L, &a, s, 10, 3.5f, 10, 16.5f, c, W);
        line(L, &a, s, 3.5f, 10, 16.5f, 10, c, W);
        line(L, &a, s, 6.2f, 6.2f, 13.8f, 13.8f, c, W * 0.6f);
        line(L, &a, s, 13.8f, 6.2f, 6.2f, 13.8f, c, W * 0.6f);
        line(L, &a, s, 18, 15, 18, 21, c, W);
        line(L, &a, s, 15, 18, 21, 18, c, W);
        break;
    case HK_T_SENSOR: /* Funkwellen um einen Punkt */
        disc(L, &a, s, 12, 12, 2.0f, c, LV_OPA_COVER);
        arc(L, &a, s, 12, 12, 5.5f, 300, 60, c, W);
        arc(L, &a, s, 12, 12, 5.5f, 120, 240, c, W);
        arc(L, &a, s, 12, 12, 9.5f, 310, 50, c, W);
        arc(L, &a, s, 12, 12, 9.5f, 130, 230, c, W);
        break;
    case HK_T_ENERGY: /* Blitz */
        line(L, &a, s, 13.5f, 2.5f, 6.5f, 13.5f, c, W);
        line(L, &a, s, 6.5f, 13.5f, 12, 13.5f, c, W);
        line(L, &a, s, 12, 13.5f, 10.5f, 21.5f, c, W);
        line(L, &a, s, 10.5f, 21.5f, 17.5f, 10.5f, c, W);
        line(L, &a, s, 17.5f, 10.5f, 12, 10.5f, c, W);
        line(L, &a, s, 12, 10.5f, 13.5f, 2.5f, c, W);
        break;
    case HK_T_GAS: /* Flamme: außen spitz, innen klein */
        arc(L, &a, s, 12, 14.5f, 6.5f, 340, 200, c, W);
        line(L, &a, s, 5.9f, 12.3f, 12.5f, 2.5f, c, W);
        line(L, &a, s, 12.5f, 2.5f, 14.6f, 8.6f, c, W);
        line(L, &a, s, 14.6f, 8.6f, 16.2f, 7.2f, c, W);
        line(L, &a, s, 16.2f, 7.2f, 18.1f, 12.3f, c, W);
        arc(L, &a, s, 12, 16.2f, 2.6f, 0, 180, c, W);
        break;
    case HK_T_WATER: /* Tropfen */
        arc(L, &a, s, 12, 14.5f, 6.5f, 335, 205, c, W);
        line(L, &a, s, 6.1f, 11.8f, 12, 2.8f, c, W);
        line(L, &a, s, 12, 2.8f, 17.9f, 11.8f, c, W);
        arc(L, &a, s, 12, 14.5f, 3.4f, 30, 90, c, W);
        break;
    default: /* Haus */
        line(L, &a, s, 3.5f, 11.5f, 12, 4, c, W);
        line(L, &a, s, 12, 4, 20.5f, 11.5f, c, W);
        rrect(L, &a, s, 6, 10.5f, 18, 20, 2, c, W, LV_OPA_TRANSP);
        break;
    }
}

static void delete_cb(lv_event_t *e)
{
    free(lv_obj_get_user_data(lv_event_get_target(e)));
}

lv_obj_t *hk_icon_create(lv_obj_t *parent, int32_t size)
{
    lv_obj_t *o = ui_plain(parent);
    lv_obj_set_size(o, size, size);
    lv_obj_set_clickable(o, false);
    icon_t *ic = calloc(1, sizeof *ic);
    if (ic) ic->type = HK_T_UNKNOWN, ic->color = UI_COL_WHITE;
    lv_obj_set_user_data(o, ic);
    lv_obj_add_event_cb(o, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, delete_cb, LV_EVENT_DELETE, NULL);
    return o;
}

void hk_icon_set(lv_obj_t *o, hk_type_t type, lv_color_t color, bool active)
{
    icon_t *ic = lv_obj_get_user_data(o);
    if (!ic || (ic->type == type && lv_color_eq(ic->color, color) && ic->active == active)) return;
    ic->type = type, ic->color = color, ic->active = active;
    lv_obj_invalidate(o);
}
