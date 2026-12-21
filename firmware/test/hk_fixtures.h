/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/* hk_fixtures.h – Beispielnachrichten des Servers (erfundene Räume und Geräte, wie doc/protocol.md) */
#pragma once

static const char LAYOUT[] =
    "{\"t\":\"layout\",\"rev\":\"b7c2e1\","
    "\"rooms\":[{\"id\":\"r1\",\"name\":\"Lounge\",\"icon\":\"sofa\"},{\"id\":\"r2\",\"name\":\"Atelier\"}],"
    "\"favorites\":[\"d17\",\"d20\",\"d99\"],"
    "\"devices\":["
    "{\"id\":\"d17\",\"room\":\"r1\",\"type\":\"light\",\"name\":\"Decke\","
    " \"props\":{\"on\":{\"w\":true},\"brightness\":{\"w\":true,\"min\":0,\"max\":100,\"step\":1,\"unit\":\"%\"}}},"
    "{\"id\":\"d18\",\"room\":\"r1\",\"type\":\"blind\",\"name\":\"Fenster\","
    " \"props\":{\"position\":{\"w\":true,\"min\":0,\"max\":100,\"step\":5,\"unit\":\"%\"},\"stop\":{\"w\":true},"
    "  \"moving\":{\"values\":[\"up\",\"down\",\"stop\"]}}},"
    "{\"id\":\"d19\",\"room\":\"r2\",\"type\":\"thermostat\",\"name\":\"Heizkörper\","
    " \"props\":{\"setpoint\":{\"w\":true,\"min\":5,\"max\":30,\"step\":0.5,\"unit\":\"°C\"},"
    "  \"actual\":{\"unit\":\"°C\"},\"mode\":{\"w\":true,\"values\":[\"auto\",\"eco\",\"off\"]},\"future\":{}}},"
    "{\"id\":\"d20\",\"room\":null,\"type\":\"scene\",\"name\":\"Gute Nacht\",\"props\":{\"trigger\":{\"w\":true}}},"
    "{\"id\":\"d21\",\"room\":\"r2\",\"type\":\"teleporter\",\"name\":\"Neu\",\"props\":{\"on\":{}}}"
    "]}";

static const char SNAP[] =
    "{\"t\":\"snap\",\"vals\":{\"d17\":{\"on\":true,\"brightness\":60},\"d18\":{\"position\":100,\"moving\":\"stop\"},"
    "\"d19\":{\"setpoint\":21,\"actual\":20.4,\"mode\":\"auto\"},\"d99\":{\"on\":true}}}";
