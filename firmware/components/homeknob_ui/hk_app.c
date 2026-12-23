/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_app.c – App HomeKnob als Modul von KnobCore: Einstellungen, Daten vom Netz-Task, Hilfen für die
 * Screens (Werte, Zustandstexte, Farben) und die Demo.
 */
#include "hk_app.h"
#include "hk_priv.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sk_setup.h"
#include "ui_apps.h"
#include "ui_battery.h"
#include "ui_start.h"

hk_ui_t hk;

/* ------------------------------------------------------------------ Einstellungen */

static struct {
    char server[64];      /* "host" oder "host:port" */
    char key[HK_KEY_LEN]; /* Schlüssel aus dem Koppeln */
    char key_server[HK_SERVER_LEN];
} s_cfg;

/* Schlüssel aus dem Netz-Task: hier abgelegt, im LVGL-Thread gespeichert */
static pthread_mutex_t s_key_lock = PTHREAD_MUTEX_INITIALIZER;
static bool s_key_new;
static char s_key_pending[HK_KEY_LEN], s_key_server_pending[HK_SERVER_LEN];

static bool parse(const char *key, char *val)
{
    if (!strcmp(key, "hk_server")) snprintf(s_cfg.server, sizeof s_cfg.server, "%s", val);
    else if (!strcmp(key, "hk_key")) snprintf(s_cfg.key, sizeof s_cfg.key, "%s", val);
    else if (!strcmp(key, "hk_key_server")) snprintf(s_cfg.key_server, sizeof s_cfg.key_server, "%s", val);
    else if (!strcmp(key, "hk_fav_grid")) hk.fav_grid = atoi(val) != 0;
    else return false;
    return true;
}

static void build(ui_settings_buf_t *b)
{
    ui_settings_put(b, "hk_server=%s\n", s_cfg.server);
    ui_settings_put(b, "hk_key=%s\n", s_cfg.key);
    ui_settings_put(b, "hk_key_server=%s\n", s_cfg.key_server);
    ui_settings_put(b, "hk_fav_grid=%d\n", hk.fav_grid);
}

static const ui_settings_section_t SECTION = {NULL, 0, parse, build};

static void register_settings(void) { ui_settings_register(&SECTION); }

const char *hk_app_server(void) { return s_cfg.server; }

void hk_app_set_server(const char *addr)
{
    snprintf(s_cfg.server, sizeof s_cfg.server, "%s", addr ? addr : "");
    ui_settings_save();
}

bool hk_app_key_load(char *server, int server_len, char *key, int key_len)
{
    pthread_mutex_lock(&s_key_lock);
    snprintf(server, (size_t)server_len, "%s", s_key_new ? s_key_server_pending : s_cfg.key_server);
    snprintf(key, (size_t)key_len, "%s", s_key_new ? s_key_pending : s_cfg.key);
    pthread_mutex_unlock(&s_key_lock);
    return key[0] != 0;
}

void hk_app_key_save(const char *server, const char *key)
{
    pthread_mutex_lock(&s_key_lock);
    snprintf(s_key_server_pending, sizeof s_key_server_pending, "%s", server ? server : "");
    snprintf(s_key_pending, sizeof s_key_pending, "%s", key ? key : "");
    s_key_new = true;
    pthread_mutex_unlock(&s_key_lock);
}

static void store_key(void)
{
    pthread_mutex_lock(&s_key_lock);
    bool n = s_key_new;
    if (n) {
        snprintf(s_cfg.key, sizeof s_cfg.key, "%s", s_key_pending);
        snprintf(s_cfg.key_server, sizeof s_cfg.key_server, "%s", s_key_server_pending);
        s_key_new = false;
    }
    pthread_mutex_unlock(&s_key_lock);
    if (n) ui_settings_flush(); /* Schlüssel sofort sichern */
}

/* ------------------------------------------------------------------ Daten */

uint32_t hk_ui_now(void) { return hk.demo ? lv_tick_get() : hk_now_ms(); }

