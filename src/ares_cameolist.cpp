// SPDX-License-Identifier: BSD-4-Clause
// Unlimited cameos in the native Yuri's Revenge (ares/README.md): ported from Antares (vendor/antares/src),
// Copyright (c) 2008+, All Ares Contributors.
//   A sidebar tab holds more than the game's 75 cameos (StripClass::MAX_BUILDABLES). Antares moves each tab's
//   whole list into its own vector (Ext/Rules/Hooks.CameoList.cpp, RulesExt::TabCameos). Here the game's 75
//   entries stay where they are, because MouseClass is saved raw and must keep the original layout. The entries
//   past them go into an overflow store, CAMEO_OVERFLOW a tab (sidebar.cpp's Buildables[n] reads
//   ares::strip_buildable(strip, n)). With Ares off a tab still stops at 75.
//   A saved game keeps the overflow entries in the CAMO chunk. A save with more than 75 cameos in a tab that is
//   loaded without its CAMO chunk (Ares off, or the chunk missing) keeps the first 75.
#include "always.h"
#include "globals.h"
#include "factory.h"
#include "_map.h"
#include "ares_cameolist.h"
#include "ares_hooks.h"
#include "ares_save.h"
#include <string.h>

namespace ares {
namespace {
typedef SidebarClass::StripClass Strip;
typedef SidebarClass::StripClass::BuildType Build;

enum { STRIPS = SidebarClass::STRIPS, BASE = Strip::MAX_BUILDABLES, CAMEO_OVERFLOW = 425 };

// A fixed store, so a reference to an entry stays good while another is reached (x = y between two entries).
Build overflow[STRIPS][CAMEO_OVERFLOW];
Build spare;          // an index past the store: never shown, since Add stops at strip_capacity()
int restored[STRIPS]; // the overflow entries a loaded game brought back
bool told_full;

void blank(Build &b)
{
    b.BuildableID = 0;
    b.BuildableType = RTTI_NONE;
    b.IsAlt = 0;
    b.Factory = NULL;
    b.unknown_10 = 0;
    b.Progress.Set_Rate(0);
    b.Progress.Set_Stage(0);
    b.FlashEndFrame = 0;
}

int strip_index(Strip const *strip)
{
    for (int i = 0; i < STRIPS; ++i)
        if (strip == &Map.Column[i]) return i;
    return -1;
}

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }
}  // namespace

Build &strip_buildable(Strip *strip, int index)
{
    if (index < BASE) return strip->Buildables[index];
    int s = strip_index(strip);
    if (s < 0 || index - BASE >= CAMEO_OVERFLOW) {
        blank(spare);
        return spare;
    }
    return overflow[s][index - BASE];
}

int strip_capacity(Strip const *strip)
{
    int capacity = enabled ? BASE + CAMEO_OVERFLOW : (int)BASE;
    if (enabled && strip && strip->BuildableCount >= capacity && !told_full) {
        told_full = true;
        fprintf(stderr, "ares: sidebar tab %d is full (%d cameos): the rest are left off\n", strip_index(strip), capacity);
    }
    return capacity;
}

// StripClass::Init_Clear: the tab's overflow entries are emptied with its own.
void strip_clear(Strip *strip)
{
    int s = strip_index(strip);
    if (s < 0) return;
    for (int i = 0; i < CAMEO_OVERFLOW; ++i) blank(overflow[s][i]);
}

// The entries a scan over every slot reaches (StripClass::Flash_Cameo): the game's 75, or the tab's count.
int strip_scan_count(Strip const *strip)
{
    return strip->BuildableCount > BASE ? strip->BuildableCount : (int)BASE;
}

// MouseClass::Load, after the game's own entries were read and their factories swizzled: the overflow is
// empty until the CAMO chunk (Ares on) fills it; with Ares off the tabs keep their first 75.
void cameos_raw_loaded()
{
    for (int s = 0; s < STRIPS; ++s) {
        for (int i = 0; i < CAMEO_OVERFLOW; ++i) blank(overflow[s][i]);
        restored[s] = 0;
        if (!enabled && Map.Column[s].BuildableCount > BASE) Map.Column[s].BuildableCount = BASE;
    }
}

// Load_Game, after the ARES stream (or none): a tab counts no more entries than were brought back.
void cameos_after_load()
{
    for (int s = 0; s < STRIPS; ++s) {
        Strip &strip = Map.Column[s];
        if (strip.BuildableCount > BASE + restored[s]) {
            fprintf(stderr, "ares: load: sidebar tab %d had %d cameos, %d restored\n", s, strip.BuildableCount,
                BASE + restored[s]);
            strip.BuildableCount = BASE + restored[s];
            strip.Flag_To_Redraw();
        }
    }
}

int cameos_save(SaveOut &out)
{
    int entries = 0;
    out.i32(STRIPS);
    out.i32((int)sizeof(Build));
    for (int s = 0; s < STRIPS; ++s) {
        int count = Map.Column[s].BuildableCount - BASE;
        if (count < 0) count = 0;
        if (count > CAMEO_OVERFLOW) count = CAMEO_OVERFLOW;
        out.i32(count);
        if (logging()) fprintf(stderr, "ares: sidebar tab %d holds %d cameos\n", s, Map.Column[s].BuildableCount);
        for (int i = 0; i < count; ++i) {
            Build const &b = overflow[s][i];
            out.bytes(&b, sizeof b);
            int factory = -1;
            for (int f = 0; f < Factories.Count(); ++f)
                if (Factories[f] == b.Factory) factory = f;
            out.i32(factory);
            ++entries;
        }
    }
    return entries;
}

int cameos_load(SaveIn &in)
{
    int strips = in.i32(), size = in.i32();
    if (!in.ok || strips != STRIPS || size != (int)sizeof(Build)) {
        fprintf(stderr, "ares: load: CAMO is for another layout (%d tabs, %d-byte entries): not restored\n", strips, size);
        return 0;
    }
    int total = 0;
    for (int s = 0; s < STRIPS && in.ok; ++s) {
        int count = in.i32();
        for (int i = 0; i < count && in.ok; ++i) {
            Build b;
            in.bytes(&b, sizeof b);
            int factory = in.i32();
            if (!in.ok) break;
            if (i >= CAMEO_OVERFLOW) continue;
            b.Factory = factory >= 0 && factory < Factories.Count() ? Factories[factory] : NULL;
            if (factory >= 0 && !b.Factory) ++in.dropped;
            overflow[s][i] = b;
            restored[s] = i + 1;
            ++total;
        }
    }
    if (logging() && total) fprintf(stderr, "ares: load: %d sidebar cameos past the 75 restored\n", total);
    return total;
}
}  // namespace ares
