/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_room.c – Raum: Geräte als senkrechte Walze, das gewählte Gerät liegt groß auf einer Karte in der Mitte.
 *
 * Die Karte steht still, die Zeilen gleiten durch sie hindurch (Feder aus ui_list). Damit wird die Glaskarte
 * nur einmal je Tönung gerechnet und nicht bei jedem Bild. Drehen wählt, Tippen auf die Karte öffnet das
 * Gerät (Szene: auslösen), Tippen auf eine Nachbarzeile wählt sie, langes Drücken schaltet direkt.
 * Wischen links/rechts wechselt den Raum (kleine Pfeile am Rand zeigen, wohin es geht).
 * Die Favoriten zeigt je nach Einstellung scr_overview.c als Symbole; Auswahl und Kopfzeile bleiben hier.
 *
 * Farbwechsel: Je Gerätetyp gibt es eine eigene, einmal gerechnete Glaskarte (im Leerlauf vorab), es wird nur
 * umgeschaltet. Der Hintergrund folgt dem gewählten Typ erst, wenn die Auswahl kurz ruht: Beim Durchdrehen
 * blendet sonst bei jedem Schritt der ganze Bildschirm über.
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
#define STATE_W 150 /* höchstens; sonst so breit wie der Text */
#define HIT_CARD 1
#define HIT_ROW 10   /* + Abstand zur Mitte + 3 */
#define HIT_TILE 100 /* Übersicht: + Nummer des Geräts */
#define HEAD_DY 22   /* Kopfzeile tiefer als im Kern: oben ist der Kreis zu eng */
#define TINT_REST_MS 260 /* so lange muss die Auswahl ruhen, bis der Hintergrund die Farbe wechselt */
#define NTYPES (HK_T_UNKNOWN + 1)
#define CHEV_X 24    /* Pfeile: Abstand vom Rand */

typedef struct {
    lv_obj_t *box, *icon, *name, *state;
    int dev;      /* zuletzt gezeigtes Gerät (-1 = keins): Aufteilung nur bei Änderung neu */
    bool sel;     /* war die gewählte Zeile (Lauftext) */
} row_t;

#define NAME_PX 22       /* Name in der Liste … */
#define NAME_PX_SMALL 18 /* … kleiner, wenn er sonst nicht passt; reicht auch das nicht, läuft er durch */

static lv_obj_t *s_card_classic, *s_empty, *s_chev[2];
static ui_glass_t s_cards[NTYPES]; /* eine fertige Glaskarte je Gerätetyp */
static int s_card_shown = -1;
static hk_type_t s_want = HK_T_UNKNOWN; /* Farbe der Auswahl, wird nach TINT_REST_MS zum Hintergrund */
static uint32_t s_want_t;
static const lv_point_precise_t CHEV_L[] = {{9, 0}, {0, 9}, {9, 18}};
static const lv_point_precise_t CHEV_R[] = {{0, 0}, {9, 9}, {0, 18}};
static ui_header_t s_head;
static row_t s_rows[ROWS];
static uint16_t s_devs[HK_MAX_DEVICES];
static int s_n;
static char s_key[24];

static ui_list_t *list(void)
{
    snprintf(s_key, sizeof s_key, "hk:room:%d", hk.page);
    return ui_list(s_key, s_n);
}

static bool overview(void)
{
    return hk.fav_grid && hk.page >= 0 && hk.page < hk.npages && hk.page_room[hk.page] == HK_PAGE_FAV;
}

int hk_scr_room_selected(void)
{
    if (!s_n) return -1;
    ui_list_t *l = list();
    return s_devs[l->sel];
}

static int index_of(int dev)
{
    s_n = hk_ui_page_devices(hk.page, s_devs, HK_MAX_DEVICES);
    for (int i = 0; i < s_n; i++) {
        if (s_devs[i] == dev) return i;
    }
    return -1;
}

int hk_scr_room_neighbor(int dev, int dir)
{
    int i = index_of(dev);
    if (i < 0 || !dir) return -1;
    for (i += dir; i >= 0 && i < s_n; i += dir) {
        if (hk.m->devices[s_devs[i]].type != HK_T_SCENE) return s_devs[i];
    }
    return -1;
}

void hk_scr_room_select(int dev)
{
    int i = index_of(dev);
    if (i >= 0) ui_list_jump(list(), i);
}

