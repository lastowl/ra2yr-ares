// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-side sidebar files in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Side/Body.cpp SidebarMixFileIndex, SidebarYuriFileNames; Hooks.cpp
// Sides_MixFileIndex 0x534FB1, Sides_MixFileYuriFiles 0x72FA1A, 0x72FBC0), Copyright (c) 2008+,
// All Ares Contributors.
//   [<Side>] Sidebar.MixFileIndex=n: the side's sidebar archives are SIDEC<n>MD.MIX and SIDEC<n>.MIX
//   (the game: the side's number plus one, Yuri's side taking the Soviets' 2).
//   [<Side>] Sidebar.YuriFileNames=yes: the sidebar's radar shapes and palettes are the files the
//   game gives only Yuri's side. Mental Omega sets both on its four sides: without them a Soviet
//   player's radar logo was drawn from the wrong art with the wrong palette, and Yuri's sidebar was
//   the Soviets'.
// Ares's defaults go by the side's name: Nod (the Soviets) 2, ThirdSide (Yuri) 2 with Yuri's file
// names, any other 1 (the game's own picks for its three).
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "globals.h"
#include "side.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct SideFiles { bool read; int mix; bool yuri; };
enum { SIDES_MAX = 32 };
SideFiles by_side[SIDES_MAX];

SideFiles const *files(int side)
{
    if (!enabled || side < 0 || side >= SIDES_MAX || side >= Sides.Count() || !RuleINI) return NULL;
    SideFiles &f = by_side[side];
    if (!f.read) {
        f.read = true;
        char const *name = Sides[side]->Name();
        if (!strcasecmp(name, "Nod")) { f.mix = 2; f.yuri = false; }
        else if (!strcasecmp(name, "ThirdSide")) { f.mix = 2; f.yuri = true; }
        else { f.mix = 1; f.yuri = false; }
        f.mix = RuleINI->Get_Int(name, "Sidebar.MixFileIndex", f.mix);
        f.yuri = RuleINI->Get_Bool(name, "Sidebar.YuriFileNames", f.yuri);
        if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: side %s sidebar SIDEC%02d, Yuri file names %s\n", name, f.mix, f.yuri ? "yes" : "no");
    }
    return &f;
}
}  // namespace

// Prep_For_Side: the sidebar archives' number less one for the side (the game's `disk`), or -2 to leave the
// game's pick (Ares off, or no such side).
int side_sidebar_disk(int side)
{
    SideFiles const *f = files(side);
    return f ? f->mix - 1 : -2;
}

// The sidebar's shapes and palettes: whether the player's side takes Yuri's file names (-1: leave the game's
// test).
int side_yuri_files(int side)
{
    SideFiles const *f = files(side);
    return f ? (f->yuri ? 1 : 0) : -1;
}
}  // namespace ares
