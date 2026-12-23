/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_task.h – Netz-Task von HomeKnob: hält die Verbindung zum Server und gibt der Oberfläche Kopien.
 *
 * Wie der Sonos-Task in SoKnob: Der Task besitzt Socket, Protokoll und Modell. Die Oberfläche holt sich in
 * ihrem poll() eine Kopie, aber nur, wenn sich etwas geändert hat (Zähler seq), und schickt Befehle über
 * eine Warteschlange. So muss die Oberfläche nie auf das Netz warten.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hk_link.h"

typedef struct {
    const char *knob_id; /* hk-<12 Hex-Ziffern> */
    const char *fw;      /* "homeknob 0.1.0" */
    const char *lang;    /* "de" */
    bool allow_write;    /* false = nur lesen: Befehle bleiben auf dem Knob (Simulator ohne --write) */
    /* gespeicherten Schlüssel laden/speichern (NVS bzw. Datei im Simulator) */
    bool (*load_key)(char *server, int server_len, char *key, int key_len);
    void (*save_key)(const char *server, const char *key);
} hk_task_config_t;

/** Zustand für die Oberfläche (klein, wird bei jeder Änderung kopiert). */
typedef struct {
    uint32_t seq;          /* ändert sich bei jeder Änderung dieses Zustands */
    uint32_t model_seq;    /* ändert sich, wenn Layout oder Werte sich ändern */
    uint32_t layout_seq;   /* ändert sich nur mit dem Layout */
    uint32_t show_seq;     /* Server bittet, show_room/show_dev zu zeigen */
    uint32_t unsent_seq;   /* Befehle nach dem Wecken mangels Verbindung verfallen */
    bool waiting;          /* geweckt, Verbindung kommt gleich: Befehle warten (sk_netwait.h) */
    uint32_t refused_seq;  /* ein Befehl wurde abgelehnt (refused) */
    hk_link_state_t state;
    bool connecting;       /* gerade beim Verbinden */
    bool configured;       /* Serveradresse eingetragen (sonst sucht der Task selbst, mDNS) */
    bool searching;        /* sucht den Server im Netz */
    bool found;            /* host/port stammen aus der Suche */
    uint16_t searches;     /* erfolglose Suchen seit dem Start (für einen Hinweis nach einer Weile) */
    char found_name[48];   /* Name des gefundenen Servers */
    bool write;            /* Server erlaubt Befehle (und allow_write) */
    char host[64];
    int port;
    char error[48];        /* letzter Verbindungsfehler, leer = keiner */
    bool foreign;          /* nur ein anderer Server gefunden, der neu koppeln will (Knob ist gekoppelt) */
    char name[HK_NAME_LEN]; /* Name des Knobs im Server */
    char label[48];        /* Anzeigename des Servers (welcome.label), leer = keiner */
    char code[8];          /* Kopplungscode */
    char show_room[HK_ID_LEN];
    char show_dev[HK_ID_LEN];
    bool show_wake;
    char refused[12];
} hk_status_t;

/** Millisekunden-Uhr des Tasks (monoton). Die Oberfläche fragt Werte mit derselben Uhr ab
 *  (hk_prop_value), damit Haltezeiten auf beiden Seiten gleich ablaufen. */
uint32_t hk_now_ms(void);

bool hk_task_start(const hk_task_config_t *cfg);
void hk_task_stop(void);

/** Serveradresse (Einstellung); leerer host = keiner. Verbindet neu. */
void hk_task_set_server(const char *host, int port);
/** Gerät wach (true) oder im Standby (false): im Standby wird die Verbindung geschlossen. */
void hk_task_set_active(bool on);
/** WLAN hat eine Adresse (Haken net_online). */
void hk_task_set_online(bool on);
/** Nach „abgewiesen“ oder „alte Version“ erneut versuchen (der Nutzer tippt). */
void hk_task_retry(void);
/** Gespeicherten Schlüssel vergessen und neu koppeln. */
void hk_task_forget_key(void);

/* Befehle (aus dem LVGL-Thread); false = Warteschlange voll */
bool hk_task_watch(const char *room_id, bool favorites);
bool hk_task_set(const char *dev_id, hk_key_t key, hk_value_t val);
bool hk_task_info(int battery, int charging, int rssi);
bool hk_task_event(const char *name, const char *val);

/** Zustand kopieren, wenn er sich seit last_seq geändert hat. */
bool hk_task_status(hk_status_t *out, uint32_t last_seq);
/** Modell kopieren, wenn es sich seit *seq geändert hat (dann *seq aktualisiert). Das Modell ist groß
 *  (~200 KB): nur bei Änderung aufrufen lassen, Ziel am besten im PSRAM. */
bool hk_task_model(hk_model_t *out, uint32_t *seq);