void hk_scr_room_create(lv_obj_t *parent)
{
    s_card_classic = ui_plain(parent);
    lv_obj_set_size(s_card_classic, CARD_W, CARD_H);
    lv_obj_set_pos(s_card_classic, UI_R - CARD_W / 2, CY - CARD_H / 2);
    lv_obj_set_style_radius(s_card_classic, CARD_H / 2, 0);
    lv_obj_set_style_bg_opa(s_card_classic, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_card_classic, lv_color_make(24, 24, 28), 0);
    lv_obj_set_style_border_width(s_card_classic, 1, 0);
    lv_obj_set_style_border_color(s_card_classic, lv_color_make(52, 52, 58), 0);
    for (int t = 0; t < NTYPES; t++) ui_glass_create(&s_cards[t], parent);
    for (int i = 0; i < ROWS; i++) {
        row_t *r = &s_rows[i];
        r->dev = -1;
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
    hk_scr_overview_create(parent);
    s_head.dy = HEAD_DY;
    ui_header_create(&s_head, parent);
    for (int i = 0; i < 2; i++) { /* Hinweis: hier lässt sich zum Nachbarraum wischen */
        s_chev[i] = lv_line_create(lv_obj_get_parent(parent)); /* fest am Rand: blättert nicht mit */
        lv_line_set_points(s_chev[i], i ? CHEV_R : CHEV_L, 3);
        lv_obj_set_style_line_width(s_chev[i], 3, 0);
        lv_obj_set_style_line_rounded(s_chev[i], true, 0);
        lv_obj_set_style_line_color(s_chev[i], UI_COL_WHITE, 0);
        lv_obj_set_pos(s_chev[i], i ? UI_D - CHEV_X - 9 : CHEV_X, CY - 9);
        lv_obj_set_hidden(s_chev[i], true);
    }
    s_empty = ui_label(parent, 22, UI_FONT_REGULAR, UI_COL_GREY);
    ui_label_center(s_empty, CY, 60, false);
}

/* Zustand so breit wie nötig (nie gekürzt), der Name bekommt den Rest: in voller Größe, sonst kleiner,
 * sonst läuft er in der gewählten Zeile durch (in den anderen „…“, bis sie gewählt sind) */
static void row_layout(row_t *r, const char *name, const char *st, bool sel)
{
    lv_point_t sz;
    lv_text_get_size(&sz, st, ui_font(20, UI_FONT_REGULAR), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int32_t sw = sz.x + 2 > STATE_W ? STATE_W : sz.x + 2;
    lv_obj_set_width(r->state, sw);
    lv_label_set_text(r->state, st);
    int32_t avail = ROW_W - 8 - ICON - 18 - sw - 8 - 12;
    int px = NAME_PX;
    lv_text_get_size(&sz, name, ui_font(NAME_PX, UI_FONT_SEMIBOLD), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    bool fits = sz.x <= avail;
    if (!fits) {
        px = NAME_PX_SMALL;
        lv_text_get_size(&sz, name, ui_font(px, UI_FONT_SEMIBOLD), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        fits = sz.x <= avail;
    }
    const lv_font_t *f = ui_font(px, UI_FONT_SEMIBOLD);
    if (lv_obj_get_style_text_font(r->name, 0) != f) lv_obj_set_style_text_font(r->name, f, 0);
    lv_label_long_mode_t mode = !fits && sel ? LV_LABEL_LONG_MODE_SCROLL_CIRCULAR : LV_LABEL_LONG_MODE_DOTS;
    if (lv_label_get_long_mode(r->name) != mode) lv_label_set_long_mode(r->name, mode);
    lv_obj_set_size(r->name, avail, lv_font_get_line_height(f));
    lv_obj_align(r->name, LV_ALIGN_LEFT_MID, 8 + ICON + 18, 0);
    lv_label_set_text(r->name, name);
}

/* Senkrecht wischen: höchstens ein Gerät je Geste */
static ui_list_t *s_held; /* Liste am Finger, NULL = keine */
static int s_held_sel;    /* Auswahl beim Aufsetzen */
static bool s_held_end;   /* über das Ende der Liste hinaus gewischt */

void hk_scr_room_drag(int32_t dy, bool take)
{
    if (!s_n || overview()) return;
    if (!s_held) {
        s_held = list();
        s_held_sel = s_held->sel;
        s_held->held = true;
        s_held->vel = 0;
    }
    const int dir = dy < 0 ? 1 : -1;
    const bool ok = s_held_sel + dir >= 0 && s_held_sel + dir < s_n;
    float way = fminf(fabsf((float)dy) / PITCH, 1.0f);
    if (!ok) way *= 0.25f; /* Ende: folgt nur gedämpft */
    s_held->pos = (float)s_held_sel + (float)dir * way;
    const int sel = ok && take ? s_held_sel + dir : s_held_sel;
    if (sel != s_held->sel) ui_haptic(0);
    s_held->sel = sel;
    s_held_end = !ok && take;
    hk.dirty = true;
}

bool hk_scr_room_dragging(void) { return s_held != NULL; }

void hk_scr_room_drag_end(void)
{
    if (!s_held) return;
    s_held->held = false;
    s_held = NULL;
    if (s_held_end) ui_haptic(1);
    s_held_end = false;
    hk.dirty = true;
}

/* i im Kreis: 0 … n-1, auch für negative i */
static int wrap(int i, int n) { return (i % n + n) % n; }

void hk_scr_room_turn(int n)
{
    if (!s_n || s_held) return;
    ui_list_t *l = list();
    int before = l->sel;
    if (overview()) ui_list_jump(l, wrap(l->sel + n, s_n)); /* endlos: nach dem letzten Symbol das erste */
    else ui_list_move(l, s_n, n);
    if (l->sel != before) ui_haptic(0);
    hk.dirty = true;
}

void hk_scr_room_swipe(int dir)
{
    if (!overview()) {
        hk_scr_room_turn(dir);
        return;
    }
    const int size = hk_scr_overview_panel_size(), panels = hk_scr_overview_panels(s_n);
    if (!s_n || panels < 2) {
        ui_haptic(1); /* keine weitere Tafel */
        return;
    }
    ui_list_jump(list(), wrap(list()->sel / size + dir, panels) * size); /* endlos in beide Richtungen */
    ui_haptic(0);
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

void hk_scr_room_tap(int x, int y)
{
    int hit = ui_hit_test(x, y);
    if (hit == HIT_CARD) {
        int dev = hk_scr_room_selected();
        if (dev < 0) return;
        if (hk.m->devices[dev].type == HK_T_SCENE) quick(dev);
        else hk_nav_open_device(dev);
    } else if (hit >= HIT_TILE) {
        if (hit - HIT_TILE >= s_n) return;
        int dev = s_devs[hit - HIT_TILE];
        ui_list_jump(list(), hit - HIT_TILE);
        if (hk.m->devices[dev].type == HK_T_SCENE) quick(dev);
        else hk_nav_open_device(dev);
    } else if (hit >= HIT_ROW) {
        hk_scr_room_turn(hit - HIT_ROW - 3);
    }
}

void hk_scr_room_long_press(int x, int y)
{
    if (overview()) { /* gemeint ist das Symbol unter dem Finger */
        int hit = ui_hit_test(x, y);
        if (hit < HIT_TILE || hit - HIT_TILE >= s_n) return;
        ui_list_jump(list(), hit - HIT_TILE);
        hk.dirty = true;
    }
    int dev = hk_scr_room_selected();
    if (dev >= 0 && !quick(dev)) ui_haptic(1);
}

static void card_style(ui_glass_style_t *st, hk_type_t t)
{
    ui_glass_style(st, ui_glass_lv()->sel_dark, t == HK_T_UNKNOWN ? UI_COL_WHITE : hk_type_color(t),
                   ui_glass_lv()->sel_tint);
}

static void card_place(hk_type_t t)
{
    ui_glass_style_t st;
    card_style(&st, t);
    ui_glass_place_frost(&s_cards[t], hk_glass_frost(t), (uint32_t)t + 1, UI_R - CARD_W / 2, CY - CARD_H / 2,
                         CARD_W, CARD_H, CARD_H / 2, &st, 1);
}

static void cards_hide(int except)
{
    for (int t = 0; t < NTYPES; t++) {
        if (t != except) ui_glass_hide(&s_cards[t]);
    }
}

bool hk_scr_room_warm(void)
{
    if (!ui_glass_on()) return true;
    for (int t = 0; t < NTYPES; t++) {
        if (s_cards[t].px) continue;
        card_place((hk_type_t)t); /* einmal rechnen, gleich wieder verbergen */
        if (t != s_card_shown) ui_glass_hide(&s_cards[t]);
        return false;
    }
    return true;
}

void hk_scr_room_render(uint32_t now, float dt, bool shown)
{
    if (!shown || hk.screen != HK_SCR_ROOM || hk_nav_sliding()) {
        ui_vis(s_chev[0], true);
        ui_vis(s_chev[1], true);
    }
    if (!shown) {
        hk_scr_overview_hide();
        cards_hide(-1);
        s_card_shown = -1;
        return;
    }
    s_n = hk_ui_page_devices(hk.page, s_devs, HK_MAX_DEVICES);
    ui_list_t *l = list();
    const bool glass = ui_glass_on();
    const bool grid = overview();
    const int sel_dev = s_n ? s_devs[l->sel] : -1;
    /* Übersicht: viele Farben auf einmal, der Hintergrund bleibt dort neutral */
    const hk_type_t sel_type = sel_dev >= 0 && !grid ? hk.m->devices[sel_dev].type : HK_T_UNKNOWN;
    if (sel_type != s_want) {
        s_want = sel_type;
        s_want_t = now;
    }
    if (hk.screen == HK_SCR_ROOM && lv_tick_diff(now, s_want_t) >= TINT_REST_MS) hk_glass_tint(s_want);

    /* Kopfzeile: Raumname, darunter Anzahl aktiver Geräte */
    int active = 0;
    for (int i = 0; i < s_n; i++) active += hk_ui_dev_active(s_devs[i]);
    char sub[72]; /* Tafel „1/2 · “ und Name */
    const int panels = grid ? hk_scr_overview_panels(s_n) : 1;
    if (grid && sel_dev >= 0 && panels > 1) /* Auswahl benennen, dazu die Tafel */
        snprintf(sub, sizeof sub, "%d/%d · %.36s", l->sel / hk_scr_overview_panel_size() + 1, panels,
                 hk.m->devices[sel_dev].name);
    else if (grid && sel_dev >= 0) snprintf(sub, sizeof sub, "%.44s", hk.m->devices[sel_dev].name);
    else if (active) snprintf(sub, sizeof sub, TR("%d aktiv"), active);
    else snprintf(sub, sizeof sub, "%s", s_n ? TR("Alles aus") : "");
    const int pages = hk_nav_pages();
    ui_header_set(&s_head, hk_ui_page_title(hk.page), sub, pages, hk.page);
    if (hk.screen == HK_SCR_ROOM && !hk_nav_sliding()) {
        ui_vis(s_chev[0], hk.page <= 0);
        ui_vis(s_chev[1], hk.page >= pages - 1);
    }
    ui_opa(s_chev[0], 0.35f);
    ui_opa(s_chev[1], 0.35f);

    if (grid) {
        cards_hide(-1);
        s_card_shown = -1;
        ui_vis(s_card_classic, true);
        for (int i = 0; i < ROWS; i++) ui_vis(s_rows[i].box, true);
        ui_vis(s_empty, true); /* ohne Favoriten gibt es die Seite nicht */
        hk_scr_overview_render(s_devs, s_n, l->sel, HIT_TILE, dt);
        return;
    }
    hk_scr_overview_hide();

    /* Karte in der Mitte: die fertige des Typs zeigen, die anderen verbergen */
    if (s_n && glass) {
        card_place(sel_type);
        s_card_shown = sel_type;
        cards_hide(sel_type);
    } else {
        cards_hide(-1);
        s_card_shown = -1;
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
        if (off < -1.3f) opa *= fmaxf(0.0f, (off + 1.9f) / 0.6f); /* oben frei lassen für die Kopfzeile */
        if (opa < 0.02f) {
            ui_vis(r->box, true);
            continue;
        }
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
        bool is_sel = idx == l->sel;
        if (!ui_label_text_is(r->state, st) || !ui_label_text_is(r->name, d->name) || r->dev != dev ||
            r->sel != is_sel)
            row_layout(r, d->name, st, is_sel);
        r->dev = dev;
        r->sel = is_sel;
        ui_marquee_fade(r->name); /* auch ohne Lauftext: nimmt eine alte Ausblendung wieder weg */
        const hk_value_t *pending = NULL;
        if (d->nprops) pending = hk_ui_val(dev, d->props[0].key);
        /* auf dem Glas der Mitte weiß: die Typfarbe auf Glas derselben Farbe ist kaum zu lesen (~2,7:1) */
        ui_color(r->state, on ? (glass && dist < 0.5f ? UI_COL_WHITE : tc) : (glass ? UI_COL_GLASS_SUB : UI_COL_GREY));
        ui_opa(r->state, pending && pending->kind != HK_V_NONE && !pending->ack ? 0.6f : 1.0f);
        hk_icon_set(r->icon, d->type, on ? tc : (glass ? UI_COL_LIGHT : UI_COL_GREY), on);
        if (dist < 2.2f && fabsf(off) > 0.5f) ui_hit_add(HIT_ROW + (idx - l->sel) + 3, UI_R, (int32_t)y, PITCH / 2 - 4);
    }

    /* leerer Raum */
    ui_vis(s_empty, s_n != 0);
    if (!s_n) ui_text(s_empty, hk.m->ndevices ? TR("Keine Geräte in diesem Raum") : TR("Noch keine Geräte"));
}
