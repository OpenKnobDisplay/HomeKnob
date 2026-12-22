/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_priv.h – gemeinsamer Zustand der Oberfläche von HomeKnob (nur innerhalb von homeknob_ui).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hk_model.h"
#include "hk_task.h"
#include "ui_core.h"

typedef enum { HK_SCR_ROOM, HK_SCR_DEVICE, HK_SCR_SETTINGS } hk_screen_t;

#define HK_PAGE_FAV (-1) /* Seite „Favoriten“ statt eines Raums */
#define HK_MAX_PAGES (HK_MAX_ROOMS + 1)

typedef struct {
    hk_model_t *m; /* Kopie für die Oberfläche (PSRAM) */
    uint32_t mseq;
    hk_status_t st;
    bool demo;

    /* Seiten: Favoriten (falls vorhanden), dann die Räume in der Reihenfolge des Servers */
    int npages;
    int8_t page_room[HK_MAX_PAGES]; /* Raumindex oder HK_PAGE_FAV */
    int page;
    char page_id[HK_ID_LEN]; /* Raum der Seite (bleibt über ein neues Layout hinweg) */

    hk_screen_t screen;
    int dev;   /* geöffnetes Gerät (Index in m->devices) */
    bool dirty;
    int fav_grid; /* Einstellung: Favoriten als Übersicht (Symbole) statt als Liste */
} hk_ui_t;

extern hk_ui_t hk;

/* hk_app.c */
uint32_t hk_ui_now(void);
/** Geräte der Seite (Indizes), höchstens max; liefert die Anzahl. */
int hk_ui_page_devices(int page, uint16_t *out, int max);
const char *hk_ui_page_title(int page);
/** Eigenschaft stellen: sofort anzeigen, an den Server schicken (Demo: nur lokal). */
bool hk_ui_set(int dev, hk_key_t key, hk_value_t v);
/** Angezeigter Wert (eigener während der Haltezeit) */
const hk_value_t *hk_ui_val(int dev, hk_key_t key);
bool hk_ui_writable(int dev, hk_key_t key);
/** Gestellter Wert mit Laufzeit unterwegs? 0 = nein, sonst Richtung (+1 hoch, -1 runter); actual = letzter
 *  gemeldeter Ist-Stand, travel_ms = Laufzeit über den ganzen Bereich (beide dürfen NULL sein). */
int hk_ui_travel(int dev, hk_key_t key, float *actual, uint32_t *travel_ms);
/** Gerät „an“ (Licht/Schalter an, Rollladen offen …) für Farbe und Symbol */
bool hk_ui_dev_active(int dev);
/** Kurztext zum Zustand („60 %“, „Aus“, „21,5 °C“) */
void hk_ui_dev_state(int dev, char *buf, int cap);
/** Gezeigten Raum merken (Einstellung) und dem Server melden */
void hk_ui_remember_page(void);
/** Einträge der App für die Einstellungen (Server, Neu koppeln) */
const ui_opt_t *hk_app_opts(int *n);
/** Farbe eines Gerätetyps */
lv_color_t hk_type_color(hk_type_t t);
/** Zahl mit Dezimalkomma */
void hk_fmt_num(char *buf, int cap, float x, int decimals);
void hk_fmt_meter(char *buf, int cap, float x); /* Zählerstand: „1234“, „12 345“ */
bool hk_key_is_meter(hk_key_t k);
hk_key_t hk_ui_energy_key(int dev); /* Hauptwert eines Energiegeräts: Solar, sonst Verbrauch, Netz, Speicher, Zähler */

/* hk_glass.c: Glas-Hintergründe je Gerätetyp (einmal gerechnet) */
void hk_glass_init(void);
void hk_glass_use(bool on);      /* App vorn: eigene Quelle setzen, sonst lösen */
#define HK_TINT_SETTINGS ((hk_type_t)(HK_T_UNKNOWN + 1)) /* eigener Hintergrund der Einstellungen */
void hk_glass_tint(hk_type_t t); /* Farbe der Glasflächen und des Hintergrunds (HK_T_UNKNOWN = neutral) */
hk_type_t hk_glass_tint_type(void);
/** Frost einer Farbe (für fertige Glasflächen je Typ), NULL = kein Speicher */
const uint8_t *hk_glass_frost(hk_type_t t);
/** Im Leerlauf aufrufen: rechnet die nächste noch fehlende Farbe vorab; true = alle fertig */
bool hk_glass_warm(void);
/** Fertiger Menühintergrund eines Typs (RGB565, Vollbild), NULL = kein Speicher */
const lv_image_dsc_t *hk_glass_backdrop(hk_type_t t);

/* hk_icons.c: gezeichnete Symbole */
lv_obj_t *hk_icon_create(lv_obj_t *parent, int32_t size);
void hk_icon_set(lv_obj_t *icon, hk_type_t type, lv_color_t color, bool active);

