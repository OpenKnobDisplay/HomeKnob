/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_sim.c – HomeKnob im Simulator: Optionen, Start des Netz-Tasks, Demo-Haus.
 *
 * Ohne --hk-write bleiben Befehle auf dem Knob (nur lesen): Der Server sieht keine Schreibbefehle. Die Demo
 * (--hk-demo) braucht keinen Server; Räume und Geräte sind erfunden.
 */
#include "hk_sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hk_app.h"
#include "hk_task.h"

static const char *s_server;
static bool s_write, s_demo, s_demo_en;
static int s_favs; /* Demo: so viele Favoriten (0 = die aus DEMO_LAYOUT) */

/* Demo-Haus: erfundene Räume und Geräte (Format wie vom Server, doc/protocol.md im Adapter) */
static const char DEMO_LAYOUT[] =
    "{\"t\":\"layout\",\"rev\":\"demo1\","
    "\"rooms\":[{\"id\":\"r1\",\"name\":\"Lounge\"},{\"id\":\"r2\",\"name\":\"Atelier\"},"
    "{\"id\":\"r3\",\"name\":\"Diele\"},{\"id\":\"r4\",\"name\":\"Archiv\"}],"
    "\"favorites\":[\"d1\",\"d4\",\"d6\",\"d9\",\"d12\"],"
    "\"devices\":["
    "{\"id\":\"d1\",\"room\":\"r1\",\"type\":\"light\",\"name\":\"Deckenlicht\","
    " \"props\":{\"on\":{\"w\":true},\"brightness\":{\"w\":true,\"min\":0,\"max\":100,\"step\":1,\"unit\":\"%\"}}},"
    "{\"id\":\"d2\",\"room\":\"r1\",\"type\":\"light\",\"name\":\"Leselampe\","
    " \"props\":{\"on\":{\"w\":true},\"brightness\":{\"w\":true,\"min\":0,\"max\":100,\"step\":1,\"unit\":\"%\"}}},"
    "{\"id\":\"d3\",\"room\":\"r1\",\"type\":\"switch\",\"name\":\"Stehleuchte\",\"props\":{\"on\":{\"w\":true}}},"
    "{\"id\":\"d4\",\"room\":\"r1\",\"type\":\"blind\",\"name\":\"Rollladen\","
    " \"props\":{\"position\":{\"w\":true,\"min\":0,\"max\":100,\"step\":5,\"unit\":\"%\"},\"stop\":{\"w\":true},"
    "  \"moving\":{\"values\":[\"up\",\"down\",\"stop\"]}}},"
    "{\"id\":\"d5\",\"room\":\"r1\",\"type\":\"sensor\",\"name\":\"Raumklima\","
    " \"props\":{\"temperature\":{\"unit\":\"°C\"},\"humidity\":{\"unit\":\"%\"},\"co2\":{\"unit\":\"ppm\"}}},"
    "{\"id\":\"d6\",\"room\":\"r2\",\"type\":\"thermostat\",\"name\":\"Heizung\","
    " \"props\":{\"setpoint\":{\"w\":true,\"min\":5,\"max\":30,\"step\":0.5,\"unit\":\"°C\"},"
    "  \"actual\":{\"unit\":\"°C\"},\"humidity\":{\"unit\":\"%\"}}},"
    "{\"id\":\"d7\",\"room\":\"r2\",\"type\":\"light\",\"name\":\"Arbeitslicht\","
    " \"props\":{\"on\":{\"w\":true},\"brightness\":{\"w\":true,\"min\":0,\"max\":100,\"step\":1,\"unit\":\"%\"}}},"
    "{\"id\":\"d8\",\"room\":\"r2\",\"type\":\"blind\",\"name\":\"Markise\","
    " \"props\":{\"position\":{\"w\":true,\"min\":0,\"max\":100,\"step\":5,\"unit\":\"%\"},\"stop\":{\"w\":true}}},"
    "{\"id\":\"d9\",\"room\":\"r3\",\"type\":\"light\",\"name\":\"Flurlicht\",\"props\":{\"on\":{\"w\":true}}},"
    "{\"id\":\"d10\",\"room\":\"r3\",\"type\":\"sensor\",\"name\":\"Haustür\",\"props\":{\"contact\":{}}},"
    "{\"id\":\"d11\",\"room\":\"r4\",\"type\":\"energy\",\"name\":\"Solaranlage\","
    " \"props\":{\"pv\":{\"unit\":\"W\"},\"load\":{\"unit\":\"W\"},\"battery\":{\"unit\":\"%\"}}},"
    "{\"id\":\"d12\",\"room\":null,\"type\":\"scene\",\"name\":\"Abendstimmung\",\"props\":{\"trigger\":{\"w\":true}}},"
    "{\"id\":\"d13\",\"room\":\"r3\",\"type\":\"scene\",\"name\":\"Alles aus\",\"props\":{\"trigger\":{\"w\":true}}},"
    "{\"id\":\"d14\",\"room\":\"r4\",\"type\":\"energy\",\"name\":\"Stromzähler\","
    " \"props\":{\"load\":{\"unit\":\"W\"},\"energy_total\":{\"unit\":\"kWh\"}}},"
    "{\"id\":\"d15\",\"room\":\"r4\",\"type\":\"gas\",\"name\":\"Gaszähler\",\"props\":{\"gas_total\":{\"unit\":\"m³\"}}},"
    "{\"id\":\"d16\",\"room\":\"r4\",\"type\":\"water\",\"name\":\"Wasserzähler\",\"props\":{\"water_total\":{\"unit\":\"l\"}}}"
    "]}";

