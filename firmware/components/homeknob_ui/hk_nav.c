/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_nav.c – Navigation von HomeKnob: Gesten, Wechsel zwischen Raum und Gerät, Hintergrund.
 *
 * Zwei Ebenen: der Raum (Geräteliste, Wischen links/rechts = anderer Raum) und das Gerät (Regler).
 * Antippen öffnet ein Gerät, Wischen nach rechts geht zurück. Der Wechsel ist ein kurzer Zoom mit
 * Überblendung (nur Deckkraft und Versatz der beiden Ebenen, kein Bildschirmfoto: günstig auf dem Gerät).
 * Im Glas-Design liegt dahinter der getönte Hintergrund des gewählten Gerätetyps; wechselt der Typ, blendet
 * der neue über den alten.
 *
 * Raumwechsel wie beim Blättern in SoKnob: Zu Beginn des Wischens wird die sichtbare Seite einmal als Bild
 * festgehalten (mit Transparenz, ohne Hintergrund). Danach zeigt die Ebene des Raums schon den Nachbarraum,
 * live und daneben; beide folgen dem Finger in dieselbe Richtung. Beim Loslassen gleitet der neue Raum
 * ganz herein oder alles federt zurück. Die Einstellungen (rechts vom letzten Raum) blättern genauso.
 * In der Geräteansicht geht es ebenso senkrecht: hoch/runter wechselt zum nächsten bzw. vorigen Gerät.
 */
#include "hk_priv.h"
#include "ui_script.h"
#include "ui_start.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define TAP_MAX 18        /* px: bis hierhin ist es ein Tippen */
#define SWIPE_MIN 60      /* px: ab hier ein Wischen */
#define LONG_PRESS_MS 550
#define ZOOM_MS 300       /* Raum ↔ Gerät */
#define BG_FADE_MS 320    /* Hintergrund wechselt die Tönung */
#define PAGE_PX 400       /* Abstand zweier Seiten beim Blättern */
#define SLIDE_MS 280      /* Loslassen: hinein- bzw. zurückgleiten */
#define SLIDE_RUBBER 0.25f /* am Ende: Seite folgt dem Finger nur gedämpft */
#define WARM_EVERY_MS 120  /* Leerlauf: so oft eine Farbe bzw. Karte vorab rechnen */

static lv_obj_t *s_root, *s_bg[2], *s_room, *s_device, *s_input;
static int s_bg_front;
static const lv_image_dsc_t *s_bg_src[2];
static uint32_t s_bg_t0;

/* Wechsel zwischen den Ebenen: 0 = Raum, 1 = Gerät, dazwischen Übergang */
static float s_zoom, s_zoom_to;
static bool s_shown = true;

static struct {
    bool down, moved, long_done;
    int axis; /* 0 offen, 1 waagerecht, 2 senkrecht */
    lv_point_t p0, last;
    uint32_t t0;
} s_drag;

/* Blättern zwischen Räumen */
typedef enum { SL_IDLE, SL_DRAG, SL_FINISH, SL_CANCEL } slide_t;
static slide_t s_sl;
static float s_slide, s_slide_from; /* Versatz der alten Seite in px (folgt dem Finger) */
static uint32_t s_slide_t0;
static int s_dir;                   /* die live gezeigte Seite liegt in dieser Richtung, 0 = keine (Ende) */
static hk_screen_t s_orig_screen;   /* Seite beim Beginn */
static int s_orig_page;
static bool s_vert;                 /* senkrecht: Geräte des Raums (Geräteansicht) statt Seiten */
static int s_orig_dev;
static lv_obj_t *s_snap_img;        /* Bild der alten Seite */
static lv_draw_buf_t *s_snap;
static uint32_t s_warm_t;
static bool s_warm_done;

/* Ziehen der Raumliste abbrechen: der Rest der Geste zählt nicht mehr */
static void room_drag_abort(void)
{
    if (!hk_scr_room_dragging()) return;
    hk_scr_room_drag_end();
    s_drag.down = false;
}

