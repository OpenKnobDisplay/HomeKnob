/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/* test_model.c – Räume, Geräte, Werte und Haltezeit (hk_model) */
#include <stdlib.h>

#include "hk_fixtures.h"
#include "hk_model.h"
#include "hk_test.h"

static hk_model_t *M;

static void apply(const char *text, bool layout, bool ack, uint32_t now)
{
    hk_json_t *d = hk_json_parse(text, strlen(text));
    const hk_jval_t *r = hk_json_root(d);
    if (layout) CHECK(hk_model_apply_layout(M, r));
    else hk_model_apply_values(M, hk_jget(r, "vals"), ack, now);
    hk_json_free(d);
}

TEST(liest_das_layout)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    CHECK(M->complete);
    CHECK_STR(M->rev, "b7c2e1");
    CHECK_INT(M->nrooms, 2);
    CHECK_STR(M->rooms[0].icon, "sofa");
    CHECK_INT(M->ndevices, 4); /* unbekannter Typ fällt weg */
    const hk_device_t *d19 = &M->devices[hk_model_find_device(M, "d19")];
    CHECK_STR(d19->name, "Heizkörper");
    CHECK_INT(d19->room, 1);
    CHECK_INT(d19->nprops, 3); /* unbekannte Eigenschaft fällt weg */
    const hk_prop_t *sp = hk_device_prop_c(d19, HK_K_SETPOINT);
    CHECK(sp && sp->w && sp->has_min && sp->min == 5 && sp->max == 30 && sp->step == 0.5f);
    CHECK_STR(sp->unit, "°C");
    const hk_prop_t *mode = hk_device_prop_c(d19, HK_K_MODE);
    CHECK_INT(mode->nvalues, 3);
    CHECK_STR(mode->values[1], "eco");
    CHECK_INT(M->devices[hk_model_find_device(M, "d20")].room, -1);
    CHECK_INT(M->nfav, 2); /* d99 gibt es nicht */
    CHECK_STR(M->devices[M->fav[1]].id, "d20");
}

TEST(setzt_geteilte_layouts_zusammen)
{
    hk_model_clear(M);
    const char *p1 = "{\"t\":\"layout\",\"rev\":\"x\",\"part\":1,\"parts\":2,\"favorites\":[],"
                     "\"rooms\":[{\"id\":\"r1\",\"name\":\"A\"}],\"devices\":[{\"id\":\"d1\",\"room\":\"r1\","
                     "\"type\":\"switch\",\"name\":\"S\",\"props\":{\"on\":{\"w\":true}}}]}";
    const char *p2 = "{\"t\":\"layout\",\"rev\":\"x\",\"part\":2,\"parts\":2,"
                     "\"rooms\":[{\"id\":\"r2\",\"name\":\"B\"}],\"devices\":[{\"id\":\"d2\",\"room\":\"r2\","
                     "\"type\":\"switch\",\"name\":\"T\",\"props\":{\"on\":{}}}]}";
    apply(p1, true, true, 0);
    CHECK(!M->complete);
    apply(p2, true, true, 0);
    CHECK(M->complete);
    CHECK_INT(M->nrooms, 2);
    CHECK_INT(M->ndevices, 2);
    CHECK_INT(M->devices[1].room, 1);
}

TEST(uebernimmt_werte)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    apply(SNAP, false, true, 0);
    hk_device_t *d17 = &M->devices[hk_model_find_device(M, "d17")];
    const hk_value_t *b = hk_prop_value(hk_device_prop(d17, HK_K_BRIGHTNESS), 0);
    CHECK(b->kind == HK_V_NUM && b->num == 60 && b->ack);
    hk_device_t *d19 = &M->devices[hk_model_find_device(M, "d19")];
    CHECK_STR(hk_prop_value(hk_device_prop(d19, HK_K_MODE), 0)->str, "auto");
    /* unbestätigt und unbekannt */
    apply("{\"vals\":{\"d18\":{\"position\":40}}}", false, false, 0);
    const hk_value_t *pos = hk_prop_value(hk_device_prop(&M->devices[1], HK_K_POSITION), 0);
    CHECK(pos->num == 40 && !pos->ack);
    apply("{\"vals\":{\"d17\":{\"on\":null}}}", false, true, 0);
    CHECK(hk_prop_value(hk_device_prop(d17, HK_K_ON), 0)->kind == HK_V_NULL);
    hk_model_forget_values(M);
    CHECK(hk_prop_value(hk_device_prop(d17, HK_K_BRIGHTNESS), 0)->kind == HK_V_NONE);
}

