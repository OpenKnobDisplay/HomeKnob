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
 */
#include "hk_priv.h"

#include <stdlib.h>

#define TAP_MAX 18        /* px: bis hierhin ist es ein Tippen */
#define SWIPE_MIN 60      /* px: ab hier ein Wischen */
#define LONG_PRESS_MS 550
#define ZOOM_MS 300       /* Raum ↔ Gerät */
#define BG_FADE_MS 420    /* Hintergrund wechselt die Tönung */

static lv_obj_t *s_root, *s_bg[2], *s_room, *s_device, *s_input;
static int s_bg_front;
static const lv_image_dsc_t *s_bg_src[2];
static uint32_t s_bg_t0;

/* Wechsel zwischen den Ebenen: 0 = Raum, 1 = Gerät, dazwischen Übergang */
static float s_zoom, s_zoom_to;
static bool s_shown = true;

static struct {
    bool down, moved, long_done;
    lv_point_t p0, last;
    uint32_t t0;
} s_drag;

void hk_nav_open_device(int dev)
{
    if (dev < 0 || dev >= hk.m->ndevices) return;
    hk.dev = dev;
    hk.screen = HK_SCR_DEVICE;
    s_zoom_to = 1;
    ui_haptic(0);
    hk.dirty = true;
}

void hk_nav_back(void)
{
    if (hk.screen == HK_SCR_ROOM) return;
    if (hk.screen == HK_SCR_SETTINGS) hk.page = hk.npages - 1; /* zurück zum letzten Raum */
    hk.screen = HK_SCR_ROOM;
    s_zoom_to = 0;
    hk.dirty = true;
}

int hk_nav_pages(void) { return hk.npages + (scr_settings_available() ? 1 : 0); }

void hk_nav_open_settings(void)
{
    if (!scr_settings_available() || hk.screen == HK_SCR_SETTINGS) return;
    hk.screen = HK_SCR_SETTINGS;
    s_zoom = s_zoom_to = 0;
    ui_haptic(0);
    hk.dirty = true;
}

void hk_nav_page(int delta)
{
    if (hk.screen == HK_SCR_SETTINGS) { /* Einstellungen: nur zurück nach rechts */
        if (delta < 0 && hk.npages) hk_nav_back();
        else ui_haptic(1);
        return;
    }
    int p = hk.page + delta;
    if (p == hk.npages && scr_settings_available()) { /* hinter dem letzten Raum: Einstellungen */
        hk_nav_open_settings();
        return;
    }
    if (hk.npages < 2) return;
    if (p < 0 || p >= hk.npages) {
        ui_haptic(1); /* Ende: kurzer Stoß statt Umbruch */
        return;
    }
    hk.page = p;
    hk_ui_remember_page();
    ui_haptic(0);
    hk.dirty = true;
}

void hk_nav_layout_changed(void)
{
    if (hk.screen == HK_SCR_DEVICE && hk.dev >= hk.m->ndevices) hk_nav_back();
    hk_ui_remember_page();
    hk.dirty = true;
}

/* ------------------------------------------------------------------ Eingaben */

static void on_release(void)
{
    if (!s_drag.down) return;
    s_drag.down = false;
    if (s_drag.long_done) return;
    int32_t dx = s_drag.last.x - s_drag.p0.x, dy = s_drag.last.y - s_drag.p0.y;
    if (dx * dx + dy * dy < TAP_MAX * TAP_MAX) {
        hk_nav_tap(s_drag.p0.x, s_drag.p0.y);
        return;
    }
    if (!ui_wake()) return;
    if (hk.screen == HK_SCR_SETTINGS) {
        if (abs(dx) > abs(dy) && abs(dx) >= SWIPE_MIN) hk_nav_page(dx < 0 ? 1 : -1);
        else if (abs(dy) >= SWIPE_MIN) scr_settings_turn(dy < 0 ? 3 : -3);
        return;
    }
    if (abs(dx) > abs(dy) && abs(dx) >= SWIPE_MIN) {
        if (hk.screen == HK_SCR_DEVICE) {
            if (dx > 0) hk_nav_back();
        } else {
            hk_nav_page(dx < 0 ? 1 : -1);
        }
    } else if (abs(dy) >= SWIPE_MIN && hk.screen == HK_SCR_ROOM) {
        scr_room_turn(dy < 0 ? 2 : -2); /* Wischen hoch/runter blättert in der Liste */
    }
}

static void input_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    lv_point_t p = {0, 0};
    if (indev) lv_indev_get_point(indev, &p);
    if (code == LV_EVENT_PRESSED) {
        s_drag.down = true, s_drag.moved = false, s_drag.long_done = false;
        s_drag.p0 = s_drag.last = p;
        s_drag.t0 = lv_tick_get();
    } else if (code == LV_EVENT_PRESSING) {
        s_drag.last = p;
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        on_release();
    }
}

static void check_long(uint32_t now)
{
    if (!s_drag.down || s_drag.long_done) return;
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
    if (hk.screen == HK_SCR_SETTINGS) {
        scr_settings_tap(y);
        return;
    }
    if (scr_link_render(lv_tick_get())) {
        scr_link_tap(x, y);
        return;
    }
    if (hk.screen == HK_SCR_DEVICE) scr_device_tap(x, y);
    else scr_room_tap(x, y);
}

void hk_nav_long_press(int x, int y)
{
    if (!ui_wake() || hk.screen != HK_SCR_ROOM) return;
    scr_room_long_press(x, y);
}

void hk_nav_detent(int n, uint32_t dt_ms)
{
    if (hk.screen == HK_SCR_DEVICE) scr_device_turn(n, dt_ms);
    else if (hk.screen == HK_SCR_SETTINGS) scr_settings_turn(n);
    else scr_room_turn(n);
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
    s_room = ui_plain(s_root);
    lv_obj_set_size(s_room, UI_D, UI_D);
    s_device = ui_plain(s_root);
    lv_obj_set_size(s_device, UI_D, UI_D);
    lv_obj_set_hidden(s_device, true);
    scr_room_create(s_room);
    scr_device_create(s_device);
    scr_settings_create(s_root);
    scr_link_create(s_root);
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

void hk_nav_tick(uint32_t now, float dt)
{
    check_long(now);
    ui_lists_step(dt);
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
    ui_opa(s_room, 1 - z);
    ui_opa(s_device, z);
    ui_style_num(s_room, LV_STYLE_TRANSLATE_Y, (int32_t)(-24 * z), 0);
    ui_style_num(s_device, LV_STYLE_TRANSLATE_Y, (int32_t)(30 * (1 - z)), 0);
    if (set) hk_glass_tint(HK_T_UNKNOWN);
    bool link = !set && scr_link_render(now);
    if (set) scr_link_render_off();
    backdrop(now);
    scr_room_render(now, dt, !link && !set && z < 1);
    scr_device_render(now, dt, !link && !set && z > 0);
    scr_settings_render(now, dt, set);
    ui_vis_commit();
    hk.dirty = false;
}