void hk_nav_open_device(int dev)
{
    if (dev < 0 || dev >= hk.m->ndevices) return;
    room_drag_abort();
    hk.dev = dev;
    hk.screen = HK_SCR_DEVICE;
    s_zoom_to = 1;
    ui_haptic(0);
    hk.dirty = true;
}

static void slide_abort(void);

void hk_nav_back(void)
{
    if (hk.screen == HK_SCR_ROOM) return;
    if (s_vert) slide_abort();
    if (hk.screen == HK_SCR_SETTINGS) hk.page = hk.npages - 1; /* zurück zum letzten Raum */
    hk.screen = HK_SCR_ROOM;
    s_zoom_to = 0;
    hk.dirty = true;
}

int hk_nav_pages(void) { return hk.npages + (hk_scr_settings_available() ? 1 : 0); }

void hk_nav_open_settings(void)
{
    if (!hk_scr_settings_available() || hk.screen == HK_SCR_SETTINGS) return;
    if (s_vert) slide_abort();
    hk.screen = HK_SCR_SETTINGS;
    s_zoom = s_zoom_to = 0;
    ui_haptic(0);
    hk.dirty = true;
}

/* Seite in Richtung delta von (screen, page): Raum, Einstellungen (hinter dem letzten Raum) oder keine */
static bool target_of(hk_screen_t screen, int page, int delta, hk_screen_t *ts, int *tp)
{
    if (screen == HK_SCR_SETTINGS) { /* von den Einstellungen nur zurück zum letzten Raum */
        if (delta >= 0 || !hk.npages) return false;
        *ts = HK_SCR_ROOM, *tp = hk.npages - 1;
        return true;
    }
    int p = page + delta;
    if (p == hk.npages && hk_scr_settings_available()) {
        *ts = HK_SCR_SETTINGS, *tp = page;
        return true;
    }
    if (p < 0 || p >= hk.npages) return false;
    *ts = HK_SCR_ROOM, *tp = p;
    return true;
}

static void apply(hk_screen_t screen, int page)
{
    hk.screen = screen;
    hk.page = page;
    s_zoom = s_zoom_to = 0;
    hk.dirty = true;
}

static lv_obj_t *page_obj(void)
{
    if (hk.screen == HK_SCR_DEVICE) return s_device;
    return hk.screen == HK_SCR_SETTINGS ? hk_scr_settings_obj() : s_room;
}

static void apply_dev(int dev)
{
    if (dev < 0 || dev >= hk.m->ndevices) return;
    hk.dev = dev;
    hk.dirty = true;
}

/* Blättern beginnt: sichtbare Seite festhalten */
static bool slide_begin(void)
{
    if (s_sl != SL_IDLE) return false;
    room_drag_abort();
    s_orig_screen = hk.screen;
    s_orig_page = hk.page;
    s_orig_dev = hk.dev;
    s_vert = hk.screen == HK_SCR_DEVICE;
    s_dir = 0;
    s_slide = 0;
    s_snap = ui_snapshot(page_obj(), LV_COLOR_FORMAT_ARGB8888);
    if (s_snap) lv_image_set_src(s_snap_img, s_snap);
    else printf("[hk] Blättern: kein Bild der Seite (Speicher), wechsle direkt\n");
    s_sl = SL_DRAG;
    return true;
}

/* live gezeigte Seite: Nachbar in Richtung dir (falls es ihn gibt), sonst die alte */
static void slide_dir(int dir)
{
    hk_screen_t ts;
    int tp;
    if (s_vert) {
        int nb = hk_scr_room_neighbor(s_orig_dev, dir);
        if (nb < 0) dir = 0;
        if (dir == s_dir) return;
        s_dir = dir;
        if (s_snap) apply_dev(dir ? nb : s_orig_dev);
        return;
    }
    if (!target_of(s_orig_screen, s_orig_page, dir, &ts, &tp)) dir = 0;
    if (dir == s_dir) return;
    s_dir = dir;
    if (!s_snap) return; /* ohne Bild: erst beim Loslassen wechseln (slide_end) */
    if (dir) apply(ts, tp);
    else apply(s_orig_screen, s_orig_page);
}

