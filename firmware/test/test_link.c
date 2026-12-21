/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/* test_link.c – Protokollablauf mit einem Test-„Server“ (hk_link) */
#include <stdlib.h>

#include "hk_fixtures.h"
#include "hk_link.h"
#include "hk_test.h"

/* Was der Knob gesendet hat */
static char sent[32][256];
static int nsent;
static char saved_key[64], saved_server[64];

static bool fake_send(void *ctx, const char *text, size_t len)
{
    (void)ctx;
    if (nsent < 32 && len < sizeof sent[0]) memcpy(sent[nsent], text, len + 1), nsent++;
    return true;
}

static void fake_save(void *ctx, const char *server, const char *key)
{
    (void)ctx;
    snprintf(saved_server, sizeof saved_server, "%s", server);
    snprintf(saved_key, sizeof saved_key, "%s", key);
}

static const char *last(void) { return nsent ? sent[nsent - 1] : ""; }

static hk_model_t *M;
static hk_link_t L;

static int rx(const char *s, uint32_t now) { return hk_link_receive(&L, s, strlen(s), now); }

static void start(const char *key)
{
    hk_model_clear(M);
    nsent = 0;
    const hk_link_io_t io = {.send = fake_send, .save_key = fake_save};
    hk_link_init(&L, M, &io, "hk-0123456789ab", "homeknob 0.1.0", "de", key, "srv");
    hk_link_open(&L, 0);
}

TEST(koppelt_einen_neuen_knob)
{
    start("");
    CHECK_STR(last(), "{\"t\":\"hello\",\"v\":1,\"knob\":\"hk-0123456789ab\",\"fw\":\"homeknob 0.1.0\",\"lang\":\"de\"}");
    CHECK_INT(rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"iob-0\",\"status\":\"pair\",\"code\":\"482915\"}", 10),
              HK_EV_STATE);
    CHECK(L.state == HK_LINK_PAIRING);
    CHECK_STR(L.code, "482915");
    /* vor der Bestätigung keine Befehle */
    CHECK(!hk_link_set(&L, 0, HK_K_ON, hk_val_bool(true), 20));
    CHECK_INT(rx("{\"t\":\"paired\",\"key\":\"geheim\",\"name\":\"Knob 2\",\"write\":true}", 30), HK_EV_STATE);
    CHECK(L.state == HK_LINK_READY);
    CHECK_STR(saved_key, "geheim");
    CHECK_STR(saved_server, "iob-0");
    CHECK_STR(L.name, "Knob 2");
    CHECK_STR(last(), "{\"t\":\"watch\",\"room\":null,\"favorites\":true}");
}

TEST(meldet_sich_mit_schluessel_und_revision)
{
    start("geheim");
    CHECK(strstr(last(), "\"key\":\"geheim\"") != NULL);
    CHECK(strstr(last(), "\"rev\"") == NULL); /* noch kein Layout */
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"iob-0\",\"status\":\"ok\",\"name\":\"Knob\",\"write\":true,"
       "\"label\":\"ioBroker · homeknob.0\"}",
       0);
    CHECK(strcmp(L.label, "ioBroker · homeknob.0") == 0);
    CHECK_INT(rx(LAYOUT, 0), HK_EV_LAYOUT | HK_EV_VALUES);
    CHECK_INT(rx(SNAP, 0), HK_EV_VALUES);
    hk_link_closed(&L);
    CHECK(L.state == HK_LINK_OFF);
    hk_link_open(&L, 100);
    CHECK(strstr(last(), "\"rev\":\"b7c2e1\"") != NULL);
}

