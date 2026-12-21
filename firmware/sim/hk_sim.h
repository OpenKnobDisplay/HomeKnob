/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_sim.h – App HomeKnob im PC-Simulator (knob_sim.h aus KnobCore).
 *
 * hk_sim_hooks() trägt Optionen (--server, --hk-write, --hk-demo), den Start des Netz-Tasks und die Demo in
 * app ein. Die Optionen haben eigene Namen, damit sie in KnobOS nicht mit denen anderer Apps kollidieren.
 */
#pragma once

#include "knob_sim.h"

void hk_sim_hooks(knob_sim_app_t *app);