TEST(haelt_eigene_werte)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    apply(SNAP, false, true, 0);
    hk_prop_t *b = hk_device_prop(&M->devices[0], HK_K_BRIGHTNESS);
    hk_value_t v = hk_val_num(80);
    CHECK(hk_prop_set_own(b, &v, 1000));
    CHECK(hk_prop_value(b, 1000)->num == 80);
    /* Server meldet währenddessen etwas anderes: angezeigt bleibt der eigene Wert */
    apply("{\"vals\":{\"d17\":{\"brightness\":65}}}", false, true, 1500);
    CHECK(hk_prop_value(b, 1500)->num == 80);
    /* Dimmer hat eine Laufzeit: 65 ist ein Zwischenstand, das Ziel bleibt bis Laufzeit + Reserve */
    CHECK(hk_prop_travelling(b, 2000));
    CHECK(!hk_prop_expire(b, 2000));
    CHECK(!hk_prop_expire(b, 1000 + HK_TRAVEL_DIM_MS + HK_TRAVEL_RESERVE_MS - 1));
    /* danach gilt der Serverwert */
    CHECK(hk_prop_expire(b, 1000 + HK_TRAVEL_DIM_MS + HK_TRAVEL_RESERVE_MS));
    CHECK(hk_prop_value(b, 9000)->num == 65);
    /* Grenzen, nur lesen, Wertliste */
    v = hk_val_num(120);
    CHECK(!hk_prop_set_own(b, &v, 3000));
    hk_device_t *d19 = &M->devices[2];
    v = hk_val_num(20);
    CHECK(!hk_prop_set_own(hk_device_prop(d19, HK_K_ACTUAL), &v, 0));
    v = hk_val_str("boost");
    CHECK(!hk_prop_set_own(hk_device_prop(d19, HK_K_MODE), &v, 0));
    v = hk_val_str("eco");
    CHECK(hk_prop_set_own(hk_device_prop(d19, HK_K_MODE), &v, 0));
    /* Überlauf der Uhr */
    v = hk_val_num(30);
    CHECK(hk_prop_set_own(b, &v, 0xFFFFFF00u));
    CHECK(hk_prop_value(b, 0x00000010u)->num == 30);
}

/* Rollladen: Zwischenstände ändern das Ziel nicht; Ankunft oder „steht“ gibt den Serverwert frei */
TEST(haelt_ziel_waehrend_der_fahrt)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    apply(SNAP, false, true, 0);
    hk_prop_t *pos = hk_device_prop(&M->devices[1], HK_K_POSITION);
    CHECK_INT((int)pos->travel_ms, HK_TRAVEL_BLIND_MS); /* keine Angabe: Vorgabe */
    hk_value_t v = hk_val_num(0);
    CHECK(hk_prop_set_own(pos, &v, 1000));
    apply("{\"vals\":{\"d18\":{\"position\":73,\"moving\":\"down\"}}}", false, true, 3000);
    CHECK(hk_prop_value(pos, 3000)->num == 0); /* Ziel bleibt */
    CHECK(hk_prop_travelling(pos, 3000));
    apply("{\"vals\":{\"d18\":{\"position\":1}}}", false, true, 9000); /* angekommen (± Toleranz) */
    CHECK(!hk_prop_travelling(pos, 9000));
    CHECK(hk_prop_value(pos, 9000)->num == 0);  /* bleibt noch kurz am Ziel … */
    CHECK(hk_prop_value(pos, 9000 + HK_SETTLE_NEAR_MS)->num == 1); /* … dann gilt der Serverwert */
    /* Fahrt angehalten (am Gerät): „steht“ nach „fährt“ gibt den Ist-Stand frei */
    v = hk_val_num(100);
    CHECK(hk_prop_set_own(pos, &v, 10000));
    apply("{\"vals\":{\"d18\":{\"moving\":\"up\",\"position\":20}}}", false, true, 11000);
    CHECK(hk_prop_value(pos, 11000)->num == 100);
    apply("{\"vals\":{\"d18\":{\"moving\":\"stop\",\"position\":40}}}", false, true, 12000);
    CHECK(hk_prop_value(pos, 12000)->num == 40);
}

