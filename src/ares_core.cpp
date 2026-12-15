// SPDX-License-Identifier: BSD-4-Clause
// Ares's switch (ares/README.md): on for a mod set to run with Ares (platform/sdl/main.cpp, the Mods
// screen's per-mod setting), or RA2_NATIVE_ARES=1 (tests). Off: every hook site runs the game's code.
#include <stdio.h>
#include <stdlib.h>

namespace ares {
bool enabled = false;
}

extern "C" void ra2_ares_enable(int on)
{
    const char *env = getenv("RA2_NATIVE_ARES");
    if (env && *env) on = atoi(env) != 0;
    ares::enabled = on != 0;
    fprintf(stderr, "ares: %s (Antares, Ares 3.0p1 reconstruction; bullet area)\n", ares::enabled ? "on" : "off");
}
