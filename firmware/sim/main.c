/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * main.c – HomeKnob-PC-Simulator.
 *
 * Fenster, Maus, Ring-Ersatz, Bildschirmfotos und Testabläufe liefert KnobCore (knob_sim.h). Was HomeKnob
 * dazu braucht (Optionen, Netz-Task, Demo), steht in hk_sim.c, auch für KnobOS.
 */
#include "hk_app.h"
#include "hk_sim.h"
#include "knob_sim.h"

int main(int argc, char **argv)
{
    knob_sim_app_t app = {
        .product = "HomeKnob",
        .config_dir = "homeknob",
        .module = hk_module(),
    };
    hk_sim_hooks(&app);
    return knob_sim_run(argc, argv, &app);
}
