/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * scr_device.c – ein Gerät: großer Ring am Rand, in der Mitte Symbol, Wert und Zustand.
 *
 * Der Ring zeigt den Hauptwert (Helligkeit, Position, Solltemperatur); Drehen stellt ihn, Antippen der
 * Mitte schaltet (Licht, Schalter), hält an oder fährt (Rollladen) bzw. löst aus (Szene). Der Ring folgt
 * dem Wert mit einer Feder, damit auch Sprünge vom Server weich ankommen. Ein Lichtpunkt am Ende des
 * Rings leuchtet in der Farbe des Gerätetyps.
 */
#include "hk_priv.h"
#include "ui_glassproc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ARC_D 432        /* Durchmesser des Rings */
#define ARC_W 12
#define ARC_START 135    /* Grad: Ring von unten links … */
#define ARC_SWEEP 270    /* … über oben bis unten rechts */
#define DISC_D 280       /* Mitte (Glasscheibe) */
#define DOT_D 22
#define HIT_CENTER 1

static lv_obj_t *s_arc, *s_dot, *s_disc_classic, *s_icon, *s_value, *s_unit, *s_name, *s_sub, *s_room, *s_extra;
static ui_glass_t s_disc;
static float s_pos = -1, s_vel; /* angezeigter Anteil des Rings (Feder) */
static int s_dev_shown = -1;

/* Hauptwert eines Geräts */
static hk_key_t main_key(int dev)
{
    hk_device_t *d = &hk.m->devices[dev];
    switch (d->type) {
    case HK_T_LIGHT: return hk_device_prop(d, HK_K_BRIGHTNESS) ? HK_K_BRIGHTNESS : HK_K_ON;
    case HK_T_SWITCH: return HK_K_ON;
    case HK_T_BLIND: return HK_K_POSITION;
    case HK_T_THERMOSTAT: return HK_K_SETPOINT;
    case HK_T_SCENE: return HK_K_TRIGGER;
    case HK_T_SENSOR: {
        static const hk_key_t ORDER[] = {HK_K_TEMPERATURE, HK_K_CO2, HK_K_CONTACT, HK_K_MOTION, HK_K_HUMIDITY,
                                         HK_K_AIR_QUALITY};
        for (size_t i = 0; i < sizeof ORDER / sizeof ORDER[0]; i++) {
            if (hk_device_prop(d, ORDER[i])) return ORDER[i];
        }
        return d->nprops ? d->props[0].key : HK_K_NONE;
    }
    case HK_T_ENERGY: return hk_device_prop(d, HK_K_PV) ? HK_K_PV : (d->nprops ? d->props[0].key : HK_K_NONE);
    default: return d->nprops ? d->props[0].key : HK_K_NONE;
    }
}

static void range(int dev, hk_key_t k, float *lo, float *hi, float *step)
{
    hk_prop_t *p = hk_device_prop(&hk.m->devices[dev], k);
    *lo = 0, *hi = 100, *step = 5;
    if (k == HK_K_SETPOINT) *lo = 5, *hi = 30, *step = 0.5f;
    if (k == HK_K_TEMPERATURE) *lo = 0, *hi = 40, *step = 0.5f;
    if (k == HK_K_CO2) *lo = 400, *hi = 2000;
    if (k == HK_K_PV || k == HK_K_LOAD) *lo = 0, *hi = 10000;
    if (p && p->has_min) *lo = p->min;
    if (p && p->has_max) *hi = p->max;
    if (p && p->step > 0) *step = p->step;
    if (*hi <= *lo) *hi = *lo + 1;
}