static void slide_end(void);

static void slide_release(bool finish)
{
    s_sl = finish && s_dir ? SL_FINISH : SL_CANCEL;
    if (!s_snap) { /* kein Bild: ohne Gleiten wechseln bzw. bleiben */
        if (s_sl == SL_FINISH) ui_haptic(0);
        slide_end();
        return;
    }
    s_slide_from = s_slide;
    s_slide_t0 = lv_tick_get();
    if (s_sl == SL_FINISH) ui_haptic(0);
    hk.dirty = true;
}

/* Blättern aufräumen, ohne die gezeigte Seite zu ändern */
static void slide_drop(void)
{
    lv_image_set_src(s_snap_img, NULL);
    if (s_snap) lv_draw_buf_destroy(s_snap);
    s_snap = NULL;
    s_sl = SL_IDLE;
    s_slide = 0;
    s_dir = 0;
    s_vert = false;
    hk.dirty = true;
}

/* Gerätewechsel abbrechen, auch mit dem Finger am Display: der Rest der Geste zählt nicht mehr */
static void slide_abort(void)
{
    slide_drop();
    s_drag.down = false;
}

static void slide_end(void)
{
    if (s_vert) {
        if (s_sl != SL_FINISH) apply_dev(s_orig_dev);
        else if (!s_snap) apply_dev(hk_scr_room_neighbor(s_orig_dev, s_dir));
        hk_scr_room_select(hk.dev); /* zurück im Raum steht die Liste auf dem zuletzt gezeigten Gerät */
    } else if (s_sl == SL_FINISH) {
        hk_screen_t ts;
        int tp;
        if (!s_snap && s_dir && target_of(s_orig_screen, s_orig_page, s_dir, &ts, &tp)) apply(ts, tp);
        if (hk.screen == HK_SCR_ROOM) hk_ui_remember_page();
    } else {
        apply(s_orig_screen, s_orig_page);
    }
    slide_drop();
}

bool hk_nav_sliding(void) { return s_sl != SL_IDLE; }

void hk_nav_page(int delta)
{
    hk_screen_t ts;
    int tp;
    if (s_sl != SL_IDLE || hk.screen == HK_SCR_DEVICE || scr_wifi_showing()) return;
    if (!target_of(hk.screen, hk.page, delta, &ts, &tp)) {
        ui_haptic(1); /* Ende: kurzer Stoß statt Umbruch */
        return;
    }
    if (!slide_begin()) return;
    slide_dir(delta);
    slide_release(true); /* ohne Bild wechselt das sofort */
}

/* Geräteansicht: nächstes (1) bzw. voriges (-1) Gerät des Raums */
static void nav_device(int dir)
{
    if (s_sl != SL_IDLE || hk.screen != HK_SCR_DEVICE || s_zoom != 1 || scr_wifi_showing()) return;
    if (hk_scr_room_neighbor(hk.dev, dir) < 0) {
        ui_haptic(1);
        return;
    }
    if (!slide_begin()) return;
    slide_dir(dir);
    slide_release(true);
}

void hk_nav_layout_changed(void)
{
    if (s_vert) slide_abort(); /* Geräte haben neue Nummern */
    room_drag_abort();
    if (hk.screen == HK_SCR_DEVICE && hk.dev >= hk.m->ndevices) hk_nav_back();
    hk_ui_remember_page();
    hk.dirty = true;
}

/* ------------------------------------------------------------------ Eingaben */

