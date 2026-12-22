/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_overview.c – Übersicht: die Favoriten als kleine Symbole mit Zustand, alles auf einen Blick.
 *
 * Ersetzt auf der Favoritenseite die Liste (Einstellung „Favoriten“). Eingeschaltete Geräte leuchten in der
 * Farbe ihres Typs, die übrigen sind blass. Drehen bewegt die Auswahl (Ring, Name in der Kopfzeile), Tippen
 * auf ein Symbol öffnet das Gerät (Szene: auslösen), langes Drücken schaltet direkt.
 *
 * Bis 6 Geräte sind die Symbole groß, darüber kleiner in drei Reihen. Mehr als 11 passen nicht lesbar in den
 * Kreis: Dann geht es mit der Auswahl bzw. mit Wischen hoch/runter zur nächsten Tafel. Die Kacheln sind
 * einfache Flächen statt gerechnetem Glas: Bei Farbwechsel müsste sonst jede neu gerechnet werden.
 */
#include "hk_priv.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TILES 11       /* höchstens je Tafel */
#define CY 268         /* Mitte der Kacheln (oben steht die Kopfzeile) */
#define FADE_MS 180.0f /* neue Tafel blendet ein */

typedef struct {
    lv_obj_t *box, *disc, *icon, *state;
    int size; /* zuletzt eingestellte Größe, damit nur bei Änderung neu ausgerichtet wird */
    lv_color_t bg;
    lv_opa_t bg_opa;
} tile_t;

/* Maße für wenige (groß) und viele Geräte (klein) */
typedef struct {
    int disc, icon, font, row, cell[5]; /* cell: Breite einer Zelle bei n Kacheln in der Reihe */
} dim_t;
static const dim_t BIG = {76, 40, 19, 122, {0, 130, 130, 124, 104}};
static const dim_t SMALL = {54, 29, 16, 90, {0, 110, 110, 108, 98}};

static tile_t s_t[TILES];
static lv_obj_t *s_ring;
static float s_rx, s_ry; /* Ring gleitet zur Auswahl */
static bool s_ring_known;
static int s_panel = -1, s_n_last, s_shown_page = -1;
static float s_fade = 1;

/* Kacheln je Reihe: die Mitte ist am breitesten, unten ist der Kreis am engsten */
static int rows_of(int n, int out[3])
{
    static const uint8_t R[TILES + 1][3] = {{0}, {1}, {2}, {3}, {2, 2}, {3, 2}, {3, 3}, {2, 3, 2}, {3, 3, 2},
                                            {3, 3, 3}, {3, 4, 3}, {4, 4, 3}};
    int k = 0;
    while (k < 3 && R[n][k]) out[k] = R[n][k], k++;
    return k;
}

