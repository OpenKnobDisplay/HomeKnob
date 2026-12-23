/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_model.h – was der Knob über das Zuhause weiß: Räume, Geräte, Eigenschaften und ihre Werte.
 *
 * Das Modell kommt vollständig vom Server (Nachrichten layout, snap, upd; Protokoll in
 * ioBroker.homeknob/doc/protocol.md). Es ist reine Datenhaltung ohne Netz und ohne LVGL, damit es auf dem
 * PC getestet werden kann.
 *
 * Werte beim Drehen: Der Knob zeigt einen gestellten Wert sofort (optimistisch) und nimmt Werte vom Server
 * erst HK_HOLD_MS nach der letzten eigenen Änderung wieder an. Danach gilt wieder der letzte Serverwert.
 *
 * Werte mit Laufzeit (Position eines Rollladens, Helligkeit eines Dimmers): Das Gerät meldet unterwegs
 * Zwischenstände. Der gestellte Wert bleibt dann als Ziel stehen, bis das Gerät angekommen ist und kurz dort
 * bleibt (HK_SETTLE_MS; ein einzelner Zwischenstand nahe am Ziel zählt nicht, schnelle Dimmer melden viele),
 * „steht“ meldet (moving: stop, nachdem es gefahren ist) oder die Laufzeit samt Reserve vorbei ist. Den
 * Ist-Stand zeigt die Oberfläche getrennt (srv).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hk_json.h"

#define HK_MAX_ROOMS 32
#define HK_MAX_DEVICES 160
#define HK_MAX_PROPS 6   /* Eigenschaften je Gerät (der größte Typ, energy, hat 6) */
#define HK_MAX_VALUES 6  /* erlaubte Werte einer Text-Eigenschaft */
#define HK_ID_LEN 8      /* "d1234" */
#define HK_NAME_LEN 40   /* UTF-8, wird gekürzt */
#define HK_HOLD_MS 1000  /* eigene Werte so lange halten (Protokoll Abschnitt 7) */
#define HK_TRAVEL_BLIND_MS 30000 /* Laufzeit ohne Angabe des Servers: Rollladen … */
#define HK_TRAVEL_DIM_MS 3000    /* … Dimmer */
#define HK_TRAVEL_RESERVE_MS 4000 /* so lange über die Laufzeit hinaus halten */
#define HK_SETTLE_MS 1000        /* Ziel genau erreicht: noch so lange halten, dann gilt der Serverwert */
#define HK_SETTLE_NEAR_MS 3000   /* nur nahe am Ziel oder unbestätigt (Echo des Befehls) */

typedef enum {
    HK_T_LIGHT,
    HK_T_SWITCH,
    HK_T_BLIND,
    HK_T_THERMOSTAT,
    HK_T_SCENE,
    HK_T_SENSOR,
    HK_T_ENERGY,
    HK_T_GAS,
    HK_T_WATER,
    HK_T_UNKNOWN,
} hk_type_t;

typedef enum {
    HK_K_ON,
    HK_K_BRIGHTNESS,
    HK_K_CT,
    HK_K_POSITION,
    HK_K_STOP,
    HK_K_TILT,
    HK_K_MOVING,
    HK_K_SETPOINT,
    HK_K_ACTUAL,
    HK_K_MODE,
    HK_K_HUMIDITY,
    HK_K_TRIGGER,
    HK_K_TEMPERATURE,
    HK_K_CONTACT,
    HK_K_MOTION,
    HK_K_CO2,
    HK_K_VOC,
    HK_K_AIR_QUALITY,
    HK_K_BATTERY_LOW,
    HK_K_PV,
    HK_K_LOAD,
    HK_K_GRID,
    HK_K_BATTERY_POWER,
    HK_K_BATTERY,
    HK_K_ENERGY_TOTAL, /* Zählerstände: Strom (kWh), Gas (m³ oder kWh), Wasser (l oder m³) */
    HK_K_GAS_TOTAL,
    HK_K_WATER_TOTAL,
    HK_K_COUNT,
    HK_K_NONE = -1,
} hk_key_t;

typedef enum { HK_V_NONE, HK_V_NULL, HK_V_BOOL, HK_V_NUM, HK_V_STR } hk_vkind_t;

typedef struct {
    uint8_t kind; /* hk_vkind_t; HK_V_NONE = noch kein Wert, HK_V_NULL = unbekannt (Gerät nicht erreichbar) */
    bool b;
    bool ack;     /* false = angefordert, vom Gerät noch nicht bestätigt (blasser zeigen) */
    float num;
    char str[16];
} hk_value_t;

