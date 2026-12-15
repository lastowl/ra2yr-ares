// SPDX-License-Identifier: BSD-4-Clause
// Ares's residual bug fixes in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Bugfixes.Residual.cpp, Bugfixes.cpp, Bugfixes.Perf.cpp and
// Bugfixes.Buffer.cpp), Copyright (c) 2008+, All Ares Contributors.
//   The helpers here are what the larger of those hooks do; the one-line ones sit in the units' rows
//   (ares/fixups.json, "Antares <hook> (0x...)"). Each call site is behind ares::enabled.
//   Ported here: a free unit's first mission (#446E9F), a passive country's anger (#504796), the layer
//   sort (#551A30), the detail checks that ignore the game speed (#48A634, #5FF86E, #422FCC, #550BCA,
//   #62CEC9, #6D7847), the unit counters' width (#749088), the explosion's cliff collapse (#489562),
//   the animated cursors (#52BA78) and the long type lists (Bugfixes.Buffer.cpp, the 2048 character
//   Ares::readLength).
#include "always.h"
#include "globals.h"
#include "rules.h"
#include "_rules.h"
#include "session.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "object.h"
#include "unit.h"
#include "unittype.h"
#include "cell.h"
#include "layer.h"
#include "ccrand.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

// The frame rate the game measured over the last second and its rules' wanted minimum (logic.cpp,
// mainloop.cpp; declared in the units that use them the same way).
namespace FPSCounter { extern unsigned CurrentFrameRate; }
namespace Detail { unsigned GetMinFrameRate(void); }

namespace ares {
namespace {
enum Kind { K_FREE_UNIT, K_ANGER, K_LAYER, K_DETAILS, K_COUNTER, K_CLIFF, K_LIST, K_COUNT };
int logged[K_COUNT];

bool log_on(Kind kind)
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != NULL;
    return on && logged[kind]++ < 3;
}
}  // namespace

// Antares BuildingClass_Place_FreeUnit_Mission (0x446E9F): a FreeUnit= that is not a harvester has nothing
// to harvest, so it guards the area instead of starting on MISSION_HARVEST.
int residual_free_unit_mission(UnitClass const *unit)
{
    bool harvester = unit && unit->Class && unit->Class->Harvester;
    if (!harvester && log_on(K_FREE_UNIT))
        fprintf(stderr, "ares: free unit %s is no harvester: area guard\n",
                unit && unit->Class ? ((AbstractTypeClass const *)unit->Class)->Name() : "?");
    return harvester ? MISSION_HARVEST : MISSION_GUARD_AREA;
}

// Antares HouseClass_AddAnger_MultiplayPassive (0x504796): outside a campaign nobody gets angry at a
// MultiplayPassive= country (it cannot take part in the fighting); the most-angry pick still runs.
bool residual_anger_skipped(HouseClass const *at)
{
    if (Session.Type == GAME_NORMAL || at == NULL || at->Class == NULL || !at->Class->IsMultiplayPassive) return false;
    if (log_on(K_ANGER)) fprintf(stderr, "ares: no anger at the passive country %s\n", ((AbstractTypeClass const *)at->Class)->Name());
    return true;
}

// Antares LayerClass_YSortReorder (0x551A30): the one bubble sort pass a layer got per frame never
// converged on a big map. Sort a fifteenth of it properly instead (a quarter more, to overlap the next
// slice); the last slice runs to the end.
void residual_layer_sort(LayerClass *layer)
{
    int const count = layer->Count();
    if (count <= 1) return;
    int const step = count / 15;
    int const slice = (int)((unsigned)Frame % 15u);
    int const begin = step * slice;
    int const end = (slice >= 14) ? count : begin + step + step / 4;
    if (end - begin <= 1) return;
    ObjectClass **items = &(*layer)[0];
    // std::sort in Antares; <algorithm> does not build with the port's flags, so the C library's sort.
    qsort(items + begin, end - begin, sizeof(ObjectClass *), [](void const *a, void const *b) -> int {
        int const ya = (*(ObjectClass *const *)a)->Sort_Y();
        int const yb = (*(ObjectClass *const *)b)->Sort_Y();
        return ya < yb ? -1 : (ya > yb ? 1 : 0);
    });
    if (log_on(K_LAYER)) fprintf(stderr, "ares: layer sort of %d objects, slice %d [%d, %d)\n", count, slice, begin, end);
}

// Antares RulesExt::DetailsCurrentlyEnabled (Bugfixes.Perf.cpp's six *_Details hooks): the effects the
// game drops below DetailMinFrameRate stay while the game runs as fast as its speed setting asks
// (60 / GameSpeed frames a second), so a slow game speed does not reduce lasers, particles, spotlights,
// flashes and pixel effects.
bool residual_details_on()
{
    unsigned const current = FPSCounter::CurrentFrameRate;
    int speed = Options.GameSpeed;
    if (speed < 1) speed = 1;
    if (speed > 6) speed = 6;
    unsigned const wanted = (unsigned)(60 / speed);
    if (current >= wanted) {
        if (current < Detail::GetMinFrameRate() && log_on(K_DETAILS))
            fprintf(stderr, "ares: details kept at %u fps (game speed %d wants %u)\n", current, Options.GameSpeed, wanted);
        return true;
    }
    return current >= Detail::GetMinFrameRate();
}

// Antares FixedWidthCounter_ResetWithGivenCount (0x749088; issue #1532): a house's unit counters hold 512
// types; more (Mental Omega has over 1100 building types) wrote past them. The width is cut to 512.
int residual_counter_width(int count)
{
    if ((unsigned)count <= 512u) return count;
    if (log_on(K_COUNTER))
        fprintf(stderr, "ares: one of the internal counters attempted to overflow (given width of %d exceeds "
                        "maximum allowed width of 512); reset to 512\n", count);
    return 512;
}

// Antares DamageArea_DestroyCliff (0x489562): an explosion over a destroyable cliff collapses it with the
// rules' CollapseChance= (the particle beam's own early-out collapse, 0x70CAD8, goes instead).
void residual_cliff_collapse(CellClass *cell)
{
    if (cell == NULL || !cell->Is_Tile_Destroyable_Cliff()) return;
    if (Percent_Chance(Rule->CollapseChance)) {
        if (log_on(K_CLIFF)) fprintf(stderr, "ares: explosion collapses the cliff at %d,%d\n", cell->CellID.X, cell->CellID.Y);
        Map.Collapse_Cliff(cell);
    }
}

// Antares YR_GameInit_Pre (0x52BA78; issues #198, #214, #1380): the paradrop, chronosphere, iron curtain,
// detonate (engineer damage), 0x36 and Ivan bomb cursors animate at 4 frames a step. Applied to the
// game's own table entry before the INI's [MouseCursors] fields (ares_cursor.cpp base()).
int residual_cursor_rate(int index, int rate)
{
    switch (index) {
        case 0x26:  // IvanBomb
        case 0x2F:  // ParaDrop
        case 0x33:  // Detonate
        case 0x36:  // Cursor_36
        case 0x39:  // IronCurtain
        case 0x3A:  // Chronosphere
            return 4;
    }
    return rate;
}

// Bugfixes.Buffer.cpp (issue 193): the lists Ares reads itself take up to Ares::readLength characters; the
// game's TGet_TypeList stops at 127. Called by findmake.h's TGet_TypeList_Long when a value is longer.
void residual_long_list(char const *section, char const *entry, int length)
{
    if (log_on(K_LIST)) fprintf(stderr, "ares: [%s] %s= read whole (%d characters; the game stops at 127)\n", section, entry, length);
}
}  // namespace ares
