/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_task.c – Netz-Task (siehe hk_task.h).
 *
 * Schleife: verbinden → hello → Nachrichten empfangen, Befehle aus der Warteschlange senden, alle 30 ms
 * hk_link_tick → bei Abbruch schließen und nach einer Pause (1, 2, 5, 10, 30 s) neu verbinden.
 */
#include "hk_task.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hk_mdns.h"
#include "hk_ws.h"
#include "sk_netwait.h"

#include <errno.h>
#include <time.h>

#define QUEUE_LEN 32
#define RECV_WAIT_MS 30
#define CONNECT_TIMEOUT_MS 3000
#define SEARCH_MS 3000        /* so lange je Suche auf Antworten warten */
#define SEARCH_PAUSE_MS 5000  /* Pause nach einer erfolglosen Suche */
#define FOUND_MAX_FAILS 3     /* so oft darf ein gefundener Server nicht antworten, dann neu suchen */

typedef enum { C_WATCH, C_SET, C_INFO, C_EVENT } cmd_type_t;

typedef struct {
    cmd_type_t type;
    char a[HK_ID_LEN + 24]; /* Raum, Gerät oder Ereignisname */
    char b[24];             /* Ereigniswert */
    hk_key_t key;
    hk_value_t val;
    int i1, i2, i3;
    bool flag;
} cmd_t;

static pthread_t s_thread;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_cond = PTHREAD_COND_INITIALIZER;
static volatile bool s_running;

static hk_task_config_t s_cfg;
static char s_knob[20], s_fw[32], s_lang[4];

/* unter s_lock */
static cmd_t s_queue[QUEUE_LEN];
static int s_qhead, s_qlen;
static hk_status_t s_status;  /* veröffentlicht */
static hk_model_t *s_pub;     /* veröffentlichtes Modell */
static bool s_active = true, s_online = true, s_retry, s_forget, s_reconfig;
static sk_netwait_t s_wait; /* nach dem Wecken: Befehle sammeln, bis der Server sie annimmt */
static char s_host[64];
static int s_port;
static char s_found[48]; /* per mDNS gefunden (nur im Task, gespiegelt in s_status) */
static int s_found_port;
static char s_avoid[48]; /* fremder Server, der koppeln wollte: bei der Suche übergehen */
static int s_avoid_port;

/* nur im Task */
static hk_model_t *s_model;
static hk_link_t s_link;
static hk_ws_t s_ws = {.fd = -1};

/* Millisekunden-Uhr (monoton, darf überlaufen) */
uint32_t hk_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

/* Auf die Bedingung warten, höchstens ms (s_lock gehalten) */
static void cond_wait_ms(uint32_t ms)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) ts.tv_sec++, ts.tv_nsec -= 1000000000L;
    pthread_cond_timedwait(&s_cond, &s_lock, &ts);
}

/* Text kopieren, zu Langes abschneiden (bewusst; snprintf meldet das auf dem Gerät als Fehler) */
static void copy(char *dst, size_t cap, const char *src)
{
    if (!cap) return;
    size_t n = 0;
    if (src)
        for (; n + 1 < cap && src[n]; n++) dst[n] = src[n];
    dst[n] = 0;
}

/* Beim Warten kommen viele Rasten zusammen: Vom selben Wert zählt nur der letzte Befehl. Er rückt ans Ende,
 * damit die Reihenfolge zu anderen Werten stimmt (erst aus, dann heller). s_lock gehalten. */
static void drop_older(const cmd_t *c)
{
    int kept = 0;
    for (int i = 0; i < s_qlen; i++) {
        const cmd_t *o = &s_queue[(s_qhead + i) % QUEUE_LEN];
        if (o->type == C_SET && o->key == c->key && !strcmp(o->a, c->a)) continue;
        if (kept != i) s_queue[(s_qhead + kept) % QUEUE_LEN] = *o;
        kept++;
    }
    s_qlen = kept;
}

