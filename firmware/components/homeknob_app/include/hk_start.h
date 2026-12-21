/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_start.h – App HomeKnob auf dem Gerät starten (nur ESP-IDF).
 *
 * Die Firmware HomeKnob (main/main.c) und KnobOS nutzen dasselbe: hk_knob_app() beschreibt die App für
 * knob_start() (Modul, Start, WLAN-Haken). hostname bleibt leer, den legt die Firmware fest.
 */
#pragma once

#include "knob_main.h"

/** Die App HomeKnob für knob_start(). */
const knob_app_t *hk_knob_app(void);
