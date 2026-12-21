/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_json.h – kleiner JSON-Leser und -Schreiber für das HomeKnob-Protokoll.
 *
 * Lesen: hk_json_parse() kopiert den Text einmal und baut daraus einen Baum (wie json.loads in Python,
 * nur ohne dict: Kinder als verkettete Liste). Zeichenketten werden dabei entschlüsselt (\n, \uXXXX →
 * UTF-8). Alles liegt in einem einzigen Speicherblock; hk_json_free() gibt ihn frei.
 *
 * Schreiben: hk_jw_t setzt eine Nachricht in einen festen Puffer zusammen und kümmert sich um Kommas
 * und das Maskieren von Zeichenketten. Läuft der Puffer über, ist hk_jw_ok() false.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum { HK_JNULL, HK_JBOOL, HK_JNUM, HK_JSTR, HK_JARR, HK_JOBJ } hk_jtype_t;

typedef struct hk_jval_s {
    hk_jtype_t type;
    const char *key;          /* Name im übergeordneten Objekt, sonst NULL */
    struct hk_jval_s *next;   /* nächstes Geschwister */
    struct hk_jval_s *child;  /* erstes Kind (Array, Objekt) */
    int count;                /* Zahl der Kinder */
    bool b;
    double num;
    const char *str;          /* HK_JSTR, mit 0 abgeschlossen */
} hk_jval_t;

typedef struct hk_json_s hk_json_t;

/** Liest len Bytes JSON. NULL bei Fehler (Syntax, zu tief verschachtelt, kein Speicher). */
hk_json_t *hk_json_parse(const char *text, size_t len);
void hk_json_free(hk_json_t *doc);
/** Wurzel des Dokuments. */
const hk_jval_t *hk_json_root(const hk_json_t *doc);

/** Wert zu key in einem Objekt, sonst NULL. */
const hk_jval_t *hk_jget(const hk_jval_t *obj, const char *key);
/** Zeichenkette, Zahl oder Wahrheitswert mit Ersatzwert, wenn der Wert fehlt oder anders getypt ist. */
const char *hk_jstr(const hk_jval_t *v, const char *def);
double hk_jnum(const hk_jval_t *v, double def);
bool hk_jbool(const hk_jval_t *v, bool def);
/** Kurzformen: Feld key eines Objekts. */
const char *hk_jget_str(const hk_jval_t *obj, const char *key, const char *def);
double hk_jget_num(const hk_jval_t *obj, const char *key, double def);
bool hk_jget_bool(const hk_jval_t *obj, const char *key, bool def);

/* ------------------------------------------------------------------ Schreiben */

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
    bool overflow;
    bool need_comma; /* vor dem nächsten Element ein Komma */
} hk_jw_t;

void hk_jw_init(hk_jw_t *w, char *buf, size_t cap);
void hk_jw_obj(hk_jw_t *w);   /* { */
void hk_jw_end_obj(hk_jw_t *w); /* } */
void hk_jw_arr(hk_jw_t *w);   /* [ */
void hk_jw_end_arr(hk_jw_t *w); /* ] */
void hk_jw_key(hk_jw_t *w, const char *key); /* "key": (danach genau ein Wert) */
void hk_jw_str(hk_jw_t *w, const char *s);
void hk_jw_num(hk_jw_t *w, double x);
void hk_jw_int(hk_jw_t *w, long x);
void hk_jw_bool(hk_jw_t *w, bool b);
void hk_jw_null(hk_jw_t *w);
/** Puffer ohne Überlauf gefüllt (mit 0 abgeschlossen). */
bool hk_jw_ok(const hk_jw_t *w);