/* Warten nach dem Wecken weiterschalten (s_lock gehalten); true = Befehle weiter sammeln */
static bool wait_step(bool up)
{
    sk_netwait_state_t w = sk_netwait_poll(&s_wait, hk_now_ms(), up);
    if (w == SK_NETWAIT_WAITING) return true;
    if (w == SK_NETWAIT_IDLE) return false;
    if (w == SK_NETWAIT_FAILED) {
        int kept = 0;
        for (int i = 0; i < s_qlen; i++) { /* nur watch bleibt */
            const cmd_t *o = &s_queue[(s_qhead + i) % QUEUE_LEN];
            if (o->type == C_WATCH) s_queue[(s_qhead + kept++) % QUEUE_LEN] = *o;
            else if (o->type == C_SET) s_status.unsent_seq++;
        }
        s_qlen = kept;
    }
    s_status.waiting = false;
    s_status.seq++;
    return false;
}

static bool push(const cmd_t *c)
{
    pthread_mutex_lock(&s_lock);
    if (c->type == C_SET) drop_older(c);
    bool ok = s_qlen < QUEUE_LEN;
    if (ok) {
        s_queue[(s_qhead + s_qlen) % QUEUE_LEN] = *c;
        s_qlen++;
        pthread_cond_signal(&s_cond);
    }
    pthread_mutex_unlock(&s_lock);
    return ok;
}

/* Zustand aus dem Task veröffentlichen; model = auch das Modell kopieren */
static void publish(bool model, bool layout)
{
    pthread_mutex_lock(&s_lock);
    hk_status_t *st = &s_status;
    st->state = s_link.state;
    st->write = s_link.write && s_cfg.allow_write;
    copy(st->name, sizeof st->name, s_link.name);
    copy(st->label, sizeof st->label, s_link.label);
    copy(st->code, sizeof st->code, s_link.code);
    if (s_link.foreign) st->foreign = true;
    if (s_link.state == HK_LINK_READY || !s_link.key[0]) st->foreign = false;
    if (model) {
        memcpy(s_pub, s_model, sizeof *s_pub);
        st->model_seq++;
        if (layout) st->layout_seq++;
    }
    st->seq++;
    pthread_mutex_unlock(&s_lock);
}

static void set_error(const char *e, bool connecting)
{
    pthread_mutex_lock(&s_lock);
    copy(s_status.error, sizeof s_status.error, e);
    s_status.connecting = connecting;
    s_status.seq++;
    pthread_mutex_unlock(&s_lock);
}

static bool io_send(void *ctx, const char *text, size_t len)
{
    (void)ctx;
    return hk_ws_send(&s_ws, text, len);
}

static void io_save(void *ctx, const char *server, const char *key)
{
    (void)ctx;
    if (s_cfg.save_key) s_cfg.save_key(server, key);
}

static void run_cmd(const cmd_t *c, uint32_t now)
{
    switch (c->type) {
    case C_WATCH: hk_link_watch(&s_link, c->a[0] ? c->a : NULL, c->flag); break;
    case C_SET: {
        if (!s_cfg.allow_write) break; /* nur lesen: nichts senden */
        int dev = hk_model_find_device(s_model, c->a);
        if (dev >= 0) hk_link_set(&s_link, dev, c->key, c->val, now);
        break;
    }
    case C_INFO: hk_link_info(&s_link, c->i1, c->i2, c->i3); break;
    case C_EVENT: hk_link_event(&s_link, c->a, c->b[0] ? c->b : NULL); break;
    }
}

/* Befehle abarbeiten; liefert false, wenn die Verbindung neu aufgebaut werden soll */
static bool drain(void)
{
    for (;;) {
        pthread_mutex_lock(&s_lock);
        if (s_reconfig || !s_active || !s_online) {
            pthread_mutex_unlock(&s_lock);
            return false;
        }
        /* nach dem Wecken erst senden, wenn alle Werte da sind: snap löschte sonst die eigenen wieder */
        if (wait_step(s_link.state == HK_LINK_READY && s_link.synced) || !s_qlen) {
            pthread_mutex_unlock(&s_lock);
            return true;
        }
        cmd_t c = s_queue[s_qhead];
        s_qhead = (s_qhead + 1) % QUEUE_LEN;
        s_qlen--;
        pthread_mutex_unlock(&s_lock);
        run_cmd(&c, hk_now_ms()); /* nie älter als der Zeitpunkt in der Oberfläche (hk_model_take) */
    }
}

