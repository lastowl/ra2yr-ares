// SPDX-License-Identifier: BSD-4-Clause
// Ares's building art lists in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/BuildingType/Body.cpp, its MuzzleFlash and DamageFireOffset reading),
// Copyright (c) 2008+, All Ares Contributors.
//   MuzzleFlash0..N (N: MaxNumberOccupants - 1): the game keeps 10 in BuildingTypeClass::MuzzleFlash
//   but read MaxNumberOccupants of them into it, so Mental Omega's CAFORT (20 occupants) wrote 10 past
//   its end; the game now reads 10 there and the rest come from here.
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "builtype.h"
#include "ext_map.h"
#include <stdio.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { MAX_FLASH = 64 };
struct BuildArt { Point2D flash[MAX_FLASH]; int count = 0; };
ExtMap<BuildingTypeClass, BuildArt> exts;
}  // namespace

// BuildingTypeClass::Read_INI, after its own 10 (art INI, the type's graphic's section).
void building_art_read(BuildingTypeClass &type)
{
    int count = type.MaxNumberOccupants;
    if (count <= 10) { exts.remove(&type); return; }
    if (count > MAX_FLASH) count = MAX_FLASH;
    BuildArt &art = *exts.find_or_make(&type);
    art.count = count;
    char key[32];
    for (int i = 0; i < count; ++i) {
        snprintf(key, sizeof key, "MuzzleFlash%d", i);
        Point2D p = ArtINI.Get_Point(type.Graphic_Name(), key, Point2D(0xFFFF, 0xFFFF));
        art.flash[i] = (p.X == 0xFFFF && p.Y == 0xFFFF) ? Point2D(0, 0) : p;
    }
}

void building_art_removed(BuildingTypeClass const *type) { exts.remove(type); }

// BuildingClass's reads of MuzzleFlash[i]: past the game's 10, Ares's list (or 0,0).
Point2D muzzle_flash(BuildingTypeClass const *type, int index)
{
    if (index < 0) index = 0;
    if (BuildArt *art = exts.find(type)) {
        if (index < art->count) return art->flash[index];
        return Point2D(0, 0);
    }
    if (index < 10) return type->MuzzleFlash[index];
    return Point2D(0, 0);
}
}  // namespace ares