TEST(koppelt_nicht_mit_fremdem_server)
{
    start("geheim"); /* gekoppelt mit "srv" */
    int ev = rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"test-1\",\"status\":\"pair\",\"code\":\"111222\"}", 0);
    CHECK_INT(ev, HK_EV_STATE | HK_EV_DROP);
    CHECK(L.foreign);
    CHECK(L.state != HK_LINK_PAIRING);
    CHECK_STR(L.server, "srv"); /* Schlüssel und Server bleiben */
    CHECK_STR(L.key, "geheim");
    /* derselbe Server darf neu koppeln (er kennt den Knob nicht mehr) */
    start("geheim");
    CHECK_INT(rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"srv\",\"status\":\"pair\",\"code\":\"333444\"}", 0), HK_EV_STATE);
    CHECK(L.state == HK_LINK_PAIRING && !L.foreign);
}

TEST(merkt_neue_kennung_des_servers)
{
    saved_server[0] = 0;
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"srv-neu\",\"status\":\"ok\"}", 0);
    CHECK(L.state == HK_LINK_READY);
    CHECK_STR(saved_server, "srv-neu");
    CHECK_STR(saved_key, "geheim");
}

TEST(meldet_den_raum)
{
    start("geheim");
    hk_link_watch(&L, "r1", false); /* noch nicht angenommen: nur merken */
    CHECK(strstr(last(), "hello") != NULL);
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\"}", 0);
    CHECK_STR(last(), "{\"t\":\"watch\",\"room\":\"r1\",\"favorites\":false}");
}

TEST(sendet_befehle_gebremst_und_zeigt_sie_sofort)
{
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\",\"write\":true}", 0);
    rx(LAYOUT, 0);
    rx(SNAP, 0);
    int n0 = nsent;
    CHECK(hk_link_set(&L, 0, HK_K_BRIGHTNESS, hk_val_num(61.4f), 1000));
    CHECK_STR(last(), "{\"t\":\"set\",\"n\":1,\"dev\":\"d17\",\"key\":\"brightness\",\"val\":61}");
    /* schnell weitergedreht: zurückgehalten, der neueste Wert gewinnt */
    CHECK(hk_link_set(&L, 0, HK_K_BRIGHTNESS, hk_val_num(62), 1030));
    CHECK(hk_link_set(&L, 0, HK_K_BRIGHTNESS, hk_val_num(63), 1060));
    CHECK_INT(nsent, n0 + 1);
    CHECK(hk_prop_value(hk_device_prop(&M->devices[0], HK_K_BRIGHTNESS), 1060)->num == 63);
    hk_link_tick(&L, 1090);
    CHECK_INT(nsent, n0 + 1);
    hk_link_tick(&L, 1100);
    CHECK_STR(last(), "{\"t\":\"set\",\"n\":2,\"dev\":\"d17\",\"key\":\"brightness\",\"val\":63}");
    /* Taste: immer sofort, Wert true */
    CHECK(hk_link_set(&L, 1, HK_K_STOP, hk_val_bool(false), 1101));
    CHECK_STR(last(), "{\"t\":\"set\",\"n\":3,\"dev\":\"d18\",\"key\":\"stop\",\"val\":true}");
    /* nicht schreibbar / außerhalb */
    CHECK(!hk_link_set(&L, 2, HK_K_ACTUAL, hk_val_num(20), 1200));
    CHECK(!hk_link_set(&L, 9, HK_K_ON, hk_val_bool(true), 1200));
    CHECK(!hk_link_set(&L, 2, HK_K_MODE, hk_val_str("boost"), 1200));
}

TEST(nimmt_abgelehnte_befehle_zurueck)
{
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\",\"write\":true}", 0);
    rx(LAYOUT, 0);
    rx(SNAP, 0);
    hk_link_set(&L, 0, HK_K_ON, hk_val_bool(false), 500);
    hk_prop_t *on = hk_device_prop(&M->devices[0], HK_K_ON);
    CHECK(!hk_prop_value(on, 500)->b);
    int ev = rx("{\"t\":\"res\",\"n\":1,\"ok\":false,\"err\":\"readonly\"}", 600);
    CHECK(ev & HK_EV_REFUSED);
    CHECK(ev & HK_EV_VALUES);
    CHECK_STR(L.refused_err, "readonly");
    CHECK(hk_prop_value(on, 600)->b); /* wieder der Serverwert */
    CHECK_INT(rx("{\"t\":\"res\",\"n\":1,\"ok\":true}", 700), 0);
}