/* Interruptible Pause: endet früher, wenn sich Einstellungen ändern */
static void pause_ms(uint32_t ms)
{
    pthread_mutex_lock(&s_lock);
    if (s_running && !s_reconfig && !s_retry) cond_wait_ms(ms);
    pthread_mutex_unlock(&s_lock);
}

static void *task(void *arg)
{
    (void)arg;
    static const uint32_t BACKOFF[] = {1000, 2000, 5000, 10000, 30000};
    int fails = 0;
    while (s_running) {
        pthread_mutex_lock(&s_lock);
        bool active = s_active && s_online;
        char host[64];
        copy(host, sizeof host, s_host);
        int port = s_port;
        bool retry = s_retry, forget = s_forget;
        s_retry = s_forget = s_reconfig = false;
        /* Befehle aus der Zeit ohne Verbindung verfallen, außer kurz nach dem Wecken; watch wird gemerkt
         * (beim Verbinden gesendet) */
        const bool keep = wait_step(false);
        int kept = 0;
        for (int i = 0; i < s_qlen; i++) {
            const cmd_t *c = &s_queue[(s_qhead + i) % QUEUE_LEN];
            if (c->type == C_WATCH) hk_link_watch(&s_link, c->a[0] ? c->a : NULL, c->flag);
            else if (keep && c->type == C_SET) s_queue[(s_qhead + kept++) % QUEUE_LEN] = *c;
        }
        s_qlen = kept;
        pthread_mutex_unlock(&s_lock);

        if (forget) {
            s_link.key[0] = 0;
            s_avoid[0] = 0; /* jetzt darf jeder Server koppeln */
            if (s_cfg.save_key) s_cfg.save_key("", "");
        }
        if (retry && (s_link.state == HK_LINK_REJECTED || s_link.state == HK_LINK_VERSION)) {
            s_link.state = HK_LINK_OFF;
            publish(false, false);
        }
        const bool stuck = s_link.state == HK_LINK_REJECTED || s_link.state == HK_LINK_VERSION;
        if (!active || stuck) {
            pause_ms(1000);
            continue;
        }
        /* keine Adresse eingetragen: den Server im Netz suchen (er kündigt sich per mDNS an) */
        const bool searched = !host[0];
        if (searched) {
            if (!s_found[0]) {
                pthread_mutex_lock(&s_lock);
                s_status.searching = true;
                s_status.seq++;
                pthread_mutex_unlock(&s_lock);
                hk_mdns_result_t r;
                /* den Server des Schlüssels bevorzugen; einen fremden, der koppeln wollte, übergehen */
                bool ok = hk_mdns_find(&r, SEARCH_MS, s_link.key[0] ? s_link.server : NULL,
                                       s_avoid[0] ? s_avoid : NULL, s_avoid_port);
                pthread_mutex_lock(&s_lock);
                s_status.searching = false;
                if (ok) {
                    copy(s_found, sizeof s_found, r.host);
                    s_found_port = r.port;
                    copy(s_status.host, sizeof s_status.host, r.host);
                    s_status.port = r.port;
                    copy(s_status.found_name, sizeof s_status.found_name, r.name);
                    s_status.found = true;
                    s_status.searches = 0;
                    fails = 0;
                } else if (s_status.searches < 60000) {
                    s_status.searches++;
                }
                s_status.seq++;
                pthread_mutex_unlock(&s_lock);
                if (!ok) {
                    pause_ms(SEARCH_PAUSE_MS);
                    continue;
                }
            }
            copy(host, sizeof host, s_found);
            port = s_found_port;
        }

        set_error("", true);
        const char *err = NULL;
        if (!hk_ws_connect(&s_ws, host, port, "/homeknob", CONNECT_TIMEOUT_MS, &err)) {
            set_error(err ? err : "keine Verbindung", false);
            uint32_t wait = BACKOFF[fails < 4 ? fails : 4];
            fails++;
            if (searched && fails >= FOUND_MAX_FAILS) { /* Adresse veraltet? neu suchen */
                s_found[0] = 0;
                fails = 0;
                pthread_mutex_lock(&s_lock);
                s_status.found = false;
                s_status.seq++;
                pthread_mutex_unlock(&s_lock);
            }
            pause_ms(wait);
            continue;
        }
        set_error("", false);
        uint32_t now = hk_now_ms();
        hk_link_open(&s_link, now);
        publish(false, false);
        bool good = false; /* angenommen worden: Pausen wieder kurz */
        while (s_running && hk_ws_open(&s_ws)) {
            const char *msg;
            size_t len;
            int r = hk_ws_recv(&s_ws, RECV_WAIT_MS, &msg, &len);
            now = hk_now_ms();
            int ev = 0;
            if (r < 0) break;
            if (r > 0) ev |= hk_link_receive(&s_link, msg, len, now);
            if (!drain()) break;
            ev |= hk_link_tick(&s_link, now);
            if (s_link.state == HK_LINK_READY) good = true;
            if (ev & ~HK_EV_DROP) {
                if (ev & HK_EV_SHOW) {
                    pthread_mutex_lock(&s_lock);
                    copy(s_status.show_room, sizeof s_status.show_room, s_link.show_room);
                    copy(s_status.show_dev, sizeof s_status.show_dev, s_link.show_dev);
                    s_status.show_wake = s_link.show_wake;
                    s_status.show_seq++;
                    pthread_mutex_unlock(&s_lock);
                }
                if (ev & HK_EV_REFUSED) {
                    pthread_mutex_lock(&s_lock);
                    copy(s_status.refused, sizeof s_status.refused, s_link.refused_err);
                    s_status.refused_seq++;
                    pthread_mutex_unlock(&s_lock);
                }
                publish(ev & (HK_EV_LAYOUT | HK_EV_VALUES), ev & HK_EV_LAYOUT);
            }
            if (ev & HK_EV_DROP) break;
        }
        hk_ws_close(&s_ws);
        if (s_link.foreign && searched) { /* anderer Server im Netz: neu suchen, diesen übergehen */
            copy(s_avoid, sizeof s_avoid, host);
            s_avoid_port = port;
            s_found[0] = 0;
            pthread_mutex_lock(&s_lock);
            s_status.found = false;
            s_status.seq++;
            pthread_mutex_unlock(&s_lock);
        }
        hk_link_closed(&s_link);
        publish(false, false);
        if (good) fails = 0;
        pthread_mutex_lock(&s_lock);
        bool planned = s_reconfig || !s_active || !s_online || !s_running;
        pthread_mutex_unlock(&s_lock);
        if (!planned) {
            set_error("Verbindung unterbrochen", false);
            pause_ms(BACKOFF[fails < 4 ? fails : 4]);
            fails++;
        }
    }
    return NULL;
}

