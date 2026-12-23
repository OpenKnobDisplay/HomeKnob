/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_model.c – Räume, Geräte und Werte aus den Nachrichten des Servers (siehe hk_model.h).
 */
#include "hk_model.h"

#include <math.h>
#include <string.h>

static const char *const TYPES[] = {"light", "switch", "blind", "thermostat", "scene", "sensor", "energy",
                                    "gas",   "water"};
static const char *const KEYS[HK_K_COUNT] = {
    "on",  "brightness", "ct",        "position", "stop",   "tilt",          "moving",      "setpoint",
    "actual", "mode",    "humidity",  "trigger",  "temperature", "contact",  "motion",      "co2",
    "voc", "air_quality", "battery_low", "pv",    "load",   "grid",          "battery_power", "battery",
    "energy_total", "gas_total", "water_total",
};

hk_type_t hk_type_from_str(const char *s)
{
    for (int i = 0; s && i < (int)(sizeof TYPES / sizeof TYPES[0]); i++) {
        if (strcmp(s, TYPES[i]) == 0) return (hk_type_t)i;
    }
    return HK_T_UNKNOWN;
}

const char *hk_type_str(hk_type_t t) { return t < HK_T_UNKNOWN ? TYPES[t] : "unknown"; }

hk_key_t hk_key_from_str(const char *s)
{
    for (int i = 0; s && i < HK_K_COUNT; i++) {
        if (strcmp(s, KEYS[i]) == 0) return (hk_key_t)i;
    }
    return HK_K_NONE;
}

const char *hk_key_str(hk_key_t k) { return k >= 0 && k < HK_K_COUNT ? KEYS[k] : ""; }

/* UTF-8 sicher kopieren: kürzt nur an Zeichengrenzen */
static void copy_utf8(char *dst, size_t cap, const char *src)
{
    if (!cap) return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) {
        n = cap - 1;
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--; /* nicht mitten im Zeichen */
    }
    if (n) memcpy(dst, src, n);
    dst[n] = 0;
}

void hk_model_clear(hk_model_t *m) { memset(m, 0, sizeof *m); }

int hk_model_find_room(const hk_model_t *m, const char *id)
{
    for (int i = 0; id && i < m->nrooms; i++) {
        if (strcmp(m->rooms[i].id, id) == 0) return i;
    }
    return -1;
}

int hk_model_find_device(const hk_model_t *m, const char *id)
{
    for (int i = 0; id && i < m->ndevices; i++) {
        if (strcmp(m->devices[i].id, id) == 0) return i;
    }
    return -1;
}

hk_prop_t *hk_device_prop(hk_device_t *d, hk_key_t key)
{
    for (int i = 0; i < d->nprops; i++) {
        if (d->props[i].key == key) return &d->props[i];
    }
    return NULL;
}

const hk_prop_t *hk_device_prop_c(const hk_device_t *d, hk_key_t key)
{
    return hk_device_prop((hk_device_t *)d, key);
}

static void read_prop(hk_prop_t *p, hk_key_t key, const hk_jval_t *spec)
{
    memset(p, 0, sizeof *p);
    p->key = key;
    p->w = hk_jget_bool(spec, "w", false);
    const hk_jval_t *v;
    if ((v = hk_jget(spec, "min")) && v->type == HK_JNUM) p->has_min = true, p->min = (float)v->num;
    if ((v = hk_jget(spec, "max")) && v->type == HK_JNUM) p->has_max = true, p->max = (float)v->num;
    double step = hk_jget_num(spec, "step", 0);
    p->step = step > 0 ? (float)step : 0;
    copy_utf8(p->unit, sizeof p->unit, hk_jget_str(spec, "unit", ""));
    /* Laufzeit in Sekunden (optional); ohne Angabe Vorgaben für Rollladen und Dimmer */
    double travel = hk_jget_num(spec, "travel", -1);
    if (travel >= 0) p->travel_ms = (uint32_t)(travel * 1000);
    else if (key == HK_K_POSITION) p->travel_ms = HK_TRAVEL_BLIND_MS;
    else if (key == HK_K_BRIGHTNESS) p->travel_ms = HK_TRAVEL_DIM_MS;
    const hk_jval_t *vals = hk_jget(spec, "values");
    if (vals && vals->type == HK_JARR) {
        for (const hk_jval_t *c = vals->child; c && p->nvalues < HK_MAX_VALUES; c = c->next) {
            if (c->type == HK_JSTR) copy_utf8(p->values[p->nvalues++], sizeof p->values[0], c->str);
        }
    }
}