static void on_release(void)
{
    if (!s_drag.down) return;
    s_drag.down = false;
    if (ui_touch_cancelled()) { /* eine Hand, kein Finger: Angefangenes zurücknehmen, nichts ausführen */
        if (hk_scr_room_dragging()) hk_scr_room_drag(0, false), hk_scr_room_drag_end();
        if (s_sl == SL_DRAG) slide_release(false);
        return;
    }
    if (hk_scr_room_dragging()) {
        ui_wake();
        hk_scr_room_drag_end();
        return;
    }
    if (s_drag.long_done) return;
    int32_t dx = s_drag.last.x - s_drag.p0.x, dy = s_drag.last.y - s_drag.p0.y;
    if (s_sl == SL_DRAG) { /* Blättern: hinein oder zurück (zählt als Bedienung: Dimmen beginnt neu) */
        ui_wake();
        const int32_t d = s_vert ? dy : dx;
        const bool end = !s_dir && abs(d) >= SWIPE_MIN;
        slide_release(abs(d) >= SWIPE_MIN);
        if (end) ui_haptic(1); /* Ende */
        return;
    }
    if (dx * dx + dy * dy < TAP_MAX * TAP_MAX) {
        hk_nav_tap(s_drag.p0.x, s_drag.p0.y);
        return;
    }
    if (!ui_wake()) return;
    if (hk.screen == HK_SCR_SETTINGS) {
        if (abs(dx) > abs(dy) && abs(dx) >= SWIPE_MIN) hk_nav_page(dx < 0 ? 1 : -1);
        else if (abs(dy) >= SWIPE_MIN && abs(dy) > abs(dx)) hk_scr_settings_turn(dy < 0 ? 3 : -3);
        return;
    }
    if (abs(dx) > abs(dy) && abs(dx) >= SWIPE_MIN) {
        if (hk.screen == HK_SCR_DEVICE) {
            if (dx > 0) hk_nav_back();
        } else {
            hk_nav_page(dx < 0 ? 1 : -1);
        }
    } else if (abs(dy) >= SWIPE_MIN && hk.screen == HK_SCR_ROOM) {
        hk_scr_room_swipe(dy < 0 ? 1 : -1); /* Übersicht, oder sehr schnell gewischt (ohne Mitziehen) */
    } else if (abs(dy) >= SWIPE_MIN) {
        nav_device(dy < 0 ? 1 : -1); /* sehr schnell gewischt: ohne Mitziehen */
    }
}

static void input_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    lv_point_t p = {0, 0};
    if (indev) lv_indev_get_point(indev, &p);
    if (code == LV_EVENT_PRESSED) {
        hk_scr_room_drag_end(); /* letzte Geste nie losgelassen: Liste wieder frei */
        s_drag.down = true, s_drag.moved = false, s_drag.long_done = false, s_drag.axis = 0;
        s_drag.p0 = s_drag.last = p;
        s_drag.t0 = lv_tick_get();
    } else if (code == LV_EVENT_PRESSING) {
        if (!s_drag.down) return;
        s_drag.last = p;
        int32_t dx = p.x - s_drag.p0.x, dy = p.y - s_drag.p0.y;
        if (!s_drag.axis && dx * dx + dy * dy > TAP_MAX * TAP_MAX) s_drag.axis = abs(dx) > abs(dy) ? 1 : 2;
        /* Seite folgt dem Finger (nicht aus dem Standby: die erste Berührung weckt nur) */
        if (s_drag.axis == 1 && s_sl == SL_IDLE && (hk.screen == HK_SCR_ROOM || hk.screen == HK_SCR_SETTINGS) &&
            s_zoom == 0 && s_zoom_to == 0 && !ui_sleeping() && !scr_wifi_showing() &&
            (hk.screen == HK_SCR_SETTINGS || !hk_scr_link_render(lv_tick_get())))
            if (slide_begin()) ui_wake(); /* Bedienung: gedimmtes Display wird hell */
        /* Geräteansicht: hoch/runter zum nächsten bzw. vorigen Gerät des Raums */
        if (s_drag.axis == 2 && s_sl == SL_IDLE && hk.screen == HK_SCR_DEVICE && s_zoom == 1 && s_zoom_to == 1 &&
            !ui_sleeping() && !scr_wifi_showing() && !hk_scr_link_render(lv_tick_get()))
            if (slide_begin()) ui_wake();
        /* Raum: hoch/runter zieht die Liste mit, ein Gerät je Geste */
        if (s_drag.axis == 2 && s_sl == SL_IDLE && hk.screen == HK_SCR_ROOM && !s_drag.long_done && s_zoom == 0 &&
            s_zoom_to == 0 && !ui_sleeping() && !scr_wifi_showing() && !hk_scr_link_render(lv_tick_get())) {
            if (!hk_scr_room_dragging()) ui_wake();
            hk_scr_room_drag(dy, abs(dy) >= SWIPE_MIN);
        }
        if (s_sl == SL_DRAG) {
            const float d = (float)(s_vert ? dy : dx);
            slide_dir(d < 0 ? 1 : -1);
            s_slide = s_dir ? d : d * SLIDE_RUBBER;
            hk.dirty = true;
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        on_release();
    }
}