void scr_device_create(lv_obj_t *parent)
{
    s_disc_classic = ui_plain(parent);
    lv_obj_set_size(s_disc_classic, DISC_D, DISC_D);
    lv_obj_set_pos(s_disc_classic, UI_R - DISC_D / 2, UI_R - DISC_D / 2);
    lv_obj_set_style_radius(s_disc_classic, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_disc_classic, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_disc_classic, lv_color_make(20, 20, 23), 0);
    lv_obj_set_style_border_width(s_disc_classic, 1, 0);
    lv_obj_set_style_border_color(s_disc_classic, lv_color_make(46, 46, 52), 0);
    ui_glass_create(&s_disc, parent);

    s_arc = lv_arc_create(parent);
    lv_obj_set_size(s_arc, ARC_D, ARC_D);
    lv_obj_center(s_arc);
    lv_obj_set_clickable(s_arc, false);
    lv_arc_set_rotation(s_arc, ARC_START);
    lv_arc_set_bg_angles(s_arc, 0, ARC_SWEEP);
    lv_arc_set_range(s_arc, 0, 1000);
    lv_obj_set_style_arc_width(s_arc, ARC_W, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, ARC_W, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(s_arc, 0, LV_PART_KNOB);

    s_dot = ui_plain(parent);
    lv_obj_set_size(s_dot, DOT_D, DOT_D);
    lv_obj_set_style_radius(s_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_dot, UI_COL_WHITE, 0);
    lv_obj_set_style_border_width(s_dot, 4, 0);
    lv_obj_set_style_shadow_width(s_dot, 26, 0);
    lv_obj_set_style_shadow_spread(s_dot, 2, 0);
    lv_obj_set_style_shadow_opa(s_dot, LV_OPA_70, 0);

    s_room = ui_label(parent, 18, UI_FONT_REGULAR, UI_COL_GREY);
    s_icon = hk_icon_create(parent, 44);
    s_value = ui_label(parent, 84, UI_FONT_LIGHT, UI_COL_WHITE);
    s_unit = ui_label(parent, 28, UI_FONT_REGULAR, UI_COL_LIGHT);
    s_name = ui_label(parent, 22, UI_FONT_SEMIBOLD, UI_COL_WHITE);
    s_sub = ui_label(parent, 18, UI_FONT_REGULAR, UI_COL_GREY);
    s_extra = ui_label(parent, 17, UI_FONT_REGULAR, UI_COL_GREY);
}

void scr_device_turn(int n, uint32_t dt_ms)
{
    int dev = hk.dev;
    if (dev < 0 || dev >= hk.m->ndevices) return;
    hk_key_t k = main_key(dev);
    if (k == HK_K_NONE || !hk_ui_writable(dev, k)) {
        ui_haptic(1);
        return;
    }
    const hk_value_t *v = hk_ui_val(dev, k);
    if (k == HK_K_ON) {
        hk_ui_set(dev, k, hk_val_bool(n > 0));
        ui_haptic(0);
        return;
    }
    float lo, hi, step;
    range(dev, k, &lo, &hi, &step);
    float cur = v->kind == HK_V_NUM ? v->num : lo;
    int acc = k == HK_K_SETPOINT ? 1 : ui_accel(dt_ms); /* Temperatur fein, Prozent mit Schwung */
    float next = cur + (float)(n * acc) * step;
    if (next < lo) next = lo;
    if (next > hi) next = hi;
    next = roundf(next / step) * step;
    if (next == cur) {
        ui_haptic(1); /* Anschlag */
        return;
    }
    hk_ui_set(dev, k, hk_val_num(next));
    ui_haptic(0);
}

void scr_device_tap(int x, int y)
{
    int dev = hk.dev;
    if (ui_hit_test(x, y) != HIT_CENTER || dev < 0) return;
    hk_device_t *d = &hk.m->devices[dev];
    switch (d->type) {
    case HK_T_LIGHT:
        if (hk_device_prop(d, HK_K_ON)) hk_ui_set(dev, HK_K_ON, hk_val_bool(!hk_ui_dev_active(dev)));
        else hk_ui_set(dev, HK_K_BRIGHTNESS, hk_val_num(hk_ui_dev_active(dev) ? 0 : 100));
        break;
    case HK_T_SWITCH: hk_ui_set(dev, HK_K_ON, hk_val_bool(!hk_ui_dev_active(dev))); break;
    case HK_T_BLIND: {
        const hk_value_t *mv = hk_ui_val(dev, HK_K_MOVING);
        bool moving = mv->kind == HK_V_STR && strcmp(mv->str, "stop") != 0;
        if (moving && hk_device_prop(d, HK_K_STOP)) hk_ui_set(dev, HK_K_STOP, hk_val_bool(true));
        else hk_ui_set(dev, HK_K_POSITION, hk_val_num(hk_ui_val(dev, HK_K_POSITION)->num > 50 ? 0 : 100));
        break;
    }
    case HK_T_SCENE:
        hk_ui_set(dev, HK_K_TRIGGER, hk_val_bool(true));
        ui_toast(d->name);
        break;
    default: ui_haptic(1); return;
    }
    ui_haptic(2);
}

/* Text des Hauptwerts und seine Einheit */
static void main_text(int dev, hk_key_t k, char *val, int vcap, char *unit, int ucap)
{
    const hk_value_t *v = hk_ui_val(dev, k);
    hk_prop_t *p = hk_device_prop(&hk.m->devices[dev], k);
    unit[0] = 0;
    if (v->kind == HK_V_NONE || v->kind == HK_V_NULL) {
        snprintf(val, (size_t)vcap, "–");
        return;
    }
    switch (k) {
    case HK_K_ON: snprintf(val, (size_t)vcap, "%s", v->b ? TR("An") : TR("Aus")); return;
    case HK_K_CONTACT: snprintf(val, (size_t)vcap, "%s", v->b ? TR("Offen") : TR("Zu")); return;
    case HK_K_MOTION: snprintf(val, (size_t)vcap, "%s", v->b ? TR("Bewegung") : TR("Ruhig")); return;
    case HK_K_TRIGGER: snprintf(val, (size_t)vcap, "%s", TR("Los")); return;
    default: break;
    }
    if (v->kind == HK_V_STR) {
        snprintf(val, (size_t)vcap, "%s", v->str);
        return;
    }
    float x = v->num;
    int dec = (k == HK_K_SETPOINT || k == HK_K_TEMPERATURE || k == HK_K_ACTUAL) ? 1 : 0;
    const char *u = p && p->unit[0] ? p->unit : "";
    if (k == HK_K_BRIGHTNESS || k == HK_K_POSITION || k == HK_K_HUMIDITY || k == HK_K_BATTERY) u = "%";
    if (k == HK_K_SETPOINT || k == HK_K_TEMPERATURE) u = "°C";
    if ((k == HK_K_PV || k == HK_K_LOAD || k == HK_K_GRID || k == HK_K_BATTERY_POWER) && fabsf(x) >= 1000) {
        x /= 1000, dec = 1, u = "kW";
    } else if (k == HK_K_PV || k == HK_K_LOAD || k == HK_K_GRID || k == HK_K_BATTERY_POWER) {
        u = "W";
    }
    if (k == HK_K_CO2) u = "ppm";
    hk_fmt_num(val, vcap, x, dec);
    if (dec && !strchr(val, ',')) strncat(val, ",0", (size_t)vcap - strlen(val) - 1);
    snprintf(unit, (size_t)ucap, "%s", u);
}

/* Zweite Zeile: was neben dem Hauptwert wichtig ist */
static void sub_text(int dev, hk_key_t k, char *buf, int cap)
{
    hk_device_t *d = &hk.m->devices[dev];
    char n[16];
    buf[0] = 0;
    switch (d->type) {
    case HK_T_LIGHT:
        if (k == HK_K_BRIGHTNESS) snprintf(buf, (size_t)cap, "%s", hk_ui_dev_active(dev) ? TR("An") : TR("Aus"));
        break;
    case HK_T_BLIND:
        hk_ui_dev_state(dev, buf, cap);
        if (strchr(buf, '%')) buf[0] = 0; /* Prozent steht schon groß in der Mitte */
        break;
    case HK_T_THERMOSTAT: {
        const hk_value_t *a = hk_ui_val(dev, HK_K_ACTUAL), *h = hk_ui_val(dev, HK_K_HUMIDITY);
        if (a->kind == HK_V_NUM) {
            hk_fmt_num(n, sizeof n, a->num, 1);
            int l = snprintf(buf, (size_t)cap, TR("Ist %s °C"), n);
            if (h->kind == HK_V_NUM && l < cap) snprintf(buf + l, (size_t)(cap - l), " · %d %%", (int)h->num);
        }
        break;
    }
    case HK_T_SCENE: snprintf(buf, (size_t)cap, "%s", TR("Antippen zum Auslösen")); break;
    default: break;
    }
}

/* Weitere Messwerte (Sensoren, Energie) als kurze Zeile */
static void extra_text(int dev, hk_key_t main, char *buf, int cap)
{
    hk_device_t *d = &hk.m->devices[dev];
    buf[0] = 0;
    if (d->type != HK_T_SENSOR && d->type != HK_T_ENERGY) return;
    int len = 0, shown = 0;
    for (int i = 0; i < d->nprops && shown < 3; i++) {
        hk_key_t k = d->props[i].key;
        if (k == main || k == HK_K_BATTERY_LOW) continue;
        char v[16], u[8];
        main_text(dev, k, v, sizeof v, u, sizeof u);
        const char *name = k == HK_K_LOAD ? TR("Verbrauch") : k == HK_K_BATTERY ? TR("Akku")
                         : k == HK_K_GRID ? TR("Netz") : k == HK_K_HUMIDITY ? TR("Feuchte") : "";
        len += snprintf(buf + len, (size_t)(cap - len), "%s%s%s%s%s%s", shown ? "  ·  " : "", name, name[0] ? " " : "",
                        v, u[0] ? " " : "", u);
        shown++;
        if (len >= cap) break;
    }
}

void scr_device_render(uint32_t now, float dt, bool shown)
{
    (void)now;
    int dev = hk.dev;
    if (!shown || dev < 0 || dev >= hk.m->ndevices) {
        ui_glass_hide(&s_disc);
        return;
    }
    hk_device_t *d = &hk.m->devices[dev];
    const bool glass = ui_glass_on();
    const lv_color_t tc = hk_type_color(d->type);
    const bool on = hk_ui_dev_active(dev);
    hk_glass_tint(d->type);
    ui_battery_place(UI_R - ARC_D / 2 + ARC_W + 11); /* Akkusymbol innerhalb des Rings */
    hk_key_t k = main_key(dev);

    /* Mitte: Glasscheibe bzw. dunkle Scheibe */
    if (glass) {
        ui_glass_style_t st;
        ui_glass_style(&st, ui_glass_lv()->sel_dark, tc, ui_glass_lv()->sel_tint);
        ui_glass_place(&s_disc, UI_R - DISC_D / 2, UI_R - DISC_D / 2, DISC_D, DISC_D, DISC_D / 2, &st, 1);
    } else {
        ui_glass_hide(&s_disc);
    }
    ui_vis(s_disc_classic, glass);
    ui_hit_add(HIT_CENTER, UI_R, UI_R, DISC_D / 2);

    /* Ring: Anteil des Hauptwerts, weich nachgeführt */
    float lo, hi, step, target = 0;
    range(dev, k, &lo, &hi, &step);
    const hk_value_t *v = k != HK_K_NONE ? hk_ui_val(dev, k) : NULL;
    bool ring = k != HK_K_NONE && k != HK_K_TRIGGER && k != HK_K_CONTACT && k != HK_K_MOTION;
    if (v && v->kind == HK_V_NUM) target = (v->num - lo) / (hi - lo);
    else if (v && v->kind == HK_V_BOOL) target = v->b ? 1 : 0;
    if (target < 0) target = 0;
    if (target > 1) target = 1;
    if (d->type == HK_T_LIGHT && !on) target = 0; /* Licht aus: Ring leer, Helligkeit bleibt gemerkt */
    if (s_dev_shown != dev) s_pos = target, s_vel = 0, s_dev_shown = dev;
    ui_spring_step(&s_pos, &s_vel, target, dt, UI_SPRING_DIAL);
    if (fabsf(s_pos - target) > 0.001f || fabsf(s_vel) > 0.001f) hk.dirty = true;
    float pos = s_pos < 0 ? 0 : s_pos > 1 ? 1 : s_pos;
    ui_vis(s_arc, !ring);
    ui_vis(s_dot, !ring || pos <= 0.001f);
    if (ring) {
        lv_color_t track = glass ? lv_color_make(255, 255, 255) : UI_COL_TRACK;
        ui_style_color(s_arc, LV_STYLE_ARC_COLOR, track, LV_PART_MAIN);
        ui_style_num(s_arc, LV_STYLE_ARC_OPA, glass ? LV_OPA_20 : LV_OPA_COVER, LV_PART_MAIN);
        ui_style_color(s_arc, LV_STYLE_ARC_COLOR, tc, LV_PART_INDICATOR);
        int32_t a = (int32_t)lroundf(pos * 1000);
        if (lv_arc_get_value(s_arc) != a) lv_arc_set_value(s_arc, a);
        /* Lichtpunkt am Ende des Rings */
        float ang = (float)(ARC_START + pos * ARC_SWEEP) * 3.14159265f / 180.0f;
        float rr = (ARC_D - ARC_W) / 2.0f;
        lv_obj_set_pos(s_dot, (int32_t)(UI_R + cosf(ang) * rr - DOT_D / 2.0f),
                       (int32_t)(UI_R + sinf(ang) * rr - DOT_D / 2.0f));
        ui_style_color(s_dot, LV_STYLE_BORDER_COLOR, tc, 0);
        ui_style_color(s_dot, LV_STYLE_SHADOW_COLOR, tc, 0);
    }

    /* Kopf: Raum; Mitte: Symbol, Wert, Name, Zustand */
    const char *room = d->room >= 0 ? hk.m->rooms[d->room].name : "";
    ui_text(s_room, room);
    ui_color(s_room, glass ? UI_COL_GLASS_SUB : UI_COL_GREY);
    ui_label_center(s_room, 68, 16, false); /* unter dem Akkusymbol */

    hk_icon_set(s_icon, d->type, on ? tc : (glass ? UI_COL_LIGHT : UI_COL_GREY), on);
    lv_obj_set_pos(s_icon, UI_R - 22, UI_R - 112);

    char val[24], unit[8], sub[48], extra[96];
    main_text(dev, k, val, sizeof val, unit, sizeof unit);
    sub_text(dev, k, sub, sizeof sub);
    extra_text(dev, k, extra, sizeof extra);
    ui_opa(s_value, v && v->kind != HK_V_NONE && !v->ack ? 0.7f : 1.0f); /* angefordert, noch nicht bestätigt */
    /* Wert mittig, Einheit klein oben rechts daneben; Lage nur bei neuem Text rechnen */
    static char last_val[24] = "\x01", last_unit[8];
    if (strcmp(val, last_val) || strcmp(unit, last_unit)) {
        snprintf(last_val, sizeof last_val, "%s", val);
        snprintf(last_unit, sizeof last_unit, "%s", unit);
        bool text_value = !(v && v->kind == HK_V_NUM);
        ui_style_ptr(s_value, LV_STYLE_TEXT_FONT, ui_font(text_value ? 56 : 84, UI_FONT_LIGHT), 0);
        ui_text(s_value, val);
        ui_text(s_unit, unit);
        lv_obj_update_layout(s_value);
        lv_obj_update_layout(s_unit);
        int32_t vw = lv_obj_get_width(s_value), vh = lv_obj_get_height(s_value);
        int32_t uw = unit[0] ? lv_obj_get_width(s_unit) + 4 : 0;
        lv_obj_set_pos(s_value, UI_R - (vw + uw) / 2, UI_R - 20 - vh / 2);
        if (unit[0]) lv_obj_set_pos(s_unit, UI_R - (vw + uw) / 2 + vw + 4, UI_R - 20 - vh / 2 + vh / 6);
    }
    ui_vis(s_unit, !unit[0]);

    ui_text(s_name, d->name);
    ui_label_center(s_name, UI_R + 50, 90, false);
    ui_text(s_sub, sub);
    ui_vis(s_sub, !sub[0]);
    ui_color(s_sub, on && d->type != HK_T_THERMOSTAT ? tc : (glass ? UI_COL_GLASS_SUB : UI_COL_GREY));
    ui_label_center(s_sub, UI_R + 80, 110, false);
    ui_text(s_extra, extra);
    ui_vis(s_extra, !extra[0]);
    ui_color(s_extra, glass ? UI_COL_GLASS_SUB : UI_COL_GREY);
    ui_label_center(s_extra, UI_R + (sub[0] ? 108 : 82), 64, false);
}