bool hk_model_apply_layout(hk_model_t *m, const hk_jval_t *msg)
{
    const char *rev = hk_jget_str(msg, "rev", NULL);
    const hk_jval_t *rooms = hk_jget(msg, "rooms");
    const hk_jval_t *devices = hk_jget(msg, "devices");
    if (!rev || !rooms || rooms->type != HK_JARR || !devices || devices->type != HK_JARR) return false;
    int part = (int)hk_jget_num(msg, "part", 1);
    int parts = (int)hk_jget_num(msg, "parts", 1);
    if (parts < 1 || part < 1 || part > parts || parts > 32) return false;
    /* Teil 1 (oder ein neues Layout) beginnt von vorn */
    if (part == 1 || strcmp(m->rev, rev) != 0) {
        hk_model_clear(m);
        copy_utf8(m->rev, sizeof m->rev, rev);
        m->parts = (uint8_t)parts;
    }
    for (const hk_jval_t *r = rooms->child; r && m->nrooms < HK_MAX_ROOMS; r = r->next) {
        const char *id = hk_jget_str(r, "id", NULL);
        if (!id || hk_model_find_room(m, id) >= 0) continue;
        hk_room_t *room = &m->rooms[m->nrooms++];
        copy_utf8(room->id, sizeof room->id, id);
        copy_utf8(room->name, sizeof room->name, hk_jget_str(r, "name", id));
        copy_utf8(room->icon, sizeof room->icon, hk_jget_str(r, "icon", ""));
    }
    for (const hk_jval_t *d = devices->child; d && m->ndevices < HK_MAX_DEVICES; d = d->next) {
        const char *id = hk_jget_str(d, "id", NULL);
        hk_type_t type = hk_type_from_str(hk_jget_str(d, "type", ""));
        const hk_jval_t *props = hk_jget(d, "props");
        if (!id || type == HK_T_UNKNOWN || !props || props->type != HK_JOBJ) continue; /* neuer Typ: auslassen */
        if (hk_model_find_device(m, id) >= 0) continue;
        hk_device_t *dev = &m->devices[m->ndevices];
        memset(dev, 0, sizeof *dev);
        copy_utf8(dev->id, sizeof dev->id, id);
        copy_utf8(dev->name, sizeof dev->name, hk_jget_str(d, "name", id));
        dev->type = type;
        dev->room = (int8_t)hk_model_find_room(m, hk_jget_str(d, "room", NULL));
        for (const hk_jval_t *p = props->child; p && dev->nprops < HK_MAX_PROPS; p = p->next) {
            hk_key_t key = hk_key_from_str(p->key);
            if (key == HK_K_NONE) continue; /* unbekannte Eigenschaft: auslassen */
            read_prop(&dev->props[dev->nprops++], key, p);
        }
        if (dev->nprops) m->ndevices++;
    }
    const hk_jval_t *fav = hk_jget(msg, "favorites");
    if (fav && fav->type == HK_JARR) {
        m->nfav = 0;
        for (const hk_jval_t *f = fav->child; f && m->nfav < HK_MAX_DEVICES; f = f->next) {
            int i = hk_model_find_device(m, hk_jstr(f, NULL));
            if (i >= 0) m->fav[m->nfav++] = (uint16_t)i;
        }
    }
    m->parts_seen++;
    m->complete = m->parts_seen >= m->parts;
    return true;
}

static bool read_value(const hk_jval_t *j, hk_value_t *out)
{
    memset(out, 0, sizeof *out);
    switch (j->type) {
    case HK_JNULL: out->kind = HK_V_NULL; return true;
    case HK_JBOOL: out->kind = HK_V_BOOL, out->b = j->b; return true;
    case HK_JNUM: out->kind = HK_V_NUM, out->num = (float)j->num; return true;
    case HK_JSTR: out->kind = HK_V_STR, copy_utf8(out->str, sizeof out->str, j->str); return true;
    default: return false;
    }
}

