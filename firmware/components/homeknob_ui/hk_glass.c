/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_glass.c – Glas-Hintergründe von HomeKnob: je Gerätetyp ein getönter Verlauf.
 *
 * Der Kern rechnet ohne Cover einen Verlauf aus der gleitenden Akzentfarbe – bei jedem Farbwechsel neu,
 * was beim Durchdrehen einer Geräteliste ruckeln würde. HomeKnob kennt nur wenige Farben (eine je
 * Gerätetyp): Frost (klein) und Menühintergrund (Vollbild) werden je Farbe einmal gerechnet, beim ersten
 * Gebrauch, und danach nur umgeschaltet. Speicher: ~0,45 MB je Farbe im PSRAM.
 */
#include "hk_priv.h"
#include "ui_imgproc.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define NT (HK_TINT_SETTINGS + 1)

typedef struct {
    uint8_t *frost;
    uint16_t *bd;
    lv_image_dsc_t dsc;
} tint_t;

static tint_t s_t[NT];
static hk_type_t s_cur = HK_T_UNKNOWN;
static bool s_used;

/* Einstellungen: ruhiger Verlauf aus zwei Farben, Violett oben links, Türkis unten rechts (tmp: Arbeitsspeicher
 * mindestens fs² · 3 Byte) */
static void settings_gradient(int fs, uint8_t *frost, uint8_t *tmp)
{
    static const uint8_t A[3] = {0x8C, 0x6C, 0xF0}, B[3] = {0x2F, 0xB8, 0xB0};
    ui_glass_make_gradient(A, fs, frost);
    ui_glass_make_gradient(B, fs, tmp);
    for (int y = 0; y < fs; y++) {
        for (int x = 0; x < fs; x++) {
            float w = ((float)x + (float)y) / (2.0f * (float)(fs - 1)); /* 0 oben links … 1 unten rechts */
            w = w * w * (3 - 2 * w);
            uint8_t *p = frost + ((size_t)y * fs + x) * 3, *q = tmp + ((size_t)y * fs + x) * 3;
            for (int c = 0; c < 3; c++) p[c] = (uint8_t)((float)p[c] * (1 - w) + (float)q[c] * w + 0.5f);
        }
    }
}

/* Rechnet Frost und Hintergrund; false = kein Speicher. Nur für den, der die Tönung in s_state belegt hat. */
static bool compute(hk_type_t t)
{
    tint_t *x = &s_t[t];
    const int fs = UI_GLASS_FROST_SIZE(UI_D);
    const size_t n = (size_t)UI_D * UI_D;
    lv_color_t c = hk_type_color(t);
    /* Grundton: Typfarbe, für „neutral“ ein kühles Grau-Blau; etwas gedämpft, damit Text lesbar bleibt */
    uint8_t col[3] = {c.red, c.green, c.blue};
    x->frost = malloc((size_t)fs * fs * 3);
    x->bd = malloc(n * 2);
    uint8_t *tmp = t == HK_TINT_SETTINGS ? malloc((size_t)fs * fs * 3) : x->frost; /* nur für den zweiten Verlauf */
    if (!x->frost || !x->bd || !tmp) {
        if (tmp != x->frost) free(tmp);
        free(x->frost), free(x->bd);
        x->frost = NULL, x->bd = NULL;
        return false;
    }
    ui_glass_make_gradient(col, fs, x->frost);
    if (t == HK_TINT_SETTINGS) settings_gradient(fs, x->frost, tmp);
    if (tmp != x->frost) free(tmp);
    /* Fehlerverteilung: dunkle Verläufe ohne Stufen */
    ui_img_upscale_rgb565_fine(x->frost, fs, fs, UI_GLASS_BACKDROP, x->bd, UI_D, UI_D);
    lv_image_dsc_t *d = &x->dsc;
    memset(d, 0, sizeof *d);
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_RGB565;
    d->header.w = UI_D;
    d->header.h = UI_D;
    d->header.stride = UI_D * 2;
    d->data_size = (uint32_t)(n * 2);
    d->data = (const uint8_t *)x->bd;
    return true;
}

