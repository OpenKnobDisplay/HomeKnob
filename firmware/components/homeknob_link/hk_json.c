/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_json.c – JSON lesen und schreiben (siehe hk_json.h).
 *
 * Der Leser arbeitet in zwei Schritten auf einer Kopie des Textes: Knoten kommen aus einem Vorrat am Anfang
 * des Speicherblocks, Zeichenketten werden an Ort und Stelle entschlüsselt (sie werden dabei nie länger).
 * Die Zahl der Knoten ist höchstens so groß wie die Zahl der Zeichen, deshalb reicht len Knoten als Vorrat.
 */
#include "hk_json.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 32

struct hk_json_s {
    hk_jval_t *nodes;
    size_t nnodes, used;
    char *text;
    hk_jval_t *root;
};

typedef struct {
    hk_json_t *doc;
    char *p, *end;
    int depth;
} parser_t;

static hk_jval_t *node(parser_t *ps, hk_jtype_t t)
{
    if (ps->doc->used >= ps->doc->nnodes) return NULL;
    hk_jval_t *v = &ps->doc->nodes[ps->doc->used++];
    memset(v, 0, sizeof *v);
    v->type = t;
    return v;
}

static void skip_ws(parser_t *ps)
{
    while (ps->p < ps->end && (*ps->p == ' ' || *ps->p == '\t' || *ps->p == '\n' || *ps->p == '\r')) ps->p++;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool read_hex4(parser_t *ps, uint32_t *out)
{
    if (ps->end - ps->p < 4) return false;
    uint32_t x = 0;
    for (int i = 0; i < 4; i++) {
        int h = hexval(ps->p[i]);
        if (h < 0) return false;
        x = x << 4 | (uint32_t)h;
    }
    ps->p += 4;
    *out = x;
    return true;
}

static char *put_utf8(char *o, uint32_t cp)
{
    if (cp < 0x80) {
        *o++ = (char)cp;
    } else if (cp < 0x800) {
        *o++ = (char)(0xC0 | cp >> 6);
        *o++ = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        *o++ = (char)(0xE0 | cp >> 12);
        *o++ = (char)(0x80 | (cp >> 6 & 0x3F));
        *o++ = (char)(0x80 | (cp & 0x3F));
    } else {
        *o++ = (char)(0xF0 | cp >> 18);
        *o++ = (char)(0x80 | (cp >> 12 & 0x3F));
        *o++ = (char)(0x80 | (cp >> 6 & 0x3F));
        *o++ = (char)(0x80 | (cp & 0x3F));
    }
    return o;
}

/* Zeichenkette ab dem öffnenden " an Ort und Stelle entschlüsseln; liefert ihren Anfang */
static char *read_string(parser_t *ps)
{
    ps->p++; /* " */
    char *start = ps->p, *o = ps->p;
    while (ps->p < ps->end) {
        char c = *ps->p++;
        if (c == '"') {
            *o = 0;
            return start;
        }
        if ((unsigned char)c < 0x20) return NULL;
        if (c != '\\') {
            *o++ = c;
            continue;
        }
        if (ps->p >= ps->end) return NULL;
        c = *ps->p++;
        switch (c) {
        case '"': *o++ = '"'; break;
        case '\\': *o++ = '\\'; break;
        case '/': *o++ = '/'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case 'n': *o++ = '\n'; break;
        case 'r': *o++ = '\r'; break;
        case 't': *o++ = '\t'; break;
        case 'u': {
            uint32_t cp;
            if (!read_hex4(ps, &cp)) return NULL;
            if (cp >= 0xD800 && cp < 0xDC00) { /* Ersatzpaar: zweite Hälfte folgt */
                uint32_t lo;
                if (ps->end - ps->p < 6 || ps->p[0] != '\\' || ps->p[1] != 'u') return NULL;
                ps->p += 2;
                if (!read_hex4(ps, &lo) || lo < 0xDC00 || lo > 0xDFFF) return NULL;
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            } else if (cp >= 0xDC00 && cp < 0xE000) {
                return NULL;
            }
            if (cp == 0) return NULL; /* würde die Zeichenkette abschneiden */
            o = put_utf8(o, cp);
            break;
        }
        default: return NULL;
        }
    }
    return NULL;
}

static hk_jval_t *parse_value(parser_t *ps);

static hk_jval_t *parse_container(parser_t *ps, bool obj)
{
    if (++ps->depth > MAX_DEPTH) return NULL;
    hk_jval_t *v = node(ps, obj ? HK_JOBJ : HK_JARR);
    if (!v) return NULL;
    ps->p++; /* { oder [ */
    skip_ws(ps);
    hk_jval_t **tail = &v->child;
    const char close = obj ? '}' : ']';
    if (ps->p < ps->end && *ps->p == close) {
        ps->p++;
        ps->depth--;
        return v;
    }
    for (;;) {
        const char *key = NULL;
        if (obj) {
            skip_ws(ps);
            if (ps->p >= ps->end || *ps->p != '"') return NULL;
            key = read_string(ps);
            if (!key) return NULL;
            skip_ws(ps);
            if (ps->p >= ps->end || *ps->p != ':') return NULL;
            ps->p++;
        }
        hk_jval_t *c = parse_value(ps);
        if (!c) return NULL;
        c->key = key;
        *tail = c;
        tail = &c->next;
        v->count++;
        skip_ws(ps);
        if (ps->p >= ps->end) return NULL;
        if (*ps->p == ',') {
            ps->p++;
            continue;
        }
        if (*ps->p == close) {
            ps->p++;
            ps->depth--;
            return v;
        }
        return NULL;
    }
}

static bool literal(parser_t *ps, const char *word)
{
    size_t n = strlen(word);
    if ((size_t)(ps->end - ps->p) < n || memcmp(ps->p, word, n) != 0) return false;
    ps->p += n;
    return true;
}

static hk_jval_t *parse_number(parser_t *ps)
{
    /* strtod braucht eine abgeschlossene Zeichenkette: die Zahl in einen kleinen Puffer kopieren */
    char tmp[40];
    size_t n = 0;
    const char *q = ps->p;
    if (q < ps->end && *q == '-') tmp[n++] = *q++;
    if (q >= ps->end || *q < '0' || *q > '9') return NULL;
    if (*q == '0' && q + 1 < ps->end && q[1] >= '0' && q[1] <= '9') return NULL; /* führende Null */
    while (q < ps->end && n < sizeof tmp - 1 &&
           ((*q >= '0' && *q <= '9') || *q == '.' || *q == 'e' || *q == 'E' || *q == '+' || *q == '-')) {
        tmp[n++] = *q++;
    }
    tmp[n] = 0;
    char *e;
    double x = strtod(tmp, &e);
    if (e != tmp + n || !isfinite(x)) return NULL;
    hk_jval_t *v = node(ps, HK_JNUM);
    if (!v) return NULL;
    v->num = x;
    ps->p = (char *)q;
    return v;
}

static hk_jval_t *parse_value(parser_t *ps)
{
    skip_ws(ps);
    if (ps->p >= ps->end) return NULL;
    switch (*ps->p) {
    case '{': return parse_container(ps, true);
    case '[': return parse_container(ps, false);
    case '"': {
        hk_jval_t *v = node(ps, HK_JSTR);
        if (!v) return NULL;
        v->str = read_string(ps);
        return v->str ? v : NULL;
    }
    case 't':
    case 'f': {
        bool b = *ps->p == 't';
        if (!literal(ps, b ? "true" : "false")) return NULL;
        hk_jval_t *v = node(ps, HK_JBOOL);
        if (v) v->b = b;
        return v;
    }
    case 'n':
        if (!literal(ps, "null")) return NULL;
        return node(ps, HK_JNULL);
    default: return parse_number(ps);
    }
}

hk_json_t *hk_json_parse(const char *text, size_t len)
{
    if (!text || len == 0) return NULL;
    /* Ein Block: Kopf, Knotenvorrat, Textkopie */
    size_t nn = len / 2 + 2; /* jeder Knoten braucht mindestens ein Zeichen plus Trenner */
    size_t bytes = sizeof(hk_json_t) + nn * sizeof(hk_jval_t) + len + 1;
    hk_json_t *doc = malloc(bytes);
    if (!doc) return NULL;
    doc->nodes = (hk_jval_t *)(doc + 1);
    doc->nnodes = nn;
    doc->used = 0;
    doc->text = (char *)(doc->nodes + nn);
    memcpy(doc->text, text, len);
    doc->text[len] = 0;
    parser_t ps = {.doc = doc, .p = doc->text, .end = doc->text + len};
    doc->root = parse_value(&ps);
    skip_ws(&ps);
    if (!doc->root || ps.p != ps.end) {
        free(doc);
        return NULL;
    }
    return doc;
}

void hk_json_free(hk_json_t *doc) { free(doc); }

const hk_jval_t *hk_json_root(const hk_json_t *doc) { return doc ? doc->root : NULL; }

const hk_jval_t *hk_jget(const hk_jval_t *obj, const char *key)
{
    if (!obj || obj->type != HK_JOBJ || !key) return NULL;
    for (const hk_jval_t *c = obj->child; c; c = c->next) {
        if (strcmp(c->key, key) == 0) return c;
    }
    return NULL;
}

const char *hk_jstr(const hk_jval_t *v, const char *def) { return v && v->type == HK_JSTR ? v->str : def; }
double hk_jnum(const hk_jval_t *v, double def) { return v && v->type == HK_JNUM ? v->num : def; }
bool hk_jbool(const hk_jval_t *v, bool def) { return v && v->type == HK_JBOOL ? v->b : def; }
const char *hk_jget_str(const hk_jval_t *o, const char *k, const char *d) { return hk_jstr(hk_jget(o, k), d); }
double hk_jget_num(const hk_jval_t *o, const char *k, double d) { return hk_jnum(hk_jget(o, k), d); }
bool hk_jget_bool(const hk_jval_t *o, const char *k, bool d) { return hk_jbool(hk_jget(o, k), d); }

/* ------------------------------------------------------------------ Schreiben */

static void put(hk_jw_t *w, const char *s, size_t n)
{
    if (w->overflow) return;
    if (w->len + n + 1 > w->cap) {
        w->overflow = true;
        return;
    }
    memcpy(w->buf + w->len, s, n);
    w->len += n;
    w->buf[w->len] = 0;
}

static void sep(hk_jw_t *w)
{
    if (w->need_comma) put(w, ",", 1);
    w->need_comma = true;
}

void hk_jw_init(hk_jw_t *w, char *buf, size_t cap)
{
    *w = (hk_jw_t){.buf = buf, .cap = cap};
    if (cap) buf[0] = 0;
    else w->overflow = true;
}

void hk_jw_obj(hk_jw_t *w)
{
    sep(w);
    put(w, "{", 1);
    w->need_comma = false;
}

void hk_jw_end_obj(hk_jw_t *w)
{
    put(w, "}", 1);
    w->need_comma = true;
}

void hk_jw_arr(hk_jw_t *w)
{
    sep(w);
    put(w, "[", 1);
    w->need_comma = false;
}

void hk_jw_end_arr(hk_jw_t *w)
{
    put(w, "]", 1);
    w->need_comma = true;
}

static void put_str(hk_jw_t *w, const char *s)
{
    put(w, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        char esc[8];
        switch (*p) {
        case '"': put(w, "\\\"", 2); break;
        case '\\': put(w, "\\\\", 2); break;
        case '\n': put(w, "\\n", 2); break;
        case '\r': put(w, "\\r", 2); break;
        case '\t': put(w, "\\t", 2); break;
        default:
            if (*p < 0x20) {
                snprintf(esc, sizeof esc, "\\u%04x", *p);
                put(w, esc, 6);
            } else {
                put(w, (const char *)p, 1);
            }
        }
    }
    put(w, "\"", 1);
}

void hk_jw_key(hk_jw_t *w, const char *key)
{
    sep(w);
    put_str(w, key);
    put(w, ":", 1);
    w->need_comma = false;
}

void hk_jw_str(hk_jw_t *w, const char *s)
{
    sep(w);
    put_str(w, s);
}

void hk_jw_num(hk_jw_t *w, double x)
{
    sep(w);
    if (!isfinite(x)) {
        put(w, "null", 4);
        return;
    }
    char t[32];
    /* kurz und ohne Rundungsrauschen: ganze Zahlen ohne Nachkommastellen, sonst bis 6 Stellen */
    int n = (x == (double)(long)x && fabs(x) < 1e15) ? snprintf(t, sizeof t, "%ld", (long)x)
                                                     : snprintf(t, sizeof t, "%.6g", x);
    put(w, t, (size_t)n);
}

void hk_jw_int(hk_jw_t *w, long x)
{
    sep(w);
    char t[24];
    int n = snprintf(t, sizeof t, "%ld", x);
    put(w, t, (size_t)n);
}

void hk_jw_bool(hk_jw_t *w, bool b)
{
    sep(w);
    put(w, b ? "true" : "false", b ? 4 : 5);
}

void hk_jw_null(hk_jw_t *w)
{
    sep(w);
    put(w, "null", 4);
}

bool hk_jw_ok(const hk_jw_t *w) { return !w->overflow; }