static bool same_value(const hk_value_t *a, const hk_value_t *b)
{
    if (a->kind != b->kind || a->ack != b->ack) return false;
    switch (a->kind) {
    case HK_V_BOOL: return a->b == b->b;
    case HK_V_NUM: return a->num == b->num;
    case HK_V_STR: return strcmp(a->str, b->str) == 0;
    default: return true;
    }
}

static bool held(const hk_prop_t *p, uint32_t now)
{
    return p->hold_until && (int32_t)(p->hold_until - now) > 0 &&
           (!p->settle_until || (int32_t)(p->settle_until - now) > 0);
}

/* Ab hier gilt ein Ziel als erreicht: eine Schrittweite, mindestens 2 % des Bereichs */
static float tolerance(const hk_prop_t *p)
{
    float range = (p->has_max ? p->max : 100) - (p->has_min ? p->min : 0);
    float t = range * 0.02f;
    return p->step > t ? p->step : t;
}

/* Neuer Serverwert einer Eigenschaft mit Laufzeit: angekommen? Dann gilt bald wieder der Serverwert, aber erst,
 * wenn das Gerät dort bleibt. Entfernt es sich wieder, war es nur ein Zwischenstand oder eine verspätete Meldung. */
static void travel_check(hk_prop_t *p, uint32_t now)
{
    if (!p->hold_until || !p->travel_ms || p->own.kind != HK_V_NUM || p->srv.kind != HK_V_NUM) return;
    if (!held(p, now)) return; /* abgelaufen, hk_prop_expire räumt auf */
    float off = fabsf(p->srv.num - p->own.num);
    if (off > tolerance(p)) {
        p->settle_until = 0;
        return;
    }
    p->settle_until = now + (off < 0.5f && p->srv.ack ? HK_SETTLE_MS : HK_SETTLE_NEAR_MS);
    if (!p->settle_until) p->settle_until = 1;
}

int hk_model_apply_values(hk_model_t *m, const hk_jval_t *vals, bool ack, uint32_t now)
{
    if (!vals || vals->type != HK_JOBJ) return 0;
    int changed = 0;
    for (const hk_jval_t *d = vals->child; d; d = d->next) {
        int i = hk_model_find_device(m, d->key);
        if (i < 0 || d->type != HK_JOBJ) continue;
        hk_device_t *dev = &m->devices[i];
        for (const hk_jval_t *v = d->child; v; v = v->next) {
            hk_prop_t *p = hk_device_prop(dev, hk_key_from_str(v->key));
            hk_value_t nv;
            if (!p || !read_value(v, &nv)) continue;
            nv.ack = ack;
            if (same_value(&p->srv, &nv)) continue;
            p->srv = nv;
            changed++; /* auch während der Haltezeit: das veröffentlichte Modell braucht den Serverwert */
            travel_check(p, now);
            if (p->key == HK_K_MOVING && nv.kind == HK_V_STR) { /* Rollladen fährt bzw. steht */
                hk_prop_t *pos = hk_device_prop(dev, HK_K_POSITION);
                if (pos && strcmp(nv.str, "stop") != 0) pos->moved = true;
                else if (pos && pos->moved) pos->hold_until = 0, pos->moved = false; /* angehalten: Ist gilt */
            }
        }
    }
    return changed;
}

void hk_model_forget_values(hk_model_t *m)
{
    for (int i = 0; i < m->ndevices; i++) {
        for (int k = 0; k < m->devices[i].nprops; k++) {
            hk_prop_t *p = &m->devices[i].props[k];
            memset(&p->srv, 0, sizeof p->srv);
            p->hold_until = 0;
        }
    }
}

