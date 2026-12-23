/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_link.h – Ablauf des HomeKnob-Protokolls auf der Knob-Seite, ohne Netz.
 *
 * hk_link kennt die Nachrichten und ihre Reihenfolge (hello → welcome → layout → watch → snap/upd …),
 * aber keine Sockets: Gesendet wird über io.send, Empfangenes kommt über hk_link_receive() herein. So lässt
 * sich der ganze Ablauf auf dem PC mit einem Test-„Server“ prüfen. Den Socket (WebSocket) betreibt der
 * Netz-Task (hk_task).
 *
 * Alle Aufrufe aus einem Thread (dem Netz-Task). now ist eine Millisekunden-Uhr, die überlaufen darf.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hk_model.h"

#define HK_PROTOCOL_VERSION 1
#define HK_PING_MS 20000     /* ping im Ruhezustand */
#define HK_PONG_WAIT_MS 10000 /* ohne pong so lange: neu verbinden */
#define HK_SET_GAP_MS 100    /* höchstens ein set je Eigenschaft in dieser Zeit (Protokoll 4.6) */
#define HK_KEY_LEN 64
#define HK_SERVER_LEN 48

typedef enum {
    HK_LINK_OFF,      /* keine Verbindung */
    HK_LINK_HELLO,    /* verbunden, wartet auf welcome */
    HK_LINK_PAIRING,  /* Code wird gezeigt, wartet auf Bestätigung im Server */
    HK_LINK_READY,    /* angenommen */
    HK_LINK_REJECTED, /* gesperrt oder falscher Schlüssel: nicht selbst neu verbinden */
    HK_LINK_VERSION,  /* keine gemeinsame Protokollversion: „Bitte aktualisieren“ */
} hk_link_state_t;

/* Ereignisse für die Oberfläche (Bitmaske) */
enum {
    HK_EV_STATE = 1 << 0,  /* state, name, code oder write geändert */
    HK_EV_LAYOUT = 1 << 1, /* neues Layout (Räume, Geräte) */
    HK_EV_VALUES = 1 << 2, /* angezeigte Werte geändert */
    HK_EV_SHOW = 1 << 3,   /* Server bittet, einen Raum/ein Gerät zu zeigen (show_*) */
    HK_EV_REFUSED = 1 << 4, /* ein Befehl wurde abgelehnt (refused_err) */
    HK_EV_DROP = 1 << 5,   /* Verbindung abbauen und neu aufbauen (kein pong, Protokollfehler) */
};

typedef struct {
    /* einen Text-Rahmen senden; false = Verbindung kaputt */
    bool (*send)(void *ctx, const char *text, size_t len);
    /* Schlüssel aus dem Koppeln dauerhaft speichern (NVS) */
    void (*save_key)(void *ctx, const char *server, const char *key);
    void *ctx;
} hk_link_io_t;

typedef struct {
    int16_t dev;
    int8_t key;
    hk_value_t val;
    uint32_t sent; /* Zeit des letzten Sendens dieser Eigenschaft */
    bool waiting;  /* neuer Wert liegt noch zurück (HK_SET_GAP_MS) */
    int n;         /* Nummer des letzten set */
} hk_link_slot_t;

typedef struct {
    hk_link_io_t io;
    hk_model_t *model;

    /* eigene Angaben */
    char knob[20];
    char fw[32];
    char lang[4];
    char key[HK_KEY_LEN];
    char server[HK_SERVER_LEN]; /* Server, zu dem der Schlüssel gehört */

    /* vom Server */
    hk_link_state_t state;
    char name[HK_NAME_LEN];
    char label[48]; /* Anzeigename des Servers, z. B. „ioBroker · homeknob.0“ (optional) */
    char code[8];
    bool synced;           /* seit dem Verbinden alle Werte bekommen (snap) */
    bool write;
    bool foreign; /* ein anderer Server wollte koppeln, obwohl ein Schlüssel da ist: weiter suchen */

    /* was gezeigt wird (für watch, auch nach neuer Verbindung) */
    char watch_room[HK_ID_LEN];
    bool watch_fav;

    /* letzte Bitte show */
    char show_room[HK_ID_LEN];
    char show_dev[HK_ID_LEN];
    bool show_wake;

    char refused_err[12];

    uint32_t last_rx, last_ping;
    bool ping_out;
    int next_n;
    hk_link_slot_t slots[16]; /* zuletzt gestellte Eigenschaften */
} hk_link_t;

/** Vorbereiten. key/server = gespeicherter Schlüssel (leer = noch nicht gekoppelt). */
void hk_link_init(hk_link_t *l, hk_model_t *model, const hk_link_io_t *io, const char *knob_id, const char *fw,
                  const char *lang, const char *key, const char *server);
/** WebSocket ist offen: hello senden. */
void hk_link_open(hk_link_t *l, uint32_t now);
/** WebSocket ist zu. */
void hk_link_closed(hk_link_t *l);
/** Ein Text-Rahmen kam an; liefert HK_EV_*. */
int hk_link_receive(hk_link_t *l, const char *text, size_t len, uint32_t now);
/** Regelmäßig aufrufen (z. B. alle 50 ms): ping, zurückgehaltene set, Haltezeiten; liefert HK_EV_*. */
int hk_link_tick(hk_link_t *l, uint32_t now);

/** Angezeigten Raum melden (NULL = keiner) und ob Favoriten sichtbar sind. */
void hk_link_watch(hk_link_t *l, const char *room_id, bool favorites);
/** Eigenschaft eines Geräts stellen. Zeigt den Wert sofort (hk_model). false = nicht erlaubt (nur lesen,
 *  Grenzen, nicht verbunden). */
bool hk_link_set(hk_link_t *l, int dev, hk_key_t key, hk_value_t val, uint32_t now);
/** Zustand des Geräts melden (Akku, Laden, WLAN); negative Werte werden weggelassen. */
void hk_link_info(hk_link_t *l, int battery, int charging, int rssi);
/** Eingabe am Knob für Skripte melden (z. B. "button", "double"). */
void hk_link_event(hk_link_t *l, const char *name, const char *val);

const char *hk_link_state_str(hk_link_state_t s);