bool hk_task_start(const hk_task_config_t *cfg)
{
    if (s_running) return true;
    s_cfg = *cfg;
    copy(s_knob, sizeof s_knob, cfg->knob_id);
    copy(s_fw, sizeof s_fw, cfg->fw);
    copy(s_lang, sizeof s_lang, cfg->lang);
    s_cfg.knob_id = s_knob, s_cfg.fw = s_fw, s_cfg.lang = s_lang;
    s_model = calloc(1, sizeof *s_model);
    s_pub = calloc(1, sizeof *s_pub);
    if (!s_model || !s_pub) return false;
    char server[HK_SERVER_LEN] = "", key[HK_KEY_LEN] = "";
    if (s_cfg.load_key && !s_cfg.load_key(server, sizeof server, key, sizeof key)) server[0] = key[0] = 0;
    const hk_link_io_t io = {.send = io_send, .save_key = io_save};
    hk_link_init(&s_link, s_model, &io, s_knob, s_fw, s_lang, key, server);
    s_running = true;
    publish(true, true);
    if (pthread_create(&s_thread, NULL, task, NULL) != 0) {
        s_running = false;
        return false;
    }
    return true;
}

void hk_task_stop(void)
{
    if (!s_running) return;
    pthread_mutex_lock(&s_lock);
    s_running = false;
    s_reconfig = true;
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
    pthread_join(s_thread, NULL);
}

