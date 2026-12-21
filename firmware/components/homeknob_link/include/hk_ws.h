/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_ws.h – minimaler WebSocket-Client (RFC 6455) über gewöhnliche Sockets.
 *
 * Nur das, was HomeKnob braucht: ws:// (ohne TLS), Text-Rahmen senden und empfangen, ping/close des
 * Servers beantworten. Läuft gleich auf dem Mac (Simulator) und auf dem Gerät (lwIP). Ein Client gehört
 * einem einzigen Thread (dem Netz-Task).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define HK_WS_MAX_MSG (64 * 1024) /* größte Nachricht (Protokoll) */

typedef struct {
    int fd;
    char *rx;     /* Empfangspuffer: angefangene Rahmen */
    size_t rx_len;
    char *msg;    /* zusammengesetzte Nachricht (Fortsetzungsrahmen) */
    size_t msg_len;
    bool in_msg;
    unsigned rng;
} hk_ws_t;

/** Verbinden und Handschlag; timeout_ms für Verbindung und Antwort. false = fehlgeschlagen (err: Grund). */
bool hk_ws_connect(hk_ws_t *ws, const char *host, int port, const char *path, int timeout_ms, const char **err);
/** Text-Rahmen senden. false = Verbindung kaputt. */
bool hk_ws_send(hk_ws_t *ws, const char *text, size_t len);
/**
 * Bis zu wait_ms auf eine Nachricht warten. Ergebnis:
 *   > 0  eine Text-Nachricht, *out zeigt darauf (gültig bis zum nächsten Aufruf), Rückgabe = Länge + 1
 *     0  nichts angekommen
 *   < 0  Verbindung zu (Server hat geschlossen, Fehler)
 */
int hk_ws_recv(hk_ws_t *ws, int wait_ms, const char **out, size_t *len);
void hk_ws_close(hk_ws_t *ws);
bool hk_ws_open(const hk_ws_t *ws);
