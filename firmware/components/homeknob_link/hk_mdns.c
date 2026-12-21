/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_mdns.c – Server per mDNS finden (siehe hk_mdns.h).
 *
 * Ein DNS-Paket: 12 Byte Kopf, dann Fragen und Einträge. Namen bestehen aus Teilen mit Längenbyte
 * („\x09_homeknob\x04_tcp\x05local\0“) und dürfen auf frühere Stellen im Paket verweisen (zwei Byte,
 * oberste Bits 11). Gesucht sind PTR (Dienst → Instanz), SRV (Instanz → Port, Rechner) und A (Rechner →
 * IPv4-Adresse).
 */
#include "hk_mdns.h"

#include <stdio.h>
#include <string.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define T_A 1
#define T_PTR 12
#define T_TXT 16
#define T_SRV 33
#define MAX_RR 32

/* ------------------------------------------------------------------ Paket bauen */

static size_t put_name(uint8_t *p, size_t cap, const char *name)
{
    size_t n = 0;
    while (*name) {
        const char *dot = strchr(name, '.');
        size_t l = dot ? (size_t)(dot - name) : strlen(name);
        if (l == 0 || l > 63 || n + 1 + l + 1 > cap) return 0;
        p[n++] = (uint8_t)l;
        memcpy(p + n, name, l);
        n += l;
        name += l + (dot ? 1 : 0);
    }
    if (n + 1 > cap) return 0;
    p[n++] = 0;
    return n;
}

size_t hk_mdns_build_query(uint8_t *buf, size_t cap)
{
    if (cap < 12 + 4) return 0;
    memset(buf, 0, 12);
    buf[5] = 1; /* eine Frage */
    size_t n = put_name(buf + 12, cap - 12 - 4, HK_MDNS_SERVICE);
    if (!n) return 0;
    n += 12;
    buf[n++] = 0, buf[n++] = T_PTR; /* Typ PTR */
    buf[n++] = 0, buf[n++] = 1;     /* Klasse IN */
    return n;
}

/* ------------------------------------------------------------------ Paket lesen */

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

/* Namen ab off lesen (mit Verweisen); out in Kleinbuchstaben mit Punkten. Liefert die Stelle nach dem
 * Namen im Paket, 0 = kaputt. */
static size_t get_name(const uint8_t *pkt, size_t len, size_t off, char *out, size_t cap)
{
    size_t n = 0, next = 0;
    int jumps = 0;
    out[0] = 0;
    while (off < len) {
        uint8_t l = pkt[off];
        if (l == 0) {
            if (!next) next = off + 1;
            if (n && n < cap) out[n - 1] = 0; /* letzten Punkt entfernen */
            return next;
        }
        if ((l & 0xC0) == 0xC0) {
            if (off + 1 >= len || ++jumps > 16) return 0;
            if (!next) next = off + 2;
            off = (size_t)((l & 0x3F) << 8 | pkt[off + 1]);
            continue;
        }
        if (l & 0xC0 || off + 1 + l > len) return 0;
        for (size_t i = 0; i < l; i++) {
            char c = (char)pkt[off + 1 + i];
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            if (n + 2 < cap) out[n++] = c;
        }
        if (n + 1 < cap) out[n++] = '.';
        out[n < cap ? n : cap - 1] = 0;
        off += 1 + l;
    }
    return 0;
}

typedef struct {
    uint16_t type;
    char name[96];
    size_t data, dlen; /* Lage der Daten im Paket */
} rr_t;