/* Schneller Dimmer: meldet schon beim Drehen dicht hintereinander Zwischenstände. Keiner davon darf den
 * gestellten Wert verschieben, auch nicht, wenn er zufällig nahe am Ziel liegt */
TEST(schneller_dimmer_verschiebt_das_ziel_nicht)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    apply(SNAP, false, true, 0); /* Helligkeit 60 */
    hk_prop_t *b = hk_device_prop(&M->devices[0], HK_K_BRIGHTNESS);
    hk_value_t v = hk_val_num(65);
    CHECK(hk_prop_set_own(b, &v, 1000));
    apply("{\"vals\":{\"d17\":{\"brightness\":65}}}", false, false, 1020); /* Echo des Befehls, unbestätigt */
    apply("{\"vals\":{\"d17\":{\"brightness\":62}}}", false, true, 1050);
    CHECK(hk_prop_value(b, 1050)->num == 65);
    v = hk_val_num(70); /* nächste Raste, während der Dimmer noch 65 anfährt */
    CHECK(hk_prop_set_own(b, &v, 1100));
    apply("{\"vals\":{\"d17\":{\"brightness\":69}}}", false, true, 1150);
    CHECK(hk_prop_value(b, 1150)->num == 70); /* fast da: Ziel bleibt */
    apply("{\"vals\":{\"d17\":{\"brightness\":64}}}", false, true, 1200); /* verspätete Meldung */
    CHECK(hk_prop_value(b, 1200)->num == 70);
    CHECK(hk_prop_value(b, 3000)->num == 70);
    apply("{\"vals\":{\"d17\":{\"brightness\":70}}}", false, true, 3100); /* angekommen */
    CHECK(hk_prop_value(b, 3100)->num == 70);
    apply("{\"vals\":{\"d17\":{\"brightness\":30}}}", false, true, 5000); /* danach von anderer Stelle gestellt */
    CHECK(hk_prop_value(b, 5000)->num == 30);
}

/* Die Oberfläche hat schon weitergedreht, der Netz-Task kennt den neuen Wert noch nicht */
TEST(meldung_ueberschreibt_die_letzte_raste_nicht)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    apply(SNAP, false, true, 0);
    hk_model_t *ui = malloc(sizeof *ui);
    memcpy(ui, M, sizeof *ui);
    hk_prop_t *u = hk_device_prop(&ui->devices[0], HK_K_BRIGHTNESS), *n = hk_device_prop(&M->devices[0], HK_K_BRIGHTNESS);
    hk_value_t v = hk_val_num(65);
    CHECK(hk_prop_set_own(u, &v, 1000));
    CHECK(hk_prop_set_own(n, &v, 1002));
    v = hk_val_num(70);
    CHECK(hk_prop_set_own(u, &v, 1050)); /* noch in der Warteschlange */
    apply("{\"vals\":{\"d17\":{\"brightness\":63}}}", false, true, 1051);
    hk_model_take(ui, M, 1052);
    CHECK(hk_prop_value(u, 1052)->num == 70);
    CHECK(u->srv.num == 63); /* der Ist-Stand kommt trotzdem an */
    /* Befehl angekommen und abgelehnt: der eigene Wert fällt auch in der Oberfläche weg */
    CHECK(hk_prop_set_own(n, &v, 1060));
    hk_prop_drop_own(n);
    hk_model_take(ui, M, 1070);
    CHECK(hk_prop_value(u, 1070)->num == 63);
    free(ui);
}

/* Nach dem Wecken fehlt die Verbindung: eigene Werte bleiben stehen, bis der Befehl hinausging oder verfällt */
TEST(haelt_eigene_werte_bis_zur_verbindung)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    apply(SNAP, false, true, 0);
    hk_prop_t *b = hk_device_prop(&M->devices[0], HK_K_BRIGHTNESS);
    hk_value_t old = *hk_prop_value(b, 1000), v = hk_val_num(65);
    CHECK(hk_prop_set_own(b, &v, 1000));
    uint32_t t = 1000;
    for (; t < 60000; t += 100) hk_model_keep_own(M, t);
    CHECK(!hk_prop_expire(b, t));
    CHECK(hk_prop_value(b, t)->num == 65);
    hk_model_drop_own(M);
    CHECK(hk_prop_value(b, t)->num == old.num);
    hk_model_keep_own(M, t); /* Verworfenes kommt nicht zurück */
    CHECK(hk_prop_value(b, t)->num == old.num);
}