static const char DEMO_SNAP[] =
    "{\"t\":\"snap\",\"vals\":{"
    "\"d1\":{\"on\":true,\"brightness\":72},\"d2\":{\"on\":false,\"brightness\":40},\"d3\":{\"on\":true},"
    "\"d4\":{\"position\":65,\"moving\":\"stop\"},"
    "\"d5\":{\"temperature\":21.4,\"humidity\":46,\"co2\":620},"
    "\"d6\":{\"setpoint\":21.5,\"actual\":20.8},"
    "\"d7\":{\"on\":false,\"brightness\":80},\"d8\":{\"position\":0},"
    "\"d9\":{\"on\":false},\"d10\":{\"contact\":false},"
    "\"d11\":{\"pv\":3480,\"load\":920,\"battery\":78},"
    "\"d14\":{\"load\":430,\"energy_total\":18342.7},\"d15\":{\"gas_total\":4821.36},\"d16\":{\"water_total\":345678}}}";

/* --hk-demo-en: dieselben Geräte mit englischen Namen (Bilder der englischen Doku) */
static const char *const DEMO_EN[][2] = {
    {"Lounge", "Lounge"},           {"Atelier", "Studio"},        {"Diele", "Hallway"},
    {"Archiv", "Archive"},          {"Deckenlicht", "Ceiling light"}, {"Leselampe", "Reading lamp"},
    {"Stehleuchte", "Floor lamp"},  {"Rollladen", "Blind"},       {"Raumklima", "Climate"},
    {"Heizung", "Heating"},         {"Arbeitslicht", "Desk light"}, {"Markise", "Awning"},
    {"Flurlicht", "Hall light"},    {"Haustür", "Front door"},    {"Solaranlage", "Solar"},
    {"Abendstimmung", "Evening"},   {"Alles aus", "All off"},     {"Stromzähler", "Power meter"},
    {"Gaszähler", "Gas meter"},     {"Wasserzähler", "Water meter"},
};

/* in: Layout; out: dasselbe mit englischen Namen (ersetzt jedes "name":"…") */
static void demo_english(const char *in, char *out, size_t cap)
{
    static const char NAME[] = "\"name\":\"";
    size_t k = 0;
    while (*in && k + 1 < cap) {
        if (strncmp(in, NAME, sizeof NAME - 1)) {
            out[k++] = *in++;
            continue;
        }
        in += sizeof NAME - 1;
        size_t len = strcspn(in, "\"");
        const char *name = in;
        size_t n = len;
        for (size_t i = 0; i < sizeof DEMO_EN / sizeof DEMO_EN[0]; i++)
            if (strlen(DEMO_EN[i][0]) == len && !strncmp(in, DEMO_EN[i][0], len)) name = DEMO_EN[i][1], n = strlen(name);
        int w = snprintf(out + k, cap - k, "%s%.*s", NAME, (int)n, name);
        k = w > 0 && (size_t)w < cap - k ? k + (size_t)w : cap - 1;
        in += len;
    }
    out[k] = 0;
}