void hk_model_take(hk_model_t *dst, const hk_model_t *src, uint32_t now)
{
    if (!dst->complete || !src->complete || strcmp(dst->rev, src->rev) != 0 || dst->ndevices != src->ndevices) {
        memcpy(dst, src, sizeof *dst); /* anderes Layout: nichts zu retten */
        return;
    }
    /* gleiches Layout: nur die Werte können sich unterscheiden */
    for (int i = 0; i < dst->ndevices; i++) {
        for (int k = 0; k < dst->devices[i].nprops; k++) {
            hk_prop_t *d = &dst->devices[i].props[k];
            const hk_prop_t *s = &src->devices[i].props[k];
            if (held(d, now) && (int32_t)(d->set_at - s->set_at) > 0) { /* Befehl noch in der Warteschlange */
                d->srv = s->srv;
                continue;
            }
            *d = *s;
        }
    }
}

const hk_value_t *hk_prop_value(const hk_prop_t *p, uint32_t now) { return held(p, now) ? &p->own : &p->srv; }

bool hk_prop_expire(hk_prop_t *p, uint32_t now)
{
    if (!p->hold_until || held(p, now)) return false;
    p->hold_until = 0;
    return !same_value(&p->own, &p->srv);
}

float hk_prop_clamp(const hk_prop_t *p, float x)
{
    if (p->step > 0) {
        float base = p->has_min ? p->min : 0;
        x = base + roundf((x - base) / p->step) * p->step;
    }
    if (p->has_min && x < p->min) x = p->min;
    if (p->has_max && x > p->max) x = p->max;
    return x;
}

/* Haltezeit des eigenen Werts ab now */
static void start_hold(hk_prop_t *p, uint32_t now)
{
    uint32_t hold = HK_HOLD_MS;
    if (p->travel_ms && p->own.kind == HK_V_NUM && p->travel_ms + HK_TRAVEL_RESERVE_MS > hold)
        hold = p->travel_ms + HK_TRAVEL_RESERVE_MS;
    p->hold_until = now + hold;
    if (!p->hold_until) p->hold_until = 1; /* 0 heißt „nicht gehalten“ */
}

bool hk_prop_set_own(hk_prop_t *p, const hk_value_t *v, uint32_t now)
{
    if (!p->w) return false;
    hk_value_t nv = *v;
    nv.ack = true;
    if (nv.kind == HK_V_NUM) {
        if ((p->has_min && nv.num < p->min) || (p->has_max && nv.num > p->max)) return false;
    } else if (nv.kind == HK_V_STR && p->nvalues) {
        bool ok = false;
        for (int i = 0; i < p->nvalues; i++) ok |= strcmp(p->values[i], nv.str) == 0;
        if (!ok) return false;
    } else if (nv.kind != HK_V_BOOL && nv.kind != HK_V_STR) {
        return false;
    }
    p->own = nv;
    p->moved = false;
    p->settle_until = 0;
    p->set_at = now;
    start_hold(p, now);
    return true;
}

void hk_prop_drop_own(hk_prop_t *p) { p->hold_until = 0; }

void hk_model_keep_own(hk_model_t *m, uint32_t now)
{
    for (int i = 0; i < m->ndevices; i++) {
        for (int k = 0; k < m->devices[i].nprops; k++) {
            hk_prop_t *p = &m->devices[i].props[k];
            if (held(p, now)) start_hold(p, now);
        }
    }
}

void hk_model_drop_own(hk_model_t *m)
{
    for (int i = 0; i < m->ndevices; i++) {
        for (int k = 0; k < m->devices[i].nprops; k++) hk_prop_drop_own(&m->devices[i].props[k]);
    }
}

bool hk_prop_travelling(const hk_prop_t *p, uint32_t now)
{
    return p->travel_ms && held(p, now) && p->own.kind == HK_V_NUM && p->srv.kind == HK_V_NUM &&
           fabsf(p->srv.num - p->own.num) > tolerance(p);
}

hk_value_t hk_val_bool(bool b) { return (hk_value_t){.kind = HK_V_BOOL, .b = b, .ack = true}; }
hk_value_t hk_val_num(float x) { return (hk_value_t){.kind = HK_V_NUM, .num = x, .ack = true}; }

hk_value_t hk_val_str(const char *s)
{
    hk_value_t v = {.kind = HK_V_STR, .ack = true};
    copy_utf8(v.str, sizeof v.str, s);
    return v;
}