static void rebuild_pages(void)
{
    const hk_model_t *m = hk.m;
    hk.npages = 0;
    if (m->nfav) hk.page_room[hk.npages++] = HK_PAGE_FAV;
    for (int r = 0; r < m->nrooms && hk.npages < HK_MAX_PAGES; r++) {
        for (int d = 0; d < m->ndevices; d++) {
            if (m->devices[d].room == r) {
                hk.page_room[hk.npages++] = (int8_t)r;
                break;
            }
        }
    }
    /* gezeigten Raum wiederfinden; nach dem Start keiner: erste Seite (Favoriten, falls vorhanden) */
    hk.page = 0;
    for (int i = 0; i < hk.npages; i++) {
        const char *id = hk.page_room[i] == HK_PAGE_FAV ? "fav" : m->rooms[hk.page_room[i]].id;
        if (!strcmp(id, hk.page_id)) hk.page = i;
    }
}

int hk_ui_page_devices(int page, uint16_t *out, int max)
{
    if (page < 0 || page >= hk.npages) return 0;
    const hk_model_t *m = hk.m;
    int n = 0;
    if (hk.page_room[page] == HK_PAGE_FAV) {
        for (int i = 0; i < m->nfav && n < max; i++) out[n++] = m->fav[i];
    } else {
        for (int d = 0; d < m->ndevices && n < max; d++) {
            if (m->devices[d].room == hk.page_room[page]) out[n++] = (uint16_t)d;
        }
    }
    return n;
}

const char *hk_ui_page_title(int page)
{
    if (page < 0 || page >= hk.npages) return "";
    return hk.page_room[page] == HK_PAGE_FAV ? (hk.fav_grid ? TR("Übersicht") : TR("Favoriten")) : hk.m->rooms[hk.page_room[page]].name;
}

static hk_prop_t *prop(int dev, hk_key_t key)
{
    if (dev < 0 || dev >= hk.m->ndevices) return NULL;
    return hk_device_prop(&hk.m->devices[dev], key);
}

const hk_value_t *hk_ui_val(int dev, hk_key_t key)
{
    static const hk_value_t NONE = {0};
    hk_prop_t *p = prop(dev, key);
    return p ? hk_prop_value(p, hk_ui_now()) : &NONE;
}

int hk_ui_travel(int dev, hk_key_t key, float *actual, uint32_t *travel_ms)
{
    hk_prop_t *p = prop(dev, key);
    if (!p || !hk_prop_travelling(p, hk_ui_now())) return 0;
    if (actual) *actual = p->srv.num;
    if (travel_ms) *travel_ms = p->travel_ms;
    return p->own.num > p->srv.num ? 1 : -1;
}

bool hk_ui_writable(int dev, hk_key_t key)
{
    hk_prop_t *p = prop(dev, key);
    return p && p->w && (hk.demo || hk.st.write);
}

bool hk_ui_set(int dev, hk_key_t key, hk_value_t v)
{
    hk_prop_t *p = prop(dev, key);
    if (!p) return false;
    if (!hk.demo && !hk.st.write) {
        ui_toast(TR("Nur lesen"));
        return false;
    }
    if (v.kind == HK_V_NUM) v.num = hk_prop_clamp(p, v.num);
    const bool momentary = key == HK_K_STOP || key == HK_K_TRIGGER;
    if (!momentary && !hk_prop_set_own(p, &v, hk_ui_now())) return false;
    if (hk.demo) {
        /* Demo: der „Server“ übernimmt sofort; mit Laufzeit fährt er in demo_travel hin */
        if (!momentary && !(p->travel_ms && v.kind == HK_V_NUM && p->srv.kind == HK_V_NUM)) p->srv = p->own;
        /* Licht: Helligkeit > 0 schaltet ein, 0 aus (wie ein Dimmer) */
        if (key == HK_K_BRIGHTNESS) {
            hk_prop_t *on = prop(dev, HK_K_ON);
            if (on) on->srv = hk_val_bool(v.num > 0), on->hold_until = 0;
        }
    } else {
        hk_task_set(hk.m->devices[dev].id, key, v);
    }
    hk.dirty = true;
    return true;
}

static float num(int dev, hk_key_t key, float def)
{
    const hk_value_t *v = hk_ui_val(dev, key);
    return v->kind == HK_V_NUM ? v->num : def;
}

static int boolv(int dev, hk_key_t key)
{
    const hk_value_t *v = hk_ui_val(dev, key);
    return v->kind == HK_V_BOOL ? v->b : -1;
}

