/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_link.c – Protokollablauf auf der Knob-Seite (siehe hk_link.h).
 */
#include "hk_link.h"

#include <string.h>

#include "hk_json.h"

static void copy(char *dst, size_t cap, const char *src)
{
    if (!cap) return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, src, n);
    dst[n] = 0;
}

static bool send_w(hk_link_t *l, hk_jw_t *w)
{
    if (!hk_jw_ok(w) || !l->io.send) return false;
    return l->io.send(l->io.ctx, w->buf, w->len);
}

const char *hk_link_state_str(hk_link_state_t s)
{
    static const char *const N[] = {"off", "hello", "pairing", "ready", "rejected", "version"};
    return (unsigned)s < sizeof N / sizeof N[0] ? N[s] : "?";
}

void hk_link_init(hk_link_t *l, hk_model_t *model, const hk_link_io_t *io, const char *knob_id, const char *fw,
                  const char *lang, const char *key, const char *server)
{
    memset(l, 0, sizeof *l);
    l->model = model;
    if (io) l->io = *io;
    copy(l->knob, sizeof l->knob, knob_id);
    copy(l->fw, sizeof l->fw, fw);
    copy(l->lang, sizeof l->lang, lang);
    copy(l->key, sizeof l->key, key);
    copy(l->server, sizeof l->server, server);
    l->watch_fav = true;
    l->next_n = 1;
}

void hk_link_open(hk_link_t *l, uint32_t now)
{
    char buf[256];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, "hello");
    hk_jw_key(&w, "v"), hk_jw_int(&w, HK_PROTOCOL_VERSION);
    hk_jw_key(&w, "knob"), hk_jw_str(&w, l->knob);
    if (l->fw[0]) hk_jw_key(&w, "fw"), hk_jw_str(&w, l->fw);
    if (l->key[0]) hk_jw_key(&w, "key"), hk_jw_str(&w, l->key);
    if (l->model->complete && l->model->rev[0]) hk_jw_key(&w, "rev"), hk_jw_str(&w, l->model->rev);
    if (l->lang[0]) hk_jw_key(&w, "lang"), hk_jw_str(&w, l->lang);
    hk_jw_end_obj(&w);
    l->state = HK_LINK_HELLO;
    l->synced = false;
    l->last_rx = l->last_ping = now;
    l->ping_out = false;
    memset(l->slots, 0, sizeof l->slots);
    send_w(l, &w);
}

void hk_link_closed(hk_link_t *l)
{
    if (l->state != HK_LINK_REJECTED && l->state != HK_LINK_VERSION) l->state = HK_LINK_OFF;
    l->code[0] = 0;
    /* eigene Werte bleiben bis zum Ablauf ihrer Haltezeit; zurückgehaltene set verfallen */
    memset(l->slots, 0, sizeof l->slots);
}

static void send_watch(hk_link_t *l)
{
    if (l->state != HK_LINK_READY) return;
    char buf[128];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, "watch");
    hk_jw_key(&w, "room");
    if (l->watch_room[0]) hk_jw_str(&w, l->watch_room);
    else hk_jw_null(&w);
    hk_jw_key(&w, "favorites"), hk_jw_bool(&w, l->watch_fav);
    hk_jw_end_obj(&w);
    send_w(l, &w);
}

void hk_link_watch(hk_link_t *l, const char *room_id, bool favorites)
{
    copy(l->watch_room, sizeof l->watch_room, room_id);
    l->watch_fav = favorites;
    send_watch(l);
}

static void ready(hk_link_t *l, const hk_jval_t *msg)
{
    l->state = HK_LINK_READY;
    l->code[0] = 0;
    copy(l->name, sizeof l->name, hk_jget_str(msg, "name", l->name));
    l->write = hk_jget_bool(msg, "write", true);
    /* Der Server schickt ein neues Layout vor der Antwort auf watch: Reihenfolge bleibt richtig */
    send_watch(l);
}

static hk_link_slot_t *slot_for(hk_link_t *l, int dev, hk_key_t key, bool create, uint32_t now)
{
    hk_link_slot_t *free_s = NULL, *oldest = &l->slots[0];
    for (int i = 0; i < (int)(sizeof l->slots / sizeof l->slots[0]); i++) {
        hk_link_slot_t *s = &l->slots[i];
        if (s->n && s->dev == dev && s->key == key) return s;
        if (!s->n && !free_s) free_s = s;
        if (s->n && !s->waiting && (int32_t)(s->sent - oldest->sent) < 0) oldest = s;
    }
    if (!create) return NULL;
    hk_link_slot_t *s = free_s ? free_s : oldest;
    memset(s, 0, sizeof *s);
    s->dev = (int16_t)dev;
    s->key = (int8_t)key;
    s->sent = now - HK_SET_GAP_MS; /* sofort senden erlaubt */
    return s;
}