void scr_overview_create(lv_obj_t *parent)
{
    for (int i = 0; i < TILES; i++) {
        tile_t *t = &s_t[i];
        t->box = ui_plain(parent);
        t->disc = ui_plain(t->box);
        lv_obj_set_style_radius(t->disc, LV_RADIUS_CIRCLE, 0);
        t->icon = hk_icon_create(t->disc, SMALL.icon);
        t->state = ui_label(t->box, SMALL.font, UI_FONT_SEMIBOLD, UI_COL_GREY);
        lv_label_set_long_mode(t->state, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(t->state, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_hidden(t->box, true);
    }
    s_ring = ui_plain(parent);
    lv_obj_set_style_radius(s_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_ring, 3, 0);
    lv_obj_set_style_border_color(s_ring, UI_COL_WHITE, 0);
    lv_obj_set_hidden(s_ring, true);
}

static void tile_size(tile_t *t, const dim_t *d, int cell)
{
    const int key = d->disc * 1000 + cell;
    if (t->size == key) return;
    t->size = key;
    const lv_font_t *f = ui_font(d->font, UI_FONT_SEMIBOLD);
    const int32_t lh = lv_font_get_line_height(f);
    lv_obj_set_size(t->box, cell, d->disc + 4 + lh);
    lv_obj_set_size(t->disc, d->disc, d->disc);
    lv_obj_align(t->disc, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_size(t->icon, d->icon, d->icon);
    lv_obj_center(t->icon);
    lv_obj_set_style_text_font(t->state, f, 0);
    lv_obj_set_size(t->state, cell - 4, lh);
    lv_obj_align(t->state, LV_ALIGN_TOP_MID, 0, d->disc + 4);
}

void scr_overview_hide(void)
{
    for (int i = 0; i < TILES; i++) ui_vis(s_t[i].box, true);
    ui_vis(s_ring, true);
    s_panel = -1;
    s_ring_known = false;
}

int scr_overview_panels(int n) { return n ? (n + TILES - 1) / TILES : 1; }
int scr_overview_panel_size(void) { return TILES; }

void scr_overview_render(const uint16_t *devs, int n, int sel, int hit0, float dt)
{
    const bool glass = ui_glass_on();
    const int panel = n ? sel / TILES : 0;
    if (panel != s_panel || n != s_n_last || hk.page != s_shown_page) {
        s_fade = s_panel >= 0 && panel != s_panel ? 0 : 1; /* Tafelwechsel blendet, sonst sofort da */
        s_panel = panel, s_n_last = n, s_shown_page = hk.page;
        s_ring_known = false;
    }
    if (s_fade < 1) {
        s_fade = fminf(1, s_fade + dt * 1000.0f / FADE_MS);
        hk.dirty = true;
    }
    int cnt = n - panel * TILES;
    if (cnt > TILES) cnt = TILES;
    int rows[3] = {0};
    const int nr = cnt > 0 ? rows_of(cnt, rows) : 0;
    const dim_t *d = nr == 3 || rows[0] > 3 ? &SMALL : &BIG;
    const int block = d->disc + 4 + lv_font_get_line_height(ui_font(d->font, UI_FONT_SEMIBOLD));
    int y = CY - ((nr - 1) * d->row + block) / 2, i = 0;
    float want_x = UI_R, want_y = CY;
    for (int r = 0; r < nr; r++, y += d->row) {
        const int cell = d->cell[rows[r]];
        for (int c = 0; c < rows[r]; c++, i++) {
            tile_t *t = &s_t[i];
            const int idx = panel * TILES + i, dev = devs[idx];
            const hk_device_t *hd = &hk.m->devices[dev];
            const bool on = hk_ui_dev_active(dev);
            const lv_color_t tc = hk_type_color(hd->type);
            const int x = UI_R + (2 * c - rows[r] + 1) * cell / 2;
            tile_size(t, d, cell);
            ui_vis(t->box, false);
            lv_obj_set_pos(t->box, x - cell / 2, y);
            ui_opa(t->box, s_fade);
            /* an: kräftige Fläche mit dunklem Symbol, sonst ein Hauch von Weiß */
            const lv_color_t bg = on ? tc : UI_COL_WHITE;
            const lv_opa_t bo = on ? LV_OPA_90 : glass ? LV_OPA_10 : 34;
            if (!lv_color_eq(bg, t->bg) || bo != t->bg_opa) {
                t->bg = bg, t->bg_opa = bo;
                lv_obj_set_style_bg_color(t->disc, bg, 0);
                lv_obj_set_style_bg_opa(t->disc, bo, 0);
            }
            hk_icon_set(t->icon, hd->type, on ? lv_color_hex(0x1B1B20) : tc, false); /* die Fläche leuchtet schon */
            char st[24];
            hk_ui_dev_state(dev, st, sizeof st);
            if (!strcmp(st, TR("Geschlossen"))) snprintf(st, sizeof st, "%s", TR("Zu")); /* passt in die Kachel */
            if (!ui_label_text_is(t->state, st)) lv_label_set_text(t->state, st);
            ui_color(t->state, on ? UI_COL_WHITE : glass ? UI_COL_GLASS_SUB : UI_COL_GREY);
            const hk_value_t *v = hd->nprops ? hk_ui_val(dev, hd->props[0].key) : NULL;
            ui_opa(t->state, v && v->kind != HK_V_NONE && !v->ack ? 0.6f : 1.0f); /* noch nicht bestätigt */
            ui_hit_add(hit0 + idx, x, y + block / 2, cell / 2);
            if (idx == sel) want_x = (float)x, want_y = (float)y + (float)d->disc / 2;
        }
    }
    for (; i < TILES; i++) ui_vis(s_t[i].box, true);

    /* Ring um die Auswahl gleitet mit */
    ui_vis(s_ring, cnt <= 0);
    if (cnt <= 0) return;
    if (!s_ring_known) s_rx = want_x, s_ry = want_y, s_ring_known = true;
    const float k = 1 - expf(-dt * 18);
    s_rx += (want_x - s_rx) * k, s_ry += (want_y - s_ry) * k;
    if (fabsf(want_x - s_rx) + fabsf(want_y - s_ry) < 0.6f) s_rx = want_x, s_ry = want_y;
    else hk.dirty = true;
    const int rd = d->disc + 12;
    if (lv_obj_get_width(s_ring) != rd) lv_obj_set_size(s_ring, rd, rd);
    lv_obj_set_pos(s_ring, (int32_t)lroundf(s_rx) - rd / 2, (int32_t)lroundf(s_ry) - rd / 2);
    ui_opa(s_ring, s_fade);
}