static void check_long(uint32_t now)
{
    if (!s_drag.down || s_drag.long_done || s_drag.axis) return; /* gewischt: kein Halten mehr */
    int32_t dx = s_drag.last.x - s_drag.p0.x, dy = s_drag.last.y - s_drag.p0.y;
    if (dx * dx + dy * dy > TAP_MAX * TAP_MAX) return;
    if (lv_tick_diff(now, s_drag.t0) >= LONG_PRESS_MS) {
        s_drag.long_done = true;
        hk_nav_long_press(s_drag.p0.x, s_drag.p0.y);
    }
}

void hk_nav_tap(int x, int y)
{
    if (!ui_wake()) return; /* erste Berührung weckt nur */
    if (scr_wifi_showing()) { /* WLAN-Einrichtung liegt über allem: nur ihr „Abbrechen“ */
        scr_wifi_tap(x, y);
        return;
    }
    if (hk.screen == HK_SCR_SETTINGS) {
        hk_scr_settings_tap(y);
        return;
    }
    if (hk_scr_link_render(lv_tick_get())) {
        hk_scr_link_tap(x, y);
        return;
    }
    if (s_vert) return; /* gleitet noch: das Ziel steht erst am Ende fest */
    if (hk.screen == HK_SCR_DEVICE) hk_scr_device_tap(x, y);
    else hk_scr_room_tap(x, y);
}

void hk_nav_long_press(int x, int y)
{
    if (!ui_wake() || hk.screen != HK_SCR_ROOM || scr_wifi_showing()) return;
    hk_scr_room_long_press(x, y);
}

void hk_nav_detent(int n, uint32_t dt_ms)
{
    if (!ui_wake_turn()) return; /* Drehen weckt nur, wie Tippen */
    if (scr_wifi_showing() || s_vert) return; /* beim Gerätewechsel nichts verstellen */
    if (hk.screen == HK_SCR_DEVICE) hk_scr_device_turn(n, dt_ms);
    else if (hk.screen == HK_SCR_SETTINGS) hk_scr_settings_turn(n);
    else hk_scr_room_turn(n);
}

void hk_nav_key(int key)
{
    switch (key) {
    case UI_KEY_LEFT: hk.screen == HK_SCR_DEVICE ? (void)0 : hk_nav_page(1); break;
    case UI_KEY_RIGHT: hk.screen == HK_SCR_ROOM ? hk_nav_page(-1) : hk_nav_back(); break;
    case UI_KEY_UP: hk_nav_detent(-1, 200); break;
    case UI_KEY_DOWN: hk_nav_detent(1, 200); break;
    case UI_KEY_ENTER: hk_nav_tap(UI_R, UI_R); break;
    case UI_KEY_BACK: hk_nav_back(); break;
    default: break;
    }
}

void hk_nav_home(bool silently)
{
    (void)silently;
    hk_nav_back();
}

bool hk_nav_at_home(void) { return hk.screen == HK_SCR_ROOM; }