bool hk_ui_dev_active(int dev)
{
    const hk_device_t *d = &hk.m->devices[dev];
    switch (d->type) {
    case HK_T_LIGHT: {
        int on = boolv(dev, HK_K_ON);
        return on >= 0 ? on : num(dev, HK_K_BRIGHTNESS, 0) > 0;
    }
    case HK_T_SWITCH: return boolv(dev, HK_K_ON) == 1;
    case HK_T_BLIND: return num(dev, HK_K_POSITION, 0) > 0;
    case HK_T_THERMOSTAT: return num(dev, HK_K_SETPOINT, 0) > num(dev, HK_K_ACTUAL, 99) + 0.2f;
    case HK_T_SENSOR: return boolv(dev, HK_K_CONTACT) == 1 || boolv(dev, HK_K_MOTION) == 1;
    case HK_T_ENERGY: /* die Sonne liefert; ohne Solaranlage: es wird etwas verbraucht */
        return num(dev, hk_device_prop((hk_device_t *)d, HK_K_PV) ? HK_K_PV : HK_K_LOAD, 0) > 50;
    default: return false;
    }
}

void hk_fmt_num(char *buf, int cap, float x, int decimals)
{
    if (decimals <= 0 || fabsf(x - roundf(x)) < 0.05f) snprintf(buf, (size_t)cap, "%d", (int)lroundf(x));
    else snprintf(buf, (size_t)cap, "%.*f", decimals, (double)x);
    for (char *p = buf; *p; p++) {
        if (*p == '.') *p = ','; /* Dezimalkomma */
    }
}

hk_key_t hk_ui_energy_key(int dev)
{
    static const hk_key_t ORDER[] = {HK_K_PV, HK_K_LOAD, HK_K_GRID, HK_K_BATTERY_POWER, HK_K_ENERGY_TOTAL};
    for (size_t i = 0; i < sizeof ORDER / sizeof ORDER[0]; i++) {
        if (hk_device_prop(&hk.m->devices[dev], ORDER[i])) return ORDER[i];
    }
    return HK_K_PV;
}

bool hk_key_is_meter(hk_key_t k) { return k == HK_K_ENERGY_TOTAL || k == HK_K_GAS_TOTAL || k == HK_K_WATER_TOTAL; }

void hk_fmt_meter(char *buf, int cap, float x)
{
    /* ab 1000 ohne Nachkommastelle, ab 10000 mit schmaler Lücke je drei Stellen: 12 345 */
    if (fabsf(x) < 1000) {
        hk_fmt_num(buf, cap, x, 1);
        return;
    }
    char d[16];
    snprintf(d, sizeof d, "%.0f", (double)x);
    const int len = (int)strlen(d), neg = d[0] == '-';
    int o = 0;
    for (int i = 0; i < len && o < cap - 1; i++) {
        if (len - neg > 4 && i > neg && (len - i) % 3 == 0) buf[o++] = ' ';
        if (o < cap - 1) buf[o++] = d[i];
    }
    buf[o] = 0;
}

/* Zählerstand mit Einheit; ohne Wert bleibt buf leer */
static void meter_text(int dev, hk_key_t k, char *buf, int cap)
{
    const float x = num(dev, k, NAN);
    const hk_prop_t *p = hk_device_prop(&hk.m->devices[dev], k);
    if (isnan(x) || !p) return;
    char n[16];
    hk_fmt_meter(n, sizeof n, x);
    snprintf(buf, (size_t)cap, "%s %s", n, p->unit);
}

