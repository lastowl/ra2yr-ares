// SPDX-License-Identifier: BSD-4-Clause
// More of Ares's bug fixes in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Bugfixes.cpp), Copyright (c) 2008+, All Ares Contributors.
//   INIClass_GetPipIdx (0x4748A0): a pip (Pip=, PipColor and the like) may also be given as a number; an
//     unknown name keeps the default instead of turning green.
//   DropPodLocomotionClass_ILocomotion_Process_Report (0x4B5F9E): a DropPodWeapon= without a Report= sound
//     no longer picks from an empty list.
//   DSurface_FillRectWithColor (0x621B80): a translucent rectangle is clipped to the surface it is drawn on.
//   ObjectTypeClass_UnloadPipsSHP (0x5F77F0): loose PIPBRD/PIPS/PIPS2/TALKBUBL.SHP files are freed as the
//     byte buffers they were loaded into.
//   BuildingClass_Place_SkipFreeUnits (0x446AAF, Ext/SWType/Hooks.Legacy.cpp): a building's FreeUnit= and
//     its pad aircraft come with its first placing only, not again when it is placed anew (chronoshifted).
#include "always.h"
#include "ccini.h"
#include "building.h"
#include "techno.h"
#include "ext_map.h"
#include "ares_save.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
// CCINIClass::Get_PipEnum: not one of the names: a number, else the default.
int pip_parse(char const *text, int fallback, char const *section, char const *entry)
{
    char const *p = text;
    while (*p == ' ' || *p == '\t') ++p;
    char *end = nullptr;
    long value = strtol(p, &end, 10);
    if (end != p) {
        while (*end == ' ' || *end == '\t') ++end;
        if (!*end) return (int)value;
    }
    if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: could not parse pip at [%s]%s=%s\n", section, entry, text);
    return fallback;
}

// ODFillRectTrans: the rectangle clipped to the surface; false if nothing is left.
bool clip_fill(int &x, int &y, int &width, int &height, int surface_width, int surface_height)
{
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (x + width > surface_width) width = surface_width - x;
    if (y + height > surface_height) height = surface_height - y;
    return width > 0 && height > 0;
}

// ---- free units once (Antares BuildingExt FreeUnits_Done) ----

namespace {
ExtMap<BuildingClass, bool> free_done;
}

// BuildingClass::Place: true the first time the building is placed (its free units are due).
bool building_free_units_once(BuildingClass *building)
{
    if (free_done.find(building)) {
        if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: %s placed again, no free units\n", building->Class->Name());
        return false;
    }
    *free_done.find_or_make(building) = true;
    return true;
}

// ~TechnoClass: by address only (no virtual calls there).
void bugfix2_techno_removed(TechnoClass const *techno)
{
    if (techno && free_done.size()) free_done.remove(static_cast<BuildingClass const *>(static_cast<void const *>(techno)));
    if (techno) small_techno_removed(techno);
}

void bugfix2_after_load() { free_done.clear(); small_after_load(); }

int bugfix2_save(SaveOut &out)
{
    int count = (int)free_done.size();
    out.i32(count);
    free_done.each([&](BuildingClass const *b, bool *) { out.techno(b); });
    return count;
}

int bugfix2_load(SaveIn &in)
{
    int count = in.i32(), restored = 0;
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        if (!techno || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        *free_done.find_or_make((BuildingClass *)techno) = true;
        ++restored;
    }
    return restored;
}
}  // namespace ares
