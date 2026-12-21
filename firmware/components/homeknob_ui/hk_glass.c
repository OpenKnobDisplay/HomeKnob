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

#include <stdlib.h>
#include <string.h>

#define NT (HK_T_UNKNOWN + 1)

typedef struct {
    uint8_t *frost;
    uint16_t *bd;
    lv_image_dsc_t dsc;
} tint_t;

static tint_t s_t[NT];
static hk_type_t s_cur = HK_T_UNKNOWN;
static bool s_used;

static tint_t *make(hk_type_t t)
{
    tint_t *x = &s_t[t];
    if (x->bd) return x;
    const int fs = UI_GLASS_FROST_SIZE(UI_D);
    const size_t n = (size_t)UI_D * UI_D;
    lv_color_t c = hk_type_color(t);
    /* Grundton: Typfarbe, für „neutral“ ein kühles Grau-Blau; etwas gedämpft, damit Text lesbar bleibt */
    uint8_t col[3] = {c.red, c.green, c.blue};
    x->frost = malloc((size_t)fs * fs * 3);
    x->bd = malloc(n * 2);
    uint8_t *tmp = malloc(n * 3);
    if (!x->frost || !x->bd || !tmp) {
        free(x->frost), free(x->bd), free(tmp);
        x->frost = NULL, x->bd = NULL;
        return NULL;
    }
    ui_glass_make_gradient(col, fs, x->frost);
    ui_img_resize(x->frost, fs, fs, tmp, UI_D, UI_D);
    ui_img_color(tmp, n, 1.0f, UI_GLASS_BACKDROP);
    ui_img_to_rgb565_fine(tmp, UI_D, UI_D, x->bd); /* Fehlerverteilung: dunkle Verläufe ohne Stufen */
    free(tmp);
    lv_image_dsc_t *d = &x->dsc;
    memset(d, 0, sizeof *d);
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_RGB565;
    d->header.w = UI_D;
    d->header.h = UI_D;
    d->header.stride = UI_D * 2;
    d->data_size = (uint32_t)(n * 2);
    d->data = (const uint8_t *)x->bd;
    return x;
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

static const ui_glass_source_t SOURCE = {.frost = src_frost, .backdrop = src_backdrop};

void hk_glass_init(void) {}

void hk_glass_use(bool on)
{
    /* Die Quelle ist im Kern eine einzige: nur setzen, solange HomeKnob vorn ist (KnobOS) */
    s_used = on;
    ui_glass_set_source(on ? &SOURCE : NULL);
}

void hk_glass_tint(hk_type_t t)
{
    if (t > HK_T_UNKNOWN) t = HK_T_UNKNOWN;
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
    if (t > HK_T_UNKNOWN) t = HK_T_UNKNOWN;
    tint_t *x = make(t);
    return x ? x->frost : NULL;
}

bool hk_glass_warm(void)
{
    for (int t = 0; t < NT; t++) {
        if (!s_t[t].bd) {
            make((hk_type_t)t); /* eine Farbe je Aufruf: ein kurzer Schritt statt einer langen Pause */
            return false;
        }
    }
    return true;
}

const lv_image_dsc_t *hk_glass_backdrop(hk_type_t t)
{
    if (t > HK_T_UNKNOWN) t = HK_T_UNKNOWN;
    tint_t *x = make(t);
    return x ? &x->dsc : NULL;
}