typedef struct {
    hk_key_t key;
    bool w; /* schreibbar */
    bool has_min, has_max;
    float min, max, step; /* step 0 = keine Vorgabe */
    char unit[8];
    uint8_t nvalues;
    char values[HK_MAX_VALUES][16];
    hk_value_t srv;      /* letzter Wert vom Server */
    hk_value_t own;      /* eigener, noch gehaltener Wert */
    uint32_t hold_until; /* bis dahin gilt own (0 = nicht gehalten) */
    uint32_t settle_until; /* angekommen: own gilt nur noch bis dahin (0 = noch unterwegs) */
    uint32_t set_at;     /* Zeitpunkt der letzten eigenen Änderung (hk_model_take) */
    uint32_t travel_ms;  /* Laufzeit von min bis max (0 = sofort): Ziel halten, Ist-Stand animieren */
    bool moved;          /* seit dem Stellen hat das Gerät „fährt“ gemeldet */
} hk_prop_t;

typedef struct {
    char id[HK_ID_LEN];
    int8_t room; /* Index in rooms, -1 = kein Raum */
    hk_type_t type;
    char name[HK_NAME_LEN];
    uint8_t nprops;
    hk_prop_t props[HK_MAX_PROPS];
} hk_device_t;

typedef struct {
    char id[HK_ID_LEN];
    char name[HK_NAME_LEN];
    char icon[16];
} hk_room_t;

typedef struct {
    char rev[24];
    uint8_t nrooms;
    hk_room_t rooms[HK_MAX_ROOMS];
    uint16_t ndevices;
    hk_device_t devices[HK_MAX_DEVICES];
    uint16_t nfav;
    uint16_t fav[HK_MAX_DEVICES]; /* Indizes in devices */
    bool complete;                /* alle Teile eines geteilten Layouts da */
    uint8_t parts_seen, parts;
} hk_model_t;

/** Namen ↔ Aufzählungen (Protokoll Abschnitt 5). Unbekannt: HK_T_UNKNOWN bzw. HK_K_NONE. */
hk_type_t hk_type_from_str(const char *s);
const char *hk_type_str(hk_type_t t);
hk_key_t hk_key_from_str(const char *s);
const char *hk_key_str(hk_key_t k);

void hk_model_clear(hk_model_t *m);
/** Nachricht layout übernehmen (auch Teile: part/parts). false = unbrauchbar. Werte gehen verloren. */
bool hk_model_apply_layout(hk_model_t *m, const hk_jval_t *msg);
/** Feld vals einer snap- oder upd-Nachricht übernehmen; ack aus der Nachricht. Liefert die Zahl geänderter
 *  Serverwerte (auch solcher, die gerade ein eigener Wert verdeckt). */
int hk_model_apply_values(hk_model_t *m, const hk_jval_t *vals, bool ack, uint32_t now);
/** Stand src (Netz) nach dst (Oberfläche) übernehmen. Was in dst danach gestellt wurde und in src noch fehlt,
 *  bleibt erhalten; sonst ginge bei jeder Meldung die gerade gedrehte Raste verloren. */
void hk_model_take(hk_model_t *dst, const hk_model_t *src, uint32_t now);
/** Werte aller Geräte vergessen (z. B. nach einer neuen Verbindung, bevor snap kommt). */
void hk_model_forget_values(hk_model_t *m);

int hk_model_find_device(const hk_model_t *m, const char *id);
int hk_model_find_room(const hk_model_t *m, const char *id);
/** Eigenschaft key eines Geräts, sonst NULL. */
hk_prop_t *hk_device_prop(hk_device_t *d, hk_key_t key);
const hk_prop_t *hk_device_prop_c(const hk_device_t *d, hk_key_t key);

/** Angezeigter Wert: eigener während der Haltezeit, sonst der vom Server. */
const hk_value_t *hk_prop_value(const hk_prop_t *p, uint32_t now);
/** Haltezeit abgelaufen? Dann gilt wieder der Serverwert; true = Anzeige ändert sich. */
bool hk_prop_expire(hk_prop_t *p, uint32_t now);
/** Eigenen Wert setzen (sofort angezeigt, gehalten). Prüft Typ und Grenzen; false = nicht erlaubt. */
bool hk_prop_set_own(hk_prop_t *p, const hk_value_t *v, uint32_t now);
/** Gehaltene eigene Werte noch nicht ablaufen lassen (nach dem Wecken, solange die Verbindung fehlt). */
void hk_model_keep_own(hk_model_t *m, uint32_t now);
/** Alle eigenen Werte verwerfen: es gelten wieder die Serverwerte. */
void hk_model_drop_own(hk_model_t *m);
/** Gestellter Wert mit Laufzeit noch unterwegs (Ziel gehalten, Gerät noch nicht angekommen)? */
bool hk_prop_travelling(const hk_prop_t *p, uint32_t now);
/** Befehl abgelehnt: eigenen Wert verwerfen. */
void hk_prop_drop_own(hk_prop_t *p);

/** Wert auf Schrittweite und Grenzen bringen. */
float hk_prop_clamp(const hk_prop_t *p, float x);

/** Bequeme Konstruktoren */
hk_value_t hk_val_bool(bool b);
hk_value_t hk_val_num(float x);
hk_value_t hk_val_str(const char *s);