/* Laufzeit vom Server: travel in Sekunden */
TEST(liest_laufzeit)
{
    hk_model_clear(M);
    apply("{\"t\":\"layout\",\"rev\":\"x\",\"rooms\":[],\"devices\":[{\"id\":\"d1\",\"type\":\"blind\",\"name\":\"R\","
          "\"props\":{\"position\":{\"w\":true,\"travel\":12.5}}}]}",
          true, true, 0);
    CHECK_INT((int)hk_device_prop(&M->devices[0], HK_K_POSITION)->travel_ms, 12500);
}

TEST(rundet_auf_schritte)
{
    hk_model_clear(M);
    apply(LAYOUT, true, true, 0);
    hk_prop_t *sp = hk_device_prop(&M->devices[2], HK_K_SETPOINT);
    CHECK(hk_prop_clamp(sp, 21.3f) == 21.5f);
    CHECK(hk_prop_clamp(sp, 2) == 5);
    CHECK(hk_prop_clamp(sp, 40) == 30);
    hk_prop_t *pos = hk_device_prop(&M->devices[1], HK_K_POSITION);
    CHECK(hk_prop_clamp(pos, 42) == 40);
}

TEST(kuerzt_namen_an_zeichengrenzen)
{
    hk_model_clear(M);
    char buf[512];
    /* 30 × "ä" = 60 Bytes, Feld fasst 39 */
    char name[100] = "";
    for (int i = 0; i < 30; i++) strcat(name, "ä");
    snprintf(buf, sizeof buf,
             "{\"rev\":\"1\",\"rooms\":[],\"devices\":[{\"id\":\"d1\",\"type\":\"switch\",\"name\":\"%s\","
             "\"props\":{\"on\":{}}}]}",
             name);
    apply(buf, true, true, 0);
    CHECK_INT(strlen(M->devices[0].name), 38);
}

TEST(liest_zaehler)
{
    hk_model_clear(M);
    apply("{\"rev\":\"1\",\"rooms\":[],\"devices\":["
          "{\"id\":\"d1\",\"type\":\"energy\",\"name\":\"Strom\",\"props\":{\"load\":{\"unit\":\"W\"},\"energy_total\":{\"unit\":\"kWh\"},"
          "\"pv\":{},\"grid\":{},\"battery_power\":{},\"battery\":{}}},"
          "{\"id\":\"d2\",\"type\":\"gas\",\"name\":\"Gas\",\"props\":{\"gas_total\":{\"unit\":\"m³\"}}},"
          "{\"id\":\"d3\",\"type\":\"water\",\"name\":\"Wasser\",\"props\":{\"water_total\":{\"unit\":\"l\"}}}]}",
          true, true, 0);
    CHECK_INT(M->ndevices, 3);
    CHECK_INT(M->devices[0].nprops, 6); /* alle passen in HK_MAX_PROPS */
    CHECK_INT(M->devices[1].type, HK_T_GAS);
    CHECK(strcmp(hk_device_prop(&M->devices[1], HK_K_GAS_TOTAL)->unit, "m³") == 0);
    CHECK_INT(M->devices[2].type, HK_T_WATER);
    CHECK(hk_device_prop(&M->devices[2], HK_K_WATER_TOTAL) != NULL);
}

int main(void)
{
    M = calloc(1, sizeof *M);
    RUN(liest_das_layout);
    RUN(setzt_geteilte_layouts_zusammen);
    RUN(uebernimmt_werte);
    RUN(haelt_eigene_werte);
    RUN(haelt_ziel_waehrend_der_fahrt);
    RUN(schneller_dimmer_verschiebt_das_ziel_nicht);
    RUN(meldung_ueberschreibt_die_letzte_raste_nicht);
    RUN(haelt_eigene_werte_bis_zur_verbindung);
    RUN(liest_laufzeit);
    RUN(rundet_auf_schritte);
    RUN(kuerzt_namen_an_zeichengrenzen);
    RUN(liest_zaehler);
    free(M);
    return TEST_RESULT();
}