/* hk_nav.c */
void hk_nav_create(lv_obj_t *parent);
void hk_nav_start(void); /* sofort zur ersten Seite: Übersicht bzw. Favoriten, ohne Favoriten der erste Raum */
void hk_nav_tick(uint32_t now, float dt);
void hk_nav_detent(int n, uint32_t dt_ms);
void hk_nav_key(int key);
void hk_nav_tap(int x, int y);
void hk_nav_long_press(int x, int y);
void hk_nav_show(bool on);
void hk_nav_home(bool silently);
bool hk_nav_at_home(void);
void hk_nav_layout_changed(void);
void hk_nav_open_device(int dev);
void hk_nav_back(void);
void hk_nav_page(int delta);
/** Seiten für die Punkte der Kopfzeile: Räume (und Favoriten), dazu die Einstellungen (eigenständig) */
int hk_nav_pages(void);
void hk_nav_open_settings(void);
float hk_nav_warm(void); /* ein Schritt Vorabrechnen, liefert den Fortschritt (ui_module_t.warm) */
bool hk_nav_sliding(void); /* Blättern zwischen Seiten läuft */

/* scr_settings.c (nur eigenständig, nicht in KnobOS) */
void hk_scr_settings_create(lv_obj_t *parent);
bool hk_scr_settings_available(void);
lv_obj_t *hk_scr_settings_obj(void); /* Behälter der Seite (Blättern), NULL in KnobOS */
void hk_scr_settings_render(uint32_t now, float dt, bool on);
void hk_scr_settings_tap(int y);
void hk_scr_settings_turn(int step);
bool hk_scr_settings_warm(void); /* Leerlauf: Seite einmal vorab zeichnen (Schriften, Glas); true = fertig */

/* scr_link.c */
void hk_scr_link_wake(void);       /* nach dem Aufwecken: Verbinden braucht kurz, noch keinen Hinweis zeigen */
void hk_scr_link_render_off(void); /* Einstellungen offen: Ansicht und Hinweis ausblenden */

/* scr_room.c */
void hk_scr_room_create(lv_obj_t *parent);
void hk_scr_room_render(uint32_t now, float dt, bool shown);
void hk_scr_room_turn(int n);
void hk_scr_room_swipe(int dir); /* hoch/runter gewischt: Liste ein Gerät, Übersicht eine Tafel weiter (dir ±1) */
/** Liste folgt dem Finger: dy = Weg in px seit dem Aufsetzen, take = weit genug für das Nachbargerät */
void hk_scr_room_drag(int32_t dy, bool take);
bool hk_scr_room_dragging(void);
void hk_scr_room_drag_end(void); /* losgelassen oder abgebrochen: gleitet auf die Auswahl */
void hk_scr_room_tap(int x, int y);
void hk_scr_room_long_press(int x, int y);
int hk_scr_room_selected(void); /* Gerät unter der Auswahl, -1 = keins */
/** Nachbar eines Geräts in der Liste des Raums (dir ±1, ohne Szenen: die haben keine Ansicht), -1 = keiner */
int hk_scr_room_neighbor(int dev, int dir);
void hk_scr_room_select(int dev); /* Auswahl der Liste ohne Gleiten auf dieses Gerät */
/** Im Leerlauf: nächste Glaskarte vorab rechnen; true = alle fertig */
bool hk_scr_room_warm(void);

/* scr_device.c */
void hk_scr_device_create(lv_obj_t *parent);
void hk_scr_device_render(uint32_t now, float dt, bool shown);
void hk_scr_device_turn(int n, uint32_t dt_ms);
void hk_scr_device_tap(int x, int y);
bool hk_scr_device_warm(void); /* Leerlauf: nächste Glasscheibe vorab rechnen; true = alle fertig */

/* scr_link.c: Verbindung, Koppeln (liegt über den Screens, solange nicht verbunden) */
void hk_scr_link_create(lv_obj_t *parent);
bool hk_scr_link_render(uint32_t now); /* true = sichtbar (verdeckt die Screens) */
void hk_scr_link_tap(int x, int y);
bool hk_scr_link_waiting(void); /* sucht, verbindet oder koppelt sichtbar: Display hell lassen */

/* scr_overview.c: Favoriten als Symbole (Teil der Raumseite) */
void hk_scr_overview_create(lv_obj_t *parent);
void hk_scr_overview_hide(void);
/** Zeigt die Tafel mit der Auswahl sel; Treffer eines Geräts: hit0 + Nummer in devs */
void hk_scr_overview_render(const uint16_t *devs, int n, int sel, int hit0, float dt);
bool hk_scr_overview_warm(void); /* nächste Glas-Kachel vorab rechnen; true = alle fertig */

int hk_scr_overview_panels(int n);
int hk_scr_overview_panel_size(void);