void hk_task_set_server(const char *host, int port)
{
    pthread_mutex_lock(&s_lock);
    if (strcmp(s_host, host ? host : "") != 0 || s_port != port) {
        copy(s_host, sizeof s_host, host);
        s_port = port > 0 ? port : 8099;
        copy(s_status.host, sizeof s_status.host, s_host);
        s_status.port = s_port;
        s_status.configured = s_host[0] != 0;
        s_status.seq++;
        s_reconfig = true;
        pthread_cond_signal(&s_cond);
    }
    pthread_mutex_unlock(&s_lock);
}

static void set_flag(bool *flag, bool on)
{
    pthread_mutex_lock(&s_lock);
    if (*flag != on) {
        *flag = on;
        s_reconfig = true;
        pthread_cond_signal(&s_cond);
    }
    pthread_mutex_unlock(&s_lock);
}

void hk_task_set_active(bool on)
{
    pthread_mutex_lock(&s_lock);
    if (on && !s_active && s_pub && s_pub->complete) { /* geweckt, und es gibt einen Stand zu zeigen */
        sk_netwait_start(&s_wait, hk_now_ms());
        s_status.waiting = true;
        s_status.seq++;
    } else if (!on) {
        sk_netwait_cancel(&s_wait);
        s_status.waiting = false;
        s_status.seq++;
    }
    pthread_mutex_unlock(&s_lock);
    set_flag(&s_active, on);
}

void hk_task_set_online(bool on) { set_flag(&s_online, on); }

void hk_task_retry(void)
{
    pthread_mutex_lock(&s_lock);
    s_retry = s_reconfig = true;
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
}

void hk_task_forget_key(void)
{
    pthread_mutex_lock(&s_lock);
    s_forget = s_retry = s_reconfig = true;
    pthread_cond_signal(&s_cond);
    pthread_mutex_unlock(&s_lock);
}

bool hk_task_watch(const char *room_id, bool favorites)
{
    cmd_t c = {.type = C_WATCH, .flag = favorites};
    copy(c.a, sizeof c.a, room_id);
    return push(&c);
}

bool hk_task_set(const char *dev_id, hk_key_t key, hk_value_t val)
{
    cmd_t c = {.type = C_SET, .key = key, .val = val};
    copy(c.a, sizeof c.a, dev_id);
    return push(&c);
}

bool hk_task_info(int battery, int charging, int rssi)
{
    cmd_t c = {.type = C_INFO, .i1 = battery, .i2 = charging, .i3 = rssi};
    return push(&c);
}

bool hk_task_event(const char *name, const char *val)
{
    cmd_t c = {.type = C_EVENT};
    copy(c.a, sizeof c.a, name);
    copy(c.b, sizeof c.b, val);
    return push(&c);
}

bool hk_task_status(hk_status_t *out, uint32_t last_seq)
{
    pthread_mutex_lock(&s_lock);
    wait_step(false); /* auch pünktlich ablaufen, wenn der Task gerade in einem Verbindungsversuch steckt */
    bool changed = s_status.seq != last_seq;
    if (changed) *out = s_status;
    pthread_mutex_unlock(&s_lock);
    return changed;
}

bool hk_task_model(hk_model_t *out, uint32_t *seq)
{
    if (!s_pub) return false;
    pthread_mutex_lock(&s_lock);
    bool changed = s_status.model_seq != *seq;
    if (changed) {
        hk_model_take(out, s_pub, hk_now_ms());
        *seq = s_status.model_seq;
    }
    pthread_mutex_unlock(&s_lock);
    return changed;
}