static void send_set(hk_link_t *l, hk_link_slot_t *s, uint32_t now)
{
    const hk_device_t *d = &l->model->devices[s->dev];
    char buf[160];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, "set");
    s->n = l->next_n++;
    if (l->next_n > 1000000000) l->next_n = 1;
    hk_jw_key(&w, "n"), hk_jw_int(&w, s->n);
    hk_jw_key(&w, "dev"), hk_jw_str(&w, d->id);
    hk_jw_key(&w, "key"), hk_jw_str(&w, hk_key_str((hk_key_t)s->key));
    hk_jw_key(&w, "val");
    switch (s->val.kind) {
    case HK_V_BOOL: hk_jw_bool(&w, s->val.b); break;
    case HK_V_NUM: hk_jw_num(&w, s->val.num); break;
    case HK_V_STR: hk_jw_str(&w, s->val.str); break;
    default: hk_jw_null(&w);
    }
    hk_jw_end_obj(&w);
    s->sent = now;
    s->waiting = false;
    send_w(l, &w);
}

bool hk_link_set(hk_link_t *l, int dev, hk_key_t key, hk_value_t val, uint32_t now)
{
    if (l->state != HK_LINK_READY || !l->write || dev < 0 || dev >= l->model->ndevices) return false;
    hk_prop_t *p = hk_device_prop(&l->model->devices[dev], key);
    if (!p) return false;
    if (val.kind == HK_V_NUM) val.num = hk_prop_clamp(p, val.num);
    /* Tasten wie stop/trigger: kein Wert zum Halten, nur senden */
    bool momentary = key == HK_K_STOP || key == HK_K_TRIGGER;
    if (momentary) {
        if (!p->w) return false;
        val = hk_val_bool(true);
    } else if (!hk_prop_set_own(p, &val, now)) {
        return false;
    }
    hk_link_slot_t *s = slot_for(l, dev, key, true, now);
    s->val = val;
    if (momentary || (int32_t)(now - s->sent) >= HK_SET_GAP_MS) {
        send_set(l, s, now);
    } else {
        s->waiting = true; /* hk_link_tick schickt den neuesten Wert */
    }
    return true;
}

void hk_link_info(hk_link_t *l, int battery, int charging, int rssi)
{
    if (l->state != HK_LINK_READY) return;
    char buf[128];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, "info");
    if (battery >= 0) hk_jw_key(&w, "battery"), hk_jw_int(&w, battery);
    if (charging >= 0) hk_jw_key(&w, "charging"), hk_jw_bool(&w, charging != 0);
    if (rssi < 0) hk_jw_key(&w, "rssi"), hk_jw_int(&w, rssi);
    if (l->fw[0]) hk_jw_key(&w, "fw"), hk_jw_str(&w, l->fw);
    hk_jw_end_obj(&w);
    send_w(l, &w);
}

void hk_link_event(hk_link_t *l, const char *name, const char *val)
{
    if (l->state != HK_LINK_READY || !name || !name[0]) return;
    char buf[128];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, "event");
    hk_jw_key(&w, "name"), hk_jw_str(&w, name);
    if (val) hk_jw_key(&w, "val"), hk_jw_str(&w, val);
    hk_jw_end_obj(&w);
    send_w(l, &w);
}

static void send_simple(hk_link_t *l, const char *t)
{
    char buf[24];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, t);
    hk_jw_end_obj(&w);
    send_w(l, &w);
}

static int on_welcome(hk_link_t *l, const hk_jval_t *msg)
{
    const char *status = hk_jget_str(msg, "status", "");
    int v = (int)hk_jget_num(msg, "v", 0);
    if (v < 1 || v > HK_PROTOCOL_VERSION) {
        l->state = HK_LINK_VERSION;
        return HK_EV_STATE | HK_EV_DROP;
    }
    const char *server = hk_jget_str(msg, "server", "");
    copy(l->label, sizeof l->label, hk_jget_str(msg, "label", ""));
    l->foreign = false;
    if (strcmp(status, "ok") == 0) {
        if (strcmp(l->server, server)) { /* Server hat eine neue Kennung: für die Suche merken */
            copy(l->server, sizeof l->server, server);
            if (l->io.save_key && l->key[0]) l->io.save_key(l->io.ctx, l->server, l->key);
        }
        ready(l, msg);
    } else if (strcmp(status, "pair") == 0 && l->key[0] && l->server[0] && strcmp(l->server, server)) {
        /* gekoppelt mit einem anderen Server (z. B. Testsystem im selben Netz): nicht von selbst neu koppeln.
         * Wer wirklich wechseln will, vergisst den Schlüssel in den Einstellungen („Neu koppeln“). */
        l->foreign = true;
        return HK_EV_STATE | HK_EV_DROP;
    } else if (strcmp(status, "pair") == 0) {
        l->state = HK_LINK_PAIRING;
        copy(l->code, sizeof l->code, hk_jget_str(msg, "code", ""));
        copy(l->server, sizeof l->server, server);
    } else if (strcmp(status, "rejected") == 0) {
        l->state = HK_LINK_REJECTED;
        return HK_EV_STATE | HK_EV_DROP;
    } else {
        return HK_EV_DROP;
    }
    return HK_EV_STATE;
}