static int app_arg(int argc, char **argv, int i)
{
    const char *a = argv[i];
    if (!strcmp(a, "--server") && i + 1 < argc) return s_server = argv[i + 1], 2;
    if (!strcmp(a, "--hk-write")) return s_write = true, 1;
    if (!strcmp(a, "--hk-demo")) return s_demo = true, 1;
    if (!strcmp(a, "--hk-demo-en")) return s_demo = s_demo_en = true, 1;
    if (!strcmp(a, "--hk-favs") && i + 1 < argc) return s_favs = atoi(argv[i + 1]), 2;
    return 0;
}

static void app_usage(void)
{
    puts("HomeKnob: Verbindung zum Server (ioBroker-Adapter homeknob).\n"
         "  --server HOST[:PORT]           Server (Standard: Einstellung hk_server, Port 8099)\n"
         "  --hk-write                     Befehle wirklich senden (sonst nur lesen)\n"
         "  --hk-demo                      erfundenes Haus ohne Server (Bildschirmfotos)\n"
         "  --hk-demo-en                   dasselbe mit englischen Namen\n"
         "  --hk-favs N                    Demo: die ersten N Geräte (höchstens 13) als Favoriten");
}

static void app_start(const char *dir)
{
    (void)dir;
    if (s_demo) {
        printf("HomeKnob: Demo-Haus, kein Server\n");
        static char base[sizeof DEMO_LAYOUT + 256];
        if (s_demo_en) demo_english(DEMO_LAYOUT, base, sizeof base);
        else snprintf(base, sizeof base, "%s", DEMO_LAYOUT);
        const char *fav = strstr(base, "\"favorites\":["), *rest = strstr(base, "\"devices\"");
        if (s_favs > 0 && fav && rest) {
            static char layout[sizeof base + 128];
            size_t k = (size_t)(fav - base) + strlen("\"favorites\":[");
            memcpy(layout, base, k);
            for (int i = 1; i <= s_favs && i <= 13; i++)
                k += (size_t)snprintf(layout + k, sizeof layout - k, "%s\"d%d\"", i > 1 ? "," : "", i);
            snprintf(layout + k, sizeof layout - k, "],%s", rest);
            hk_app_demo(layout, DEMO_SNAP);
            return;
        }
        hk_app_demo(base, DEMO_SNAP);
        return;
    }
    printf("HomeKnob: Schreibzugriff %s\n", s_write ? "AN – Befehle gehen an den Server" : "aus (nur lesen, --hk-write)");
}

static void app_after_ui(void)
{
    if (s_demo) return;
    static char addr[64];
    snprintf(addr, sizeof addr, "%s", s_server ? s_server : hk_app_server());
    hk_task_config_t cfg = {
        .knob_id = "hk-00005e005301", /* fest im Simulator (Bereich für Dokumentation) */
        .fw = "homeknob-sim 0.1.0",
        .lang = "de",
        .allow_write = s_write,
        .load_key = hk_app_key_load,
        .save_key = hk_app_key_save,
    };
    hk_task_start(&cfg);
    if (addr[0]) {
        int port = 8099;
        char *c = strrchr(addr, ':');
        if (c) port = atoi(c + 1), *c = 0;
        hk_task_set_server(addr, port);
    }
    hk_task_set_online(true);
    hk_task_set_active(true);
    atexit(hk_task_stop);
}

void hk_sim_hooks(knob_sim_app_t *app)
{
    app->arg = app_arg;
    app->usage = app_usage;
    app->start = app_start;
    app->after_ui = app_after_ui;
}