void hk_ui_dev_state(int dev, char *buf, int cap)
{
    const hk_device_t *d = &hk.m->devices[dev];
    char n[16];
    buf[0] = 0;
    switch (d->type) {
    case HK_T_LIGHT: {
        int on = boolv(dev, HK_K_ON);
        float b = num(dev, HK_K_BRIGHTNESS, -1);
        if (on == 0 || b == 0) snprintf(buf, (size_t)cap, "%s", TR("Aus"));
        else if (b > 0) hk_fmt_num(n, sizeof n, b, 0), snprintf(buf, (size_t)cap, "%s %%", n);
        else if (on == 1) snprintf(buf, (size_t)cap, "%s", TR("An"));
        break;
    }
    case HK_T_SWITCH: {
        int on = boolv(dev, HK_K_ON);
        if (on >= 0) snprintf(buf, (size_t)cap, "%s", on ? TR("An") : TR("Aus"));
        break;
    }
    case HK_T_BLIND: {
        const hk_value_t *mv = hk_ui_val(dev, HK_K_MOVING);
        float p = num(dev, HK_K_POSITION, -1);
        int tr = hk_ui_travel(dev, HK_K_POSITION, NULL, NULL); /* gestellt, noch unterwegs (ohne moving) */
        if ((mv->kind == HK_V_STR && !strcmp(mv->str, "up")) || tr > 0) snprintf(buf, (size_t)cap, "%s", TR("Fährt auf"));
        else if ((mv->kind == HK_V_STR && !strcmp(mv->str, "down")) || tr < 0)
            snprintf(buf, (size_t)cap, "%s", TR("Fährt zu"));
        else if (p == 0) snprintf(buf, (size_t)cap, "%s", TR("Geschlossen"));
        else if (p >= 100) snprintf(buf, (size_t)cap, "%s", TR("Offen"));
        else if (p > 0) hk_fmt_num(n, sizeof n, p, 0), snprintf(buf, (size_t)cap, "%s %%", n);
        break;
    }
    case HK_T_THERMOSTAT: {
        float a = num(dev, HK_K_ACTUAL, NAN), s = num(dev, HK_K_SETPOINT, NAN);
        if (!isnan(a)) hk_fmt_num(n, sizeof n, a, 1), snprintf(buf, (size_t)cap, "%s °C", n);
        else if (!isnan(s)) hk_fmt_num(n, sizeof n, s, 1), snprintf(buf, (size_t)cap, "→ %s °C", n);
        break;
    }
    case HK_T_SCENE: snprintf(buf, (size_t)cap, "%s", TR("Szene")); break;
    case HK_T_SENSOR: {
        int c = boolv(dev, HK_K_CONTACT);
        float t = num(dev, HK_K_TEMPERATURE, NAN), co2 = num(dev, HK_K_CO2, NAN);
        if (c >= 0) snprintf(buf, (size_t)cap, "%s", c ? TR("Offen") : TR("Geschlossen"));
        else if (!isnan(t)) hk_fmt_num(n, sizeof n, t, 1), snprintf(buf, (size_t)cap, "%s °C", n);
        else if (!isnan(co2)) snprintf(buf, (size_t)cap, "%d ppm", (int)co2);
        else if (boolv(dev, HK_K_MOTION) >= 0) snprintf(buf, (size_t)cap, "%s", boolv(dev, HK_K_MOTION) ? TR("Bewegung") : TR("Ruhig"));
        break;
    }
    case HK_T_ENERGY: {
        float w = num(dev, hk_ui_energy_key(dev), NAN);
        if (hk_ui_energy_key(dev) == HK_K_ENERGY_TOTAL) meter_text(dev, HK_K_ENERGY_TOTAL, buf, cap);
        else if (!isnan(w)) hk_fmt_num(n, sizeof n, fabsf(w) >= 1000 ? w / 1000 : w, fabsf(w) >= 1000 ? 1 : 0),
            snprintf(buf, (size_t)cap, "%s %s", n, fabsf(w) >= 1000 ? "kW" : "W");
        break;
    }
    case HK_T_GAS: meter_text(dev, HK_K_GAS_TOTAL, buf, cap); break;
    case HK_T_WATER: meter_text(dev, HK_K_WATER_TOTAL, buf, cap); break;
    default: break;
    }
    if (!buf[0]) snprintf(buf, (size_t)cap, "–");
}

lv_color_t hk_type_color(hk_type_t t)
{
    switch (t) {
    case HK_T_LIGHT: return lv_color_hex(0xFFB347);      /* warmes Bernstein */
    case HK_T_SWITCH: return lv_color_hex(0x4FD1C5);     /* Türkis */
    case HK_T_BLIND: return lv_color_hex(0x7AA2FF);      /* Himmelblau */
    case HK_T_THERMOSTAT: return lv_color_hex(0xFF7043); /* Glut */
    case HK_T_SCENE: return lv_color_hex(0xB388FF);      /* Violett */
    case HK_T_SENSOR: return lv_color_hex(0x66D19E);     /* Salbei */
    case HK_T_ENERGY: return lv_color_hex(0xFFD54F);     /* Sonne */
    case HK_T_GAS: return lv_color_hex(0xF48FB1);        /* Rosé */
    case HK_T_WATER: return lv_color_hex(0x4FC3F7);      /* Wasserblau */
    default: return lv_color_hex(0x9FA8B8);
    }
}