void hk_nav_start(void)
{
    if (s_sl != SL_IDLE) slide_abort();
    room_drag_abort();
    apply(HK_SCR_ROOM, 0);
    hk.page_id[0] = 0; /* ohne Daten: später die erste Seite */
    hk_ui_remember_page();
}

void hk_nav_show(bool on)
{
    s_shown = on;
    if (s_input) lv_obj_set_hidden(s_input, !on);
    hk.dirty = true;
}

/* ------------------------------------------------------------------ Aufbau und Takt */

void hk_nav_create(lv_obj_t *parent)
{
    s_root = ui_plain(parent);
    lv_obj_set_size(s_root, UI_D, UI_D);
    lv_obj_set_style_bg_color(s_root, UI_COL_BLACK, 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    for (int i = 0; i < 2; i++) {
        s_bg[i] = lv_image_create(s_root);
        lv_obj_set_pos(s_bg[i], 0, 0);
        lv_obj_set_hidden(s_bg[i], true);
    }
    s_snap_img = lv_image_create(s_root); /* alte Seite beim Blättern, über dem Hintergrund */
    lv_obj_set_pos(s_snap_img, 0, 0);
    lv_obj_set_hidden(s_snap_img, true);
    s_room = ui_plain(s_root);
    lv_obj_set_size(s_room, UI_D, UI_D);
    s_device = ui_plain(s_root);
    lv_obj_set_size(s_device, UI_D, UI_D);
    lv_obj_set_hidden(s_device, true);
    hk_scr_room_create(s_room);
    hk_scr_device_create(s_device);
    hk_scr_settings_create(s_root);
    hk_scr_link_create(s_root);
    /* unsichtbare Fläche für Gesten über allem (wie in SoKnob) */
    s_input = ui_plain(lv_layer_top());
    lv_obj_set_size(s_input, UI_D, UI_D);
    lv_obj_set_clickable(s_input, true);
    lv_obj_add_event_cb(s_input, input_cb, LV_EVENT_ALL, NULL);
}

/* Hintergrund im Glas-Design: getönt nach dem Gerätetyp, mit Überblendung beim Wechsel */
static void backdrop(uint32_t now)
{
    if (!ui_glass_on()) {
        for (int i = 0; i < 2; i++) ui_vis(s_bg[i], true);
        return;
    }
    const lv_image_dsc_t *want = hk_glass_backdrop(hk_glass_tint_type());
    if (want != s_bg_src[s_bg_front]) { /* neue Tönung kommt nach vorn und blendet ein */
        s_bg_front ^= 1;
        s_bg_src[s_bg_front] = want;
        if (want) lv_image_set_src(s_bg[s_bg_front], want);
        lv_obj_move_to_index(s_bg[s_bg_front], 1);
        s_bg_t0 = now;
    }
    float t = (float)lv_tick_diff(now, s_bg_t0) / BG_FADE_MS;
    if (t > 1) t = 1;
    ui_vis(s_bg[s_bg_front], !s_bg_src[s_bg_front]);
    ui_opa(s_bg[s_bg_front], ui_ease_in_out(t));
    ui_vis(s_bg[s_bg_front ^ 1], t >= 1 || !s_bg_src[s_bg_front ^ 1]);
    ui_opa(s_bg[s_bg_front ^ 1], 1);
    if (t < 1) hk.dirty = true;
}

/* Loslassen: neue Seite gleitet ganz herein (alte hinaus) bzw. beide zurück */
static void step_slide(uint32_t now)
{
    if (s_sl != SL_FINISH && s_sl != SL_CANCEL) return;
    hk.dirty = true;
    float to = s_sl == SL_FINISH ? (float)(-s_dir * PAGE_PX) : 0;
    float t = (float)lv_tick_diff(now, s_slide_t0) / SLIDE_MS;
    if (t >= 1) {
        slide_end();
        return;
    }
    float e = 1 - (1 - t) * (1 - t) * (1 - t); /* bremst zum Ende */
    s_slide = s_slide_from + (to - s_slide_from) * e;
}

/* Farben, Glasflächen und Einstellungsseite vorab rechnen, damit später nichts stockt: beim Start ein Schritt je
 * Takt (Startbild), sonst (Glas erst später eingeschaltet) nebenbei im Leerlauf */
#define WARM_STEPS (HK_TINT_SETTINGS + 1 + 3 * (HK_T_UNKNOWN + 1) + 8) /* ungefähr, nur für den Fortschritt */

float hk_nav_warm(void)
{
    static int n;
    if (s_warm_done || !ui_glass_on()) return 1;
    n++;
    if (hk_glass_warm() && hk_scr_room_warm() && hk_scr_device_warm() && hk_scr_overview_warm() && hk_scr_settings_warm()) {
        s_warm_done = true;
        return 1;
    }
    return fminf(0.97f, (float)n / (float)WARM_STEPS);
}

static void step_warm(uint32_t now)
{
    if (s_warm_done || ui_start_showing() || s_drag.down || s_sl != SL_IDLE || s_zoom != s_zoom_to) return;
    if (lv_tick_diff(now, s_warm_t) < WARM_EVERY_MS) return;
    s_warm_t = now;
    hk_nav_warm();
}

void hk_nav_tick(uint32_t now, float dt)
{
    check_long(now);
    ui_lists_step(dt);
    step_slide(now);
    step_warm(now);
    /* Zoom zwischen Raum und Gerät */
    if (s_zoom != s_zoom_to) {
        float step = dt * 1000.0f / ZOOM_MS;
        s_zoom += s_zoom < s_zoom_to ? step : -step;
        if ((s_zoom_to == 1 && s_zoom > 1) || (s_zoom_to == 0 && s_zoom < 0)) s_zoom = s_zoom_to;
        hk.dirty = true;
    }
    if (!s_shown) return;
    ui_hits_clear();
    const float z = ui_ease_in_out(s_zoom);
    /* Raum tritt zurück (leicht nach oben, blasser), Gerät kommt nach vorn */
    const bool set = hk.screen == HK_SCR_SETTINGS;
    ui_vis(s_room, z >= 1 || set);
    ui_vis(s_device, z <= 0 || set);
    ui_opa(s_device, z);
    ui_style_num(s_room, LV_STYLE_TRANSLATE_Y, (int32_t)(-24 * z), 0);
    /* Blättern: alte Seite als Bild bei s_slide, die live gezeigte daneben */
    const int32_t live_x = /* senkrecht (s_vert): in y */ (int32_t)(s_dir && s_snap ? s_slide + s_dir * PAGE_PX : s_slide);
    ui_style_num(s_room, LV_STYLE_TRANSLATE_X, hk.screen == HK_SCR_ROOM ? live_x : 0, 0);
    if (hk_scr_settings_obj()) ui_style_num(hk_scr_settings_obj(), LV_STYLE_TRANSLATE_X, set ? live_x : 0, 0);
    const bool snap = s_snap && s_sl != SL_IDLE && s_dir;

    ui_vis(s_snap_img, !snap);
    if (snap) {
        lv_obj_set_pos(s_snap_img, s_vert ? 0 : (int32_t)s_slide, s_vert ? (int32_t)s_slide : 0);
        ui_opa(s_snap_img, 1.0f - fminf(fabsf(s_slide) / PAGE_PX, 1.0f) * 0.7f);
    }
    ui_opa(s_room, 1 - z);
    ui_style_num(s_device, LV_STYLE_TRANSLATE_Y, (int32_t)(30 * (1 - z)) + (s_vert ? live_x : 0), 0);
    if (set) hk_glass_tint(HK_TINT_SETTINGS);
    bool link = !set && hk_scr_link_render(now);
    if (set) hk_scr_link_render_off();
    backdrop(now);
    hk_scr_room_render(now, dt, !link && !set && z < 1);
    hk_scr_device_render(now, dt, !link && !set && z > 0);
    hk_scr_settings_render(now, dt, set);
    ui_vis_commit();
    hk.dirty = false;
}
