/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/* test_mdns.c – Frage bauen und Antworten auswerten (ohne Netz) */
#include "hk_mdns.h"
#include "hk_test.h"

#include <string.h>

/* kleiner Baukasten für DNS-Pakete */
typedef struct {
    uint8_t b[512];
    size_t n;
} pkt_t;

static void u8(pkt_t *p, unsigned v) { p->b[p->n++] = (uint8_t)v; }
static void u16(pkt_t *p, unsigned v) { u8(p, v >> 8), u8(p, v & 0xFF); }
static void u32(pkt_t *p, unsigned long v) { u16(p, (unsigned)(v >> 16)), u16(p, (unsigned)(v & 0xFFFF)); }
static size_t name(pkt_t *p, const char *s) /* liefert die Stelle (für Verweise) */
{
    size_t at = p->n;
    while (*s) {
        const char *d = strchr(s, '.');
        size_t l = d ? (size_t)(d - s) : strlen(s);
        u8(p, (unsigned)l);
        memcpy(p->b + p->n, s, l);
        p->n += l;
        s += l + (d ? 1 : 0);
    }
    u8(p, 0);
    return at;
}
static void ptr(pkt_t *p, size_t at) { u16(p, 0xC000 | (unsigned)at); }
static void rr_head(pkt_t *p, unsigned type) { u16(p, type), u16(p, 0x8001), u32(p, 120); }

TEST(test_query)
{
    uint8_t q[64];
    size_t n = hk_mdns_build_query(q, sizeof q);
    CHECK_INT((int)n, 12 + 22 + 4);
    CHECK_INT(q[5], 1);
    CHECK(!memcmp(q + 12, "\x09_homeknob\x04_tcp\x05local\x00", 22));
    CHECK_INT(q[12 + 22 + 1], 12); /* PTR */
    CHECK_INT((int)hk_mdns_build_query(q, 20), 0);
}

/* Antwort wie vom Adapter: PTR, dazu SRV, TXT und A als Zusatz, Namen mit Verweisen */
TEST(test_answer)
{
    pkt_t p = {.n = 0};
    u16(&p, 0), u16(&p, 0x8400), u16(&p, 0), u16(&p, 1), u16(&p, 0), u16(&p, 3);
    size_t svc = name(&p, "_homeknob._tcp.local");
    rr_head(&p, 12);
    size_t len_at = p.n;
    u16(&p, 0);
    size_t inst = p.n;
    u8(&p, 19);
    memcpy(p.b + p.n, "HomeKnob homeknob.0", 19), p.n += 19;
    ptr(&p, svc);
    p.b[len_at + 1] = (uint8_t)(p.n - len_at - 2);
    /* SRV: Instanz → Port 8099, Rechner box.local */
    ptr(&p, inst), rr_head(&p, 33);
    len_at = p.n;
    u16(&p, 0), u16(&p, 0), u16(&p, 0), u16(&p, 8099);
    size_t host = name(&p, "box.local");
    p.b[len_at + 1] = (uint8_t)(p.n - len_at - 2);
    /* TXT */
    ptr(&p, inst), rr_head(&p, 16), u16(&p, 4 + 9), u8(&p, 3), u8(&p, 'v'), u8(&p, '='), u8(&p, '1');
    u8(&p, 8), memcpy(p.b + p.n, "id=srv-a", 8), p.n += 8;
    /* A: box.local → 192.0.2.10 */
    ptr(&p, host), rr_head(&p, 1), u16(&p, 4), u8(&p, 192), u8(&p, 0), u8(&p, 2), u8(&p, 10);

    hk_mdns_result_t r = {0};
    CHECK(hk_mdns_parse(p.b, p.n, 0, &r));
    CHECK_STR(r.host, "192.0.2.10");
    CHECK_INT(r.port, 8099);
    CHECK_STR(r.name, "homeknob homeknob.0"); /* Namen klein gelesen */
    CHECK_STR(r.id, "srv-a");

    /* kaputt gekürzt: nie lesen über das Ende */
    for (size_t cut = 0; cut < p.n; cut++) {
        hk_mdns_result_t x = {0};
        (void)hk_mdns_parse(p.b, cut, 0, &x);
    }
}

/* ohne A-Eintrag: Absender gilt; fremder Dienst wird übergangen */
TEST(test_fallback_and_foreign)
{
    pkt_t p = {.n = 0};
    u16(&p, 0), u16(&p, 0x8400), u16(&p, 0), u16(&p, 1), u16(&p, 0), u16(&p, 0);
    size_t inst = name(&p, "Drucker._ipp._tcp.local");
    rr_head(&p, 33), u16(&p, 6 + 7), u16(&p, 0), u16(&p, 0), u16(&p, 631);
    name(&p, "pr.local");
    hk_mdns_result_t r = {0};
    CHECK(!hk_mdns_parse(p.b, p.n, 0, &r));
    (void)inst;

    pkt_t q = {.n = 0};
    u16(&q, 0), u16(&q, 0x8400), u16(&q, 0), u16(&q, 1), u16(&q, 0), u16(&q, 0);
    name(&q, "HK._homeknob._tcp.local");
    rr_head(&q, 33), u16(&q, 6 + 8), u16(&q, 0), u16(&q, 0), u16(&q, 18099);
    name(&q, "x.local");
    uint8_t src[4] = {192, 0, 2, 77};
    uint32_t ip;
    memcpy(&ip, src, 4);
    CHECK(hk_mdns_parse(q.b, q.n, ip, &r));
    CHECK_STR(r.host, "192.0.2.77");
    CHECK_INT(r.port, 18099);
    CHECK_STR(r.name, "hk");
    CHECK_STR(r.id, ""); /* ohne TXT keine Kennung */

    q.b[2] = 0; /* Frage statt Antwort */
    CHECK(!hk_mdns_parse(q.b, q.n, ip, &r));
}

int main(void)
{
    RUN(test_query);
    RUN(test_answer);
    RUN(test_fallback_and_foreign);
    return TEST_RESULT();
}