static int on_res(hk_link_t *l, const hk_jval_t *msg)
{
    int n = (int)hk_jget_num(msg, "n", -1);
    if (hk_jget_bool(msg, "ok", false)) return 0;
    copy(l->refused_err, sizeof l->refused_err, hk_jget_str(msg, "err", "failed"));
    for (int i = 0; i < (int)(sizeof l->slots / sizeof l->slots[0]); i++) {
        hk_link_slot_t *s = &l->slots[i];
        if (s->n != n || s->waiting) continue; /* ein neuerer Wert ist unterwegs: der zählt */
        hk_prop_t *p = hk_device_prop(&l->model->devices[s->dev], (hk_key_t)s->key);
        if (p) hk_prop_drop_own(p);
        return HK_EV_REFUSED | HK_EV_VALUES;
    }
    return HK_EV_REFUSED;
}

int hk_link_receive(hk_link_t *l, const char *text, size_t len, uint32_t now)
{
    hk_json_t *doc = hk_json_parse(text, len);
    const hk_jval_t *msg = hk_json_root(doc);
    if (!msg || msg->type != HK_JOBJ) {
        hk_json_free(doc);
        return 0; /* kaputte Nachricht: übergehen */
    }
    l->last_rx = now;
    l->ping_out = false; /* jede Nachricht zeigt, dass der Server lebt */
    const char *t = hk_jget_str(msg, "t", "");
    int ev = 0;
    const bool in = l->state == HK_LINK_READY;
    if (strcmp(t, "welcome") == 0) {
        if (l->state == HK_LINK_HELLO) ev = on_welcome(l, msg);
    } else if (strcmp(t, "paired") == 0) {
        const char *key = hk_jget_str(msg, "key", "");
        if (l->state == HK_LINK_PAIRING && key[0]) {
            copy(l->key, sizeof l->key, key);
            if (l->io.save_key) l->io.save_key(l->io.ctx, l->server, l->key);
            ready(l, msg);
            ev = HK_EV_STATE;
        }
    } else if (strcmp(t, "layout") == 0) {
        if (in && hk_model_apply_layout(l->model, msg)) ev = HK_EV_LAYOUT | HK_EV_VALUES;
    } else if (strcmp(t, "snap") == 0) {
        if (in) {
            hk_model_forget_values(l->model);
            hk_model_apply_values(l->model, hk_jget(msg, "vals"), true, now);
            l->synced = true;
            ev = HK_EV_VALUES;
        }
    } else if (strcmp(t, "upd") == 0) {
        if (in && hk_model_apply_values(l->model, hk_jget(msg, "vals"), hk_jget_bool(msg, "ack", true), now))
            ev = HK_EV_VALUES;
    } else if (strcmp(t, "res") == 0) {
        if (in) ev = on_res(l, msg);
    } else if (strcmp(t, "show") == 0) {
        if (in) {
            copy(l->show_room, sizeof l->show_room, hk_jget_str(msg, "room", ""));
            copy(l->show_dev, sizeof l->show_dev, hk_jget_str(msg, "dev", ""));
            l->show_wake = hk_jget_bool(msg, "wake", false);
            ev = HK_EV_SHOW;
        }
    } else if (strcmp(t, "ping") == 0) {
        send_simple(l, "pong");
    } else if (strcmp(t, "err") == 0) {
        if (strcmp(hk_jget_str(msg, "err", ""), "version") == 0) {
            l->state = HK_LINK_VERSION;
            ev = HK_EV_STATE | HK_EV_DROP;
        }
    }
    /* pong und Unbekanntes: nichts weiter */
    hk_json_free(doc);
    return ev;
}

int hk_link_tick(hk_link_t *l, uint32_t now)
{
    int ev = 0;
    if (l->state == HK_LINK_HELLO || l->state == HK_LINK_PAIRING || l->state == HK_LINK_READY) {
        if (l->ping_out && (int32_t)(now - l->last_ping) >= HK_PONG_WAIT_MS) return HK_EV_DROP;
        if (!l->ping_out && (int32_t)(now - l->last_rx) >= HK_PING_MS && (int32_t)(now - l->last_ping) >= HK_PING_MS) {
            send_simple(l, "ping");
            l->ping_out = true;
            l->last_ping = now;
        }
    }
    if (l->state == HK_LINK_READY) {
        for (int i = 0; i < (int)(sizeof l->slots / sizeof l->slots[0]); i++) {
            hk_link_slot_t *s = &l->slots[i];
            if (s->waiting && (int32_t)(now - s->sent) >= HK_SET_GAP_MS) send_set(l, s, now);
        }
    }
    for (int i = 0; i < l->model->ndevices; i++) {
        hk_device_t *d = &l->model->devices[i];
        for (int k = 0; k < d->nprops; k++) {
            if (hk_prop_expire(&d->props[k], now)) ev |= HK_EV_VALUES;
        }
    }
    return ev;
}