TEST(nur_lesen_sendet_nichts)
{
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\",\"write\":false}", 0);
    rx(LAYOUT, 0);
    int n0 = nsent;
    CHECK(!hk_link_set(&L, 0, HK_K_ON, hk_val_bool(true), 10));
    CHECK_INT(nsent, n0);
}

TEST(haelt_die_verbindung_am_leben)
{
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\"}", 0);
    int n0 = nsent;
    CHECK_INT(hk_link_tick(&L, 19999), 0);
    CHECK_INT(nsent, n0);
    hk_link_tick(&L, 20000);
    CHECK_STR(last(), "{\"t\":\"ping\"}");
    CHECK_INT(hk_link_tick(&L, 29999), 0);
    CHECK_INT(hk_link_tick(&L, 30000), HK_EV_DROP); /* kein pong */
    /* mit pong weiter */
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\"}", 0);
    hk_link_tick(&L, 20000);
    rx("{\"t\":\"pong\"}", 20050);
    CHECK_INT(hk_link_tick(&L, 30000), 0);
    /* ping vom Server beantworten */
    rx("{\"t\":\"ping\"}", 30001);
    CHECK_STR(last(), "{\"t\":\"pong\"}");
}

TEST(abgewiesen_und_alte_version)
{
    start("falsch");
    CHECK_INT(rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"rejected\"}", 0), HK_EV_STATE | HK_EV_DROP);
    CHECK(L.state == HK_LINK_REJECTED);
    hk_link_closed(&L);
    CHECK(L.state == HK_LINK_REJECTED); /* bleibt, bis der Nutzer neu verbindet */
    start("");
    CHECK(rx("{\"t\":\"welcome\",\"v\":2,\"server\":\"s\",\"status\":\"ok\"}", 0) & HK_EV_DROP);
    CHECK(L.state == HK_LINK_VERSION);
}

TEST(zeigt_auf_wunsch_einen_raum)
{
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\"}", 0);
    CHECK_INT(rx("{\"t\":\"show\",\"room\":\"r2\",\"wake\":true}", 0), HK_EV_SHOW);
    CHECK_STR(L.show_room, "r2");
    CHECK(L.show_wake);
    /* Unbekanntes und Kaputtes stört nicht */
    CHECK_INT(rx("{\"t\":\"neu\"}", 0), 0);
    CHECK_INT(rx("kaputt", 0), 0);
}

TEST(meldet_akku_und_eingaben)
{
    start("geheim");
    rx("{\"t\":\"welcome\",\"v\":1,\"server\":\"s\",\"status\":\"ok\"}", 0);
    hk_link_info(&L, 78, 0, -61);
    CHECK_STR(last(), "{\"t\":\"info\",\"battery\":78,\"charging\":false,\"rssi\":-61,\"fw\":\"homeknob 0.1.0\"}");
    hk_link_event(&L, "button", "double");
    CHECK_STR(last(), "{\"t\":\"event\",\"name\":\"button\",\"val\":\"double\"}");
}

int main(void)
{
    M = calloc(1, sizeof *M);
    RUN(koppelt_einen_neuen_knob);
    RUN(meldet_sich_mit_schluessel_und_revision);
    RUN(koppelt_nicht_mit_fremdem_server);
    RUN(merkt_neue_kennung_des_servers);
    RUN(meldet_den_raum);
    RUN(sendet_befehle_gebremst_und_zeigt_sie_sofort);
    RUN(nimmt_abgelehnte_befehle_zurueck);
    RUN(nur_lesen_sendet_nichts);
    RUN(haelt_die_verbindung_am_leben);
    RUN(abgewiesen_und_alte_version);
    RUN(zeigt_auf_wunsch_einen_raum);
    RUN(meldet_akku_und_eingaben);
    free(M);
    return TEST_RESULT();
}
