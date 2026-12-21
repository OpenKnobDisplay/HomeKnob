/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_mdns.h – den Server im lokalen Netz finden (mDNS, Dienst _homeknob._tcp.local).
 *
 * Der Adapter kündigt sich wie ein Netzwerkdrucker an. Der Knob schickt eine Frage an die Gruppe
 * 224.0.0.251:5353 und liest die Antworten: Name des Dienstes, Port (SRV) und Adresse (A). Nur IPv4, nur
 * Sockets (läuft am PC und mit lwIP auf dem Gerät); Bau und Auswertung der Pakete ohne Netz testbar.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HK_MDNS_SERVICE "_homeknob._tcp.local"

typedef struct {
    char host[48]; /* IPv4-Adresse als Text */
    int port;
    char name[64]; /* Name des Dienstes, z. B. "HomeKnob homeknob.0" */
    char id[48];   /* Kennung des Servers aus dem TXT-Eintrag (id=…), leer = keine */
} hk_mdns_result_t;

/** Sucht höchstens timeout_ms nach einem Server; true = gefunden. Ist prefer gesetzt (Kennung des Servers,
 *  mit dem der Knob gekoppelt ist), wartet die Suche bis zum Ende auf genau diesen und nimmt sonst den ersten,
 *  der geantwortet hat (mehrere Server im Netz, z. B. ein Testsystem). avoid_host/avoid_port: diesen Server
 *  übergehen (er wollte neu koppeln, obwohl der Knob gekoppelt ist); NULL = keinen. */
bool hk_mdns_find(hk_mdns_result_t *out, uint32_t timeout_ms, const char *prefer, const char *avoid_host, int avoid_port);

/** Frage nach HK_MDNS_SERVICE (PTR) in buf; liefert die Länge (0 = zu klein). */
size_t hk_mdns_build_query(uint8_t *buf, size_t cap);

/** Antwortpaket auswerten. src_ip: Absender (Netz-Reihenfolge), falls die Antwort keine Adresse nennt.
 *  true = Dienst mit Port gefunden. */
bool hk_mdns_parse(const uint8_t *pkt, size_t len, uint32_t src_ip, hk_mdns_result_t *out);