/* ------------------------------------------------------------------ Modul */

static void mod_init(void)
{
    if (!hk.m) hk.m = calloc(1, sizeof *hk.m);
    hk_glass_init();
    if (hk.demo) rebuild_pages();
}

static void mod_create(lv_obj_t *parent) { hk_nav_create(parent); }

static void mod_poll(uint32_t now, float dt)
{
    (void)now, (void)dt;
    store_key();
    if (hk.demo) return;
    hk_status_t prev = hk.st;
    if (hk_task_status(&hk.st, hk.st.seq)) {
        hk.dirty = true;
        if (hk.st.show_seq != prev.show_seq && hk.m) { /* Server bittet um einen Raum */
            for (int i = 0; i < hk.npages; i++) {
                if (hk.page_room[i] >= 0 && !strcmp(hk.m->rooms[hk.page_room[i]].id, hk.st.show_room)) {
                    hk.page = i;
                    snprintf(hk.page_id, sizeof hk.page_id, "%s", hk.st.show_room);
                    hk_nav_layout_changed();
                }
            }
            if (hk.st.show_wake) ui_wake();
        }
        if (hk.st.unsent_seq != prev.unsent_seq && prev.seq) {
            hk_model_drop_own(hk.m); /* Anzeige springt auf den letzten Serverwert zurück */
            ui_toast_unsent();
        }
        if (hk.st.refused_seq != prev.refused_seq && prev.seq) {
            ui_toast(!strcmp(hk.st.refused, "readonly") ? TR("Nur lesen") : TR("Befehl abgelehnt"));
        }
    }
    uint32_t layout_before = prev.layout_seq;
    if (hk.m && hk_task_model(hk.m, &hk.mseq)) {
        hk.dirty = true;
        if (hk.st.layout_seq != layout_before || hk.npages == 0) {
            rebuild_pages();
            hk_nav_layout_changed();
        }
    }
}

/* Demo: Geräte mit Laufzeit melden wie echte jede Sekunde einen Zwischenstand */
static void demo_travel(uint32_t t)
{
    static uint32_t last;
    if ((int32_t)(t - last) < 1000) return;
    last = t;
    for (int i = 0; i < hk.m->ndevices; i++) {
        hk_device_t *d = &hk.m->devices[i];
        for (int k = 0; k < d->nprops; k++) {
            hk_prop_t *p = &d->props[k];
            if (!hk_prop_travelling(p, t)) continue;
            float range = (p->has_max ? p->max : 100) - (p->has_min ? p->min : 0);
            float step = range * 1000.0f / (float)p->travel_ms, diff = p->own.num - p->srv.num;
            p->srv.num = fabsf(diff) <= step ? p->own.num : p->srv.num + (diff > 0 ? step : -step);
            hk.dirty = true;
        }
    }
}

/* Akku und WLAN-Signal an den Server melden (Objekte knobs.<id>.battery, rssi …): nach jeder neuen
 * Verbindung und bei spürbarer Änderung (Akku 5 %, Signal 5 dB), höchstens alle INFO_MS */
#define INFO_MS 10000
static void send_info(uint32_t now)
{
    static uint32_t last_t;
    static int last_bat = -100, last_chg = -1, last_rssi = 0;
    static bool was_ready;
    bool ready = hk.st.state == HK_LINK_READY;
    if (!ready || hk.demo) {
        was_ready = false;
        return;
    }
    bool fresh = !was_ready;
    was_ready = true;
    if (!fresh && lv_tick_diff(now, last_t) < INFO_MS) return;
    last_t = now;
    ui_battery_t b;
    int bat = -1, chg = -1;
    if (ui_battery_last(&b) && b.present) bat = ui_battery_percent(&b), chg = b.charging ? 1 : 0;
    sk_net_status_t ns;
    sk_net_status(&ns);
    int rssi = ns.rssi;
    sk_wipe(&ns, sizeof ns);
    bool changed = abs(bat - last_bat) >= 5 || chg != last_chg || abs(rssi - last_rssi) >= 5 ||
                   ((bat == 100 || bat == 0) && bat != last_bat);
    if (!fresh && !changed) return;
    if (hk_task_info(bat, chg, rssi)) last_bat = bat, last_chg = chg, last_rssi = rssi;
}

