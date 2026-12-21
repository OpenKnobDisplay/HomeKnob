/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/* test_json.c – JSON lesen und schreiben (hk_json) */
#include "hk_json.h"
#include "hk_test.h"

static hk_json_t *P(const char *s) { return hk_json_parse(s, strlen(s)); }

TEST(liest_objekt_und_werte)
{
    hk_json_t *d = P(" {\"t\":\"upd\", \"n\": -12.5e1, \"ok\": true, \"x\": null, \"a\": [1, \"zwei\", {}]} ");
    const hk_jval_t *r = hk_json_root(d);
    CHECK(r && r->type == HK_JOBJ && r->count == 5);
    CHECK_STR(hk_jget_str(r, "t", ""), "upd");
    CHECK(hk_jget_num(r, "n", 0) == -125.0);
    CHECK(hk_jget_bool(r, "ok", false));
    CHECK(hk_jget(r, "x")->type == HK_JNULL);
    const hk_jval_t *a = hk_jget(r, "a");
    CHECK_INT(a->count, 3);
    CHECK_STR(hk_jstr(a->child->next, ""), "zwei");
    CHECK(a->child->next->next->type == HK_JOBJ);
    CHECK_STR(hk_jget_str(r, "fehlt", "ersatz"), "ersatz");
    CHECK(hk_jget_num(r, "t", 7) == 7); /* falscher Typ: Ersatzwert */
    hk_json_free(d);
}

TEST(entschluesselt_zeichenketten)
{
    hk_json_t *d = P("[\"a\\\"b\\\\c\\n\", \"\\u00e4\\u20ac\", \"\\ud83d\\ude00\", \"Größe\"]");
    const hk_jval_t *a = hk_json_root(d);
    CHECK(a != NULL);
    CHECK_STR(a->child->str, "a\"b\\c\n");
    CHECK_STR(a->child->next->str, "ä€");
    CHECK_STR(a->child->next->next->str, "😀");
    CHECK_STR(a->child->next->next->next->str, "Größe");
    hk_json_free(d);
}

TEST(lehnt_kaputtes_ab)
{
    const char *bad[] = {"",       "{",          "{\"a\":}",      "[1,]",     "{\"a\" 1}", "tru",
                         "01",     "\"offen",    "[1] x",         "\"\\x\"",  "\"\\u0000\"", "{1:2}",
                         "\"\\ud800\"", "[\"a\nb\"]", "nan",      "1e999"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        hk_json_t *d = P(bad[i]);
        if (d) fprintf(stderr, "angenommen: %s\n", bad[i]);
        CHECK(d == NULL);
        hk_json_free(d);
    }
}

TEST(begrenzt_die_tiefe)
{
    char deep[200];
    memset(deep, '[', 40);
    memset(deep + 40, ']', 40);
    deep[80] = 0;
    CHECK(P(deep) == NULL);
    deep[0] = 0;
    for (int i = 0; i < 20; i++) strcat(deep, "[");
    for (int i = 0; i < 20; i++) strcat(deep, "]");
    hk_json_t *d = P(deep);
    CHECK(d != NULL);
    hk_json_free(d);
}

TEST(schreibt_nachrichten)
{
    char buf[128];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "t"), hk_jw_str(&w, "set");
    hk_jw_key(&w, "val"), hk_jw_num(&w, 21.5);
    hk_jw_key(&w, "n"), hk_jw_num(&w, 42);
    hk_jw_key(&w, "s"), hk_jw_str(&w, "a\"\n\x01");
    hk_jw_key(&w, "l"), hk_jw_arr(&w), hk_jw_bool(&w, true), hk_jw_null(&w), hk_jw_end_arr(&w);
    hk_jw_end_obj(&w);
    CHECK(hk_jw_ok(&w));
    CHECK_STR(buf, "{\"t\":\"set\",\"val\":21.5,\"n\":42,\"s\":\"a\\\"\\n\\u0001\",\"l\":[true,null]}");
    /* und wieder lesbar */
    hk_json_t *d = P(buf);
    CHECK(d != NULL);
    CHECK_STR(hk_jget_str(hk_json_root(d), "s", ""), "a\"\n\x01");
    hk_json_free(d);
}

TEST(meldet_ueberlauf)
{
    char buf[8];
    hk_jw_t w;
    hk_jw_init(&w, buf, sizeof buf);
    hk_jw_obj(&w);
    hk_jw_key(&w, "lang"), hk_jw_str(&w, "zu lang");
    hk_jw_end_obj(&w);
    CHECK(!hk_jw_ok(&w));
    CHECK(strlen(buf) < sizeof buf);
}

int main(void)
{
    RUN(liest_objekt_und_werte);
    RUN(entschluesselt_zeichenketten);
    RUN(lehnt_kaputtes_ab);
    RUN(begrenzt_die_tiefe);
    RUN(schreibt_nachrichten);
    RUN(meldet_ueberlauf);
    return TEST_RESULT();
}