bool hk_mdns_parse(const uint8_t *pkt, size_t len, uint32_t src_ip, hk_mdns_result_t *out)
{
    if (len < 12 || !(pkt[2] & 0x80)) return false; /* nur Antworten */
    unsigned qd = rd16(pkt + 4), total = rd16(pkt + 6) + rd16(pkt + 8) + rd16(pkt + 10);
    size_t off = 12;
    char tmp[96];
    for (unsigned i = 0; i < qd; i++) {
        off = get_name(pkt, len, off, tmp, sizeof tmp);
        if (!off || off + 4 > len) return false;
        off += 4;
    }
    static rr_t rr[MAX_RR];
    int n = 0;
    for (unsigned i = 0; i < total && n < MAX_RR; i++) {
        rr_t *r = &rr[n];
        off = get_name(pkt, len, off, r->name, sizeof r->name);
        if (!off || off + 10 > len) return false;
        r->type = rd16(pkt + off);
        r->dlen = rd16(pkt + off + 8);
        r->data = off + 10;
        if (r->data + r->dlen > len) return false;
        off = r->data + r->dlen;
        n++;
    }
    /* Dienst → Instanz */
    char inst[96] = "";
    for (int i = 0; i < n && !inst[0]; i++) {
        if (rr[i].type == T_PTR && !strcmp(rr[i].name, HK_MDNS_SERVICE)) {
            if (!get_name(pkt, len, rr[i].data, inst, sizeof inst)) inst[0] = 0;
        }
    }
    /* Instanz → Port und Rechner */
    char target[96] = "";
    int port = 0;
    for (int i = 0; i < n; i++) {
        if (rr[i].type != T_SRV || rr[i].dlen < 7) continue;
        if (inst[0] && strcmp(rr[i].name, inst)) continue;
        /* SRV ohne PTR nur, wenn er zu unserem Dienst gehört */
        size_t sl = strlen(rr[i].name), ml = strlen(HK_MDNS_SERVICE);
        if (!inst[0] && (sl <= ml || strcmp(rr[i].name + sl - ml, HK_MDNS_SERVICE))) continue;
        port = rd16(pkt + rr[i].data + 4);
        if (!get_name(pkt, len, rr[i].data + 6, target, sizeof target)) target[0] = 0;
        if (!inst[0]) snprintf(inst, sizeof inst, "%s", rr[i].name);
        break;
    }
    if (!port) return false;
    /* Rechner → Adresse; sonst der Absender */
    uint32_t ip = 0;
    for (int i = 0; i < n && !ip; i++) {
        if (rr[i].type == T_A && rr[i].dlen == 4 && (!target[0] || !strcmp(rr[i].name, target))) {
            memcpy(&ip, pkt + rr[i].data, 4);
        }
    }
    if (!ip) ip = src_ip;
    if (!ip) return false;
    const uint8_t *b = (const uint8_t *)&ip;
    snprintf(out->host, sizeof out->host, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    out->port = port;
    /* Kennung aus dem TXT-Eintrag der Instanz: Folge von Texten mit Längenbyte, gesucht "id=" */
    out->id[0] = 0;
    for (int i = 0; i < n; i++) {
        if (rr[i].type != T_TXT || strcmp(rr[i].name, inst)) continue;
        for (size_t at = rr[i].data, end = rr[i].data + rr[i].dlen; at < end;) {
            size_t sl = pkt[at];
            if (at + 1 + sl > end) break;
            if (sl > 3 && !memcmp(pkt + at + 1, "id=", 3)) {
                size_t il = sl - 3 < sizeof out->id - 1 ? sl - 3 : sizeof out->id - 1;
                memcpy(out->id, pkt + at + 4, il);
                out->id[il] = 0;
            }
            at += 1 + sl;
        }
    }
    /* Anzeigename: erster Teil des Instanznamens */
    const char *dot = strstr(inst, "._homeknob");
    size_t nl = dot ? (size_t)(dot - inst) : strlen(inst);
    if (nl >= sizeof out->name) nl = sizeof out->name - 1;
    memcpy(out->name, inst, nl);
    out->name[nl] = 0;
    return true;
}

/* ------------------------------------------------------------------ Netz */

static uint32_t ms_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

bool hk_mdns_find(hk_mdns_result_t *out, uint32_t timeout_ms, const char *prefer, const char *avoid_host, int avoid_port)
{
    const bool pick = prefer && prefer[0];
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return false;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef SO_REUSEPORT
    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one); /* 5353 teilen (am PC läuft schon ein Dienst) */
#endif
    struct sockaddr_in me = {.sin_family = AF_INET, .sin_port = htons(5353), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (bind(fd, (struct sockaddr *)&me, sizeof me) < 0) {
        /* 5353 belegt: von einem freien Port fragen; manche Dienste antworten dann direkt */
        me.sin_port = 0;
        bind(fd, (struct sockaddr *)&me, sizeof me);
    }
    struct ip_mreq mreq = {0};
    mreq.imr_multiaddr.s_addr = inet_addr("224.0.0.251");
    mreq.imr_interface.s_addr = htonl(INADDR_ANY);
    setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof mreq);
    unsigned char ttl = 255;
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);

    struct sockaddr_in group = {.sin_family = AF_INET, .sin_port = htons(5353)};
    group.sin_addr.s_addr = inet_addr("224.0.0.251");
    uint8_t q[64];
    size_t ql = hk_mdns_build_query(q, sizeof q);
    static uint8_t buf[1500];
    bool found = false, best = false;
    const uint32_t t0 = ms_now();
    uint32_t last_query = t0 - 10000;
    while (!best) {
        uint32_t now = ms_now();
        if (now - t0 >= timeout_ms) break;
        if (now - last_query >= 1000) { /* Frage jede Sekunde wiederholen (UDP kann verloren gehen) */
            sendto(fd, q, ql, 0, (struct sockaddr *)&group, sizeof group);
            last_query = now;
        }
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(fd, &rs);
        struct timeval tv = {.tv_sec = 0, .tv_usec = 200 * 1000};
        if (select(fd + 1, &rs, NULL, NULL, &tv) <= 0) continue;
        struct sockaddr_in from;
        socklen_t fl = sizeof from;
        ssize_t r = recvfrom(fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &fl);
        hk_mdns_result_t got;
        if (r <= 0 || !hk_mdns_parse(buf, (size_t)r, from.sin_addr.s_addr, &got)) continue;
        if (avoid_host && !strcmp(got.host, avoid_host) && got.port == avoid_port) continue;
        /* ohne Wunsch zählt der erste; mit Wunsch genau dieser, sonst bleibt der erste als Ersatz */
        best = !pick || !strcmp(got.id, prefer);
        if (!found || best) *out = got;
        found = true;
    }
    close(fd);
    return found;
}