static void mod_tick(uint32_t now, float dt, bool awake)
{
    send_info(now);
    if (!awake) return;
    if (hk.demo) demo_travel(hk_ui_now());
    /* abgelaufene Haltezeiten: wieder Serverwerte zeigen */
    uint32_t t = hk_ui_now();
    if (hk.st.waiting) hk_model_keep_own(hk.m, t); /* Befehle warten noch auf die Verbindung */
    for (int i = 0; i < hk.m->ndevices; i++) {
        hk_device_t *d = &hk.m->devices[i];
        for (int k = 0; k < d->nprops; k++) {
            if (hk_prop_expire(&d->props[k], t)) hk.dirty = true;
        }
    }
    hk_nav_tick(now, dt);
}

static void mod_sleep(void)
{
    if (!hk.demo) hk_task_set_active(false); /* Funk aus: Verbindung schließen */
}

static void mod_wake(void)
{
    hk_scr_link_wake();
    if (!hk.demo) hk_task_set_active(true);
}

static bool mod_online(void) { return hk.demo || hk.st.state == HK_LINK_READY; }

/* Suche nach dem Adapter, Verbinden, Koppeln: nicht dimmen, solange man darauf wartet */
static bool mod_keep_on(void) { return !hk.demo && hk_scr_link_waiting(); }

static bool mod_accent_hint(lv_color_t *out)
{
    hk_type_t t = hk_glass_tint_type();
    if (t == HK_TINT_SETTINGS) {
        *out = lv_color_hex(0x9C8CF2); /* Einstellungen: Violett wie ihr Hintergrund */
        return true;
    }
    if (t == HK_T_UNKNOWN) return false;
    *out = hk_type_color(t);
    return true;
}

static void mod_accent_changed(lv_color_t c)
{
    (void)c;
    hk.dirty = true;
}

static void mod_show(bool on)
{
    hk_glass_use(on);
    if (on) hk_nav_start(); /* aus der App-Auswahl geöffnet (KnobOS) */
    hk_nav_show(on);
}

/* Symbol für die App-Auswahl: ein warmes Licht-Symbol auf dem gemeinsamen Grund */
static void mod_icon(lv_obj_t *parent, int32_t size)
{
    lv_obj_t *base = ui_apps_icon_base(parent, size);
    lv_obj_t *ic = hk_icon_create(base, size * 56 / 100);
    hk_icon_set(ic, HK_T_LIGHT, ui_apps_icon_on_glass() ? UI_COL_WHITE : lv_color_hex(0xFFB347), true);
    lv_obj_center(ic);
}

/* Einstellungen der App (eigene Seite bzw. in der App „Einstellungen“ von KnobOS) */
static const char *server_text(int v)
{
    (void)v;
    if (hk.demo || hk.st.state == HK_LINK_READY) return TR("Verbunden");
    if (hk.st.state == HK_LINK_PAIRING) return TR("Koppeln");
    if (hk.st.searching || (!s_cfg.server[0] && !hk.st.found)) return TR("Sucht");
    return TR("Getrennt");
}

/* Zeile darunter: wo der Server ist */
static const char *server_hint(void)
{
    static char t[sizeof hk.st.host + sizeof hk.st.error + 8];
    if (hk.st.state == HK_LINK_READY && hk.st.label[0]) snprintf(t, sizeof t, "%s", hk.st.label); /* Instanz */
    else if (hk.st.host[0] && hk.st.error[0] && hk.st.state != HK_LINK_READY)
        snprintf(t, sizeof t, "%s · %s", hk.st.host, hk.st.error); /* Grund der Störung */
    else if (hk.st.host[0]) snprintf(t, sizeof t, "%s:%d", hk.st.host, hk.st.port);
    else if (s_cfg.server[0]) snprintf(t, sizeof t, "%s", s_cfg.server);
    else snprintf(t, sizeof t, "%s", TR("sucht selbst im Netz"));
    return t;
}