/* Beim Start rechnet ein eigener Thread die Tönungen (am Gerät auf dem anderen Kern), die Oberfläche hilft mit und wartet
 * nur auf eine, die gerade in Arbeit ist. */
enum { NONE, BUSY, DONE };
static uint8_t s_state[NT];
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_ready = PTHREAD_COND_INITIALIZER;

static tint_t *make(hk_type_t t)
{
    pthread_mutex_lock(&s_lock);
    while (s_state[t] == BUSY) pthread_cond_wait(&s_ready, &s_lock);
    if (s_state[t] == NONE) {
        s_state[t] = BUSY;
        pthread_mutex_unlock(&s_lock);
        const bool ok = compute(t);
        pthread_mutex_lock(&s_lock);
        s_state[t] = ok ? DONE : NONE;
        pthread_cond_broadcast(&s_ready);
    }
    const bool ok = s_state[t] == DONE;
    pthread_mutex_unlock(&s_lock);
    return ok ? &s_t[t] : NULL;
}

/* Nächste noch freie Tönung, -1 = keine; busy: eine ist noch in Arbeit */
static int next_free(bool *busy)
{
    int f = -1;
    *busy = false;
    pthread_mutex_lock(&s_lock);
    for (int t = NT - 1; t >= 0; t--) {
        if (s_state[t] == NONE) f = t;
        if (s_state[t] == BUSY) *busy = true;
    }
    pthread_mutex_unlock(&s_lock);
    return f;
}

static void *warm_main(void *arg)
{
    (void)arg;
    bool busy;
    for (int t; (t = next_free(&busy)) >= 0;)
        if (!make((hk_type_t)t)) break; /* kein Speicher: nicht weiter versuchen */
    return NULL;
}

static const uint8_t *src_frost(void)
{
    tint_t *x = make(s_cur);
    return x ? x->frost : NULL;
}

static const lv_image_dsc_t *src_backdrop(void)
{
    tint_t *x = make(s_cur);
    return x ? &x->dsc : NULL;
}

/* stable: jede Tönung hat ihren eigenen, nie veränderten Frost; vorab gerechnete Glasflächen bleiben gültig */
static const ui_glass_source_t SOURCE = {.frost = src_frost, .backdrop = src_backdrop, .stable = true};

void hk_glass_init(void)
{
    if (!ui_glass_on()) return; /* erst beim Einschalten, nebenbei im Leerlauf */
    pthread_t th;
    if (pthread_create(&th, NULL, warm_main, NULL) == 0) pthread_detach(th); /* ohne Thread rechnet hk_glass_warm() alles */
}

void hk_glass_use(bool on)
{
    /* Die Quelle ist im Kern eine einzige: nur setzen, solange HomeKnob vorn ist (KnobOS) */
    s_used = on;
    ui_glass_set_source(on ? &SOURCE : NULL);
}

void hk_glass_tint(hk_type_t t)
{
    if (t > HK_TINT_SETTINGS) t = HK_T_UNKNOWN;
    if (t == s_cur) return;
    s_cur = t;
    if (!s_used) {
        s_used = true; /* eigene Firmware: kein show(true) vom Umschalter */
        ui_glass_set_source(&SOURCE);
    }
}

hk_type_t hk_glass_tint_type(void) { return s_cur; }

const uint8_t *hk_glass_frost(hk_type_t t)
{
    if (t > HK_TINT_SETTINGS) t = HK_T_UNKNOWN;
    tint_t *x = make(t);
    return x ? x->frost : NULL;
}

bool hk_glass_warm(void)
{
    bool busy;
    const int t = next_free(&busy);
    if (t < 0) return true; /* was noch in Arbeit ist, wird rechtzeitig fertig (make wartet darauf) */
    return !make((hk_type_t)t); /* eine Farbe je Aufruf; ohne Speicher nicht weiter versuchen */
}

const lv_image_dsc_t *hk_glass_backdrop(hk_type_t t)
{
    if (t > HK_TINT_SETTINGS) t = HK_T_UNKNOWN;
    tint_t *x = make(t);
    return x ? &x->dsc : NULL;
}