/* Name dieses Knobs im Adapter */
static const char *knob_text(int v)
{
    (void)v;
    return hk.st.name[0] ? hk.st.name : "–";
}

static const char *pair_hint(void) { return TR("Tippen zum Koppeln"); }

static void forget_key(void)
{
    s_cfg.key[0] = s_cfg.key_server[0] = 0;
    ui_settings_flush();
    if (!hk.demo) hk_task_forget_key();
    ui_toast(TR("Neu koppeln …"));
}

static const int FAV_V[] = {0, 1};
static const char *const FAV_L[] = {N_("Liste"), N_("Übersicht")};

static const ui_opt_t OPTS[] = {
    {.id = 400, .label = N_("Adapter"), .kind = OPT_INFO, .hint = server_hint, .text = server_text},
    {.id = 401, .label = N_("Neu koppeln"), .kind = OPT_ACTION, .tap = forget_key, .text = knob_text,
     .hint = pair_hint},
    {.id = 402, .label = N_("Favoriten"), .kind = OPT_CHOICE, .step = 1, .values = FAV_V, .labels = FAV_L,
     .n_values = 2, .val = &hk.fav_grid},
};

const ui_opt_t *hk_app_opts(int *n)
{
    *n = (int)(sizeof OPTS / sizeof OPTS[0]);
    return OPTS;
}

static const ui_opt_t *mod_settings(int *n) { return hk_app_opts(n); }

static const ui_start_t START = {.a = "Home", .b = "Knob", .a_bold = true, .color = 0xFFB347};

static const ui_module_t MODULE = {
    .name = "HomeKnob",
    .register_settings = register_settings,
    .init = mod_init,
    .create = mod_create,
    .poll = mod_poll,
    .tick = mod_tick,
    .detent = hk_nav_detent,
    .key = hk_nav_key,
    .tap = hk_nav_tap,
    .long_press = hk_nav_long_press,
    .sleep = mod_sleep,
    .wake = mod_wake,
    .home = hk_nav_home,
    .at_home = hk_nav_at_home,
    .online = mod_online,
    .keep_on = mod_keep_on,
    .accent_hint = mod_accent_hint,
    .accent_changed = mod_accent_changed,
    .show = mod_show,
    .icon = mod_icon,
    .warm = hk_nav_warm,
    .start = &START,
    .color = 0xFFB347,
    .settings = mod_settings,
};

const ui_module_t *hk_module(void) { return &MODULE; }

/* ------------------------------------------------------------------ Demo */

void hk_app_demo(const char *layout_json, const char *snap_json)
{
    if (!hk.m) hk.m = calloc(1, sizeof *hk.m);
    hk.demo = true;
    hk_json_t *d = hk_json_parse(layout_json, strlen(layout_json));
    if (d) hk_model_apply_layout(hk.m, hk_json_root(d));
    hk_json_free(d);
    d = snap_json ? hk_json_parse(snap_json, strlen(snap_json)) : NULL;
    if (d) hk_model_apply_values(hk.m, hk_jget(hk_json_root(d), "vals"), true, hk_ui_now());
    hk_json_free(d);
    hk.st.state = HK_LINK_READY;
    hk.st.write = true;
    hk.st.configured = true;
}

void hk_ui_remember_page(void)
{
    if (hk.page < 0 || hk.page >= hk.npages) return;
    const char *id = hk.page_room[hk.page] == HK_PAGE_FAV ? "fav" : hk.m->rooms[hk.page_room[hk.page]].id;
    snprintf(hk.page_id, sizeof hk.page_id, "%s", id);
    /* dem Server sagen, was zu sehen ist: er schickt dann die Werte dieser Geräte */
    static char watched[HK_ID_LEN + 1] = "\x01";
    if (!hk.demo && strcmp(watched, id)) {
        bool fav = hk.page_room[hk.page] == HK_PAGE_FAV;
        if (hk_task_watch(fav ? NULL : id, fav)) snprintf(watched, sizeof watched, "%s", id);
    }
}
