// SPDX-License-Identifier: BSD-4-Clause
// Ares's Tiberium storage and spills in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/House/Hooks.cpp HouseClass_GiveTiberium_Storage, BuildingClass_Destroy_Refinery,
// UnitClass_Mi_Unload_Storage, InfantryClass_Slave_UnloadAt_Storage; Ext/Techno/Body.cpp RefineTiberium/
// DepositTiberium; Ext/Techno/Hooks.cpp TechnoClass_ReceiveDamage_SpillTiberium; Ext/Building/Hooks.cpp
// BuildingClass_GetPipFillLevel_Tiberium, TechnoClass_DrawPipscale_SkipSkipTiberium), Copyright (c) 2008+, All
// Ares Contributors.
//   [TechnoType] Refinery.UseStorage= (no): the ore a harvester or slave unloads here goes into the owner's
//     silos (Storage=) as in Tiberian Sun instead of straight onto the bank; the purifier bonus is always paid
//     out. Such a refinery shows its storage pips.
//   TiberiumSpill= (no): a destroyed unit carrying ore spills some of it around (up to 9 bails, as full as it
//     was), a destroyed building spills what it stored bail by bail; without it the building's ore is lost.
// HouseClass::Give_Tiberium stores the ore in the silos for a human player or in a campaign (Tiberian Sun's,
// which Yuri's Revenge reduced to paying it out), up to the house's capacity; the computer is paid.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "coord.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "scenario.h"
#include "session.h"
#include "special.h"
#include "storage.h"
#include "techno.h"
#include "techtype.h"
#include "tiberium.h"
#include "ext_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct StoreType {
    bool spill = false;         // TiberiumSpill=
    bool use_storage = false;   // Refinery.UseStorage=
};
ExtMap<TechnoTypeClass, StoreType> types;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

StoreType const *store_of(TechnoTypeClass const *type) { return type ? types.find(type) : nullptr; }

int told = 0;

// HouseClass::Silo_Redraw_Check (private): the silos are redrawn when their quarter of fullness changes.
void silo_redraw(HouseClass *house, int oldtib, int oldcap)
{
    int oldratio = oldcap ? (int)((double)oldtib / oldcap * 4.0 + 0.5) : 0;
    int newratio = house->Capacity ? (int)((double)house->Tiberium.Get_Total_Amount() / house->Capacity * 4.0 + 0.5) : 0;
    if (oldratio == newratio) return;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass *b = house->Buildings[i];
        if (b && !b->IsInLimbo && b->Class->IsSiloDamage) b->Mark(MARK_CHANGE);
    }
}
}  // namespace

void storage_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    char text[8];
    bool any = (ini.Get_String(s, "TiberiumSpill", "", text, sizeof text) && text[0])
               || (ini.Get_String(s, "Refinery.UseStorage", "", text, sizeof text) && text[0]);
    if (!any && !types.find(&type)) return;
    StoreType &e = *types.find_or_make(&type);
    e.spill = ini.Get_Bool(s, "TiberiumSpill", e.spill);
    e.use_storage = ini.Get_Bool(s, "Refinery.UseStorage", e.use_storage);
}

void storage_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// 0x4F9610: HouseClass::Give_Tiberium (Tiberian Sun's, restored).
float house_give_tiberium(HouseClass *house, float amount, int slot)
{
    float given = amount;
    house->PointTotal += (int)(amount * 5.0f);
    if (Session.Type == GAME_NORMAL || house->IsHuman) {
        // the old values are needed for the silo update
        int last = (int)house->Tiberium.Get_Total_Amount();
        int capacity = house->Capacity;
        if (amount > capacity - last) amount = (float)(capacity - last);
        float stored = 0.0f;
        for (int i = 0; i < house->Buildings.Count() && amount > 0.0f; ++i) {
            BuildingClass *b = house->Buildings[i];
            int storage = b ? b->Class->Capacity : 0;
            if (!b || b->IsInLimbo || storage <= 0) continue;
            float room = storage - b->Storage.Get_Total_Amount();
            if (room <= 0.0f) continue;
            if (room > amount) room = amount;
            b->Storage.Increase_Amount(room, slot);
            house->Tiberium.Increase_Amount(room, slot);
            amount -= room;
            stored += room;
        }
        silo_redraw(house, last, capacity);
        if (logging() && told < 10) {
            ++told;
            fprintf(stderr, "ares: h%d stored %.0f of %.0f ore in its silos (%d of %d)\n", house->HeapID, stored, given,
                (int)house->Tiberium.Get_Total_Amount(), house->Capacity);
        }
    } else if (slot >= 0 && slot < Tiberiums.Count()) {
        // just add the money: the only logic Yuri's Revenge has
        house->Credits += (int)(amount * Tiberiums[slot]->CreditValue * house->Class->IncomeMult);
    }
    return given;
}

// Antares TechnoExt::DepositTiberium (0x73E4A2, 0x522D75): the purified bonus always on the bank, the ore
// itself into the silos with Refinery.UseStorage=, else on the bank too.
void deposit_tiberium(TechnoClass *refinery, float amount, float bonus, int slot)
{
    HouseClass *house = refinery ? refinery->House : nullptr;
    if (!house || slot < 0 || slot >= Tiberiums.Count()) return;
    TiberiumClass const *tib = Tiberiums[slot];
    int value = 0;
    if (bonus > 0.0f) value += (int)(bonus * tib->CreditValue * house->Class->IncomeMult);
    if (amount > 0.0f) {
        StoreType const *e = store_of(refinery->Techno_Type_Class());
        if (!e || !e->use_storage) {
            value += (int)(amount * tib->CreditValue * house->Class->IncomeMult);
        } else {
            house->Give_Tiberium(amount, slot);
            static int said = 0;
            if (logging() && said++ < 10)
                fprintf(stderr, "ares: %s Refinery.UseStorage: %.0f ore to the silos\n", refinery->Techno_Type_Class()->Name(), amount);
        }
    }
    if (value > 0) house->Refund_Money(value);
}

// 0x441B30: a destroyed building's stored ore leaves its owner's account at once; TiberiumSpill= spreads it bail
// by bail around the building.
void refinery_destroyed(BuildingClass *building)
{
    StorageClass &store = building->Storage;
    if (store.Get_Total_Amount() < 1.0f) return;
    StoreType const *e = store_of(building->Class);
    bool spill = e && e->spill;
    int spilled = 0;
    for (int slot = 0; slot < 4; ++slot) {
        float amount = ceilf(store.Get_Amount(slot));
        if (amount <= 0.0f) continue;
        store.Decrease_Amount(amount, slot);
        building->House->Tiberium.Decrease_Amount(amount, slot);
        if (!spill) continue;
        for (int bail = (int)amount; bail; --bail) {
            int distance = Scen->RandomNumber(CELL_LEPTON, 3 * CELL_LEPTON);
            Coord coord = Coord_Scatter(building->PositionCoord, distance, true);
            Map[coord].Place_Tiberium((TiberiumType)slot, 1);
            ++spilled;
        }
    }
    if (logging()) fprintf(stderr, "ares: %s destroyed with stored ore, %d bails spilled\n", building->Class->Name(), spilled);
}

// 0x702200: a destroyed unit with TiberiumSpill= spills the ore it carried.
void techno_spill_tiberium(TechnoClass *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    StoreType const *e = store_of(type);
    if (!e || !e->spill || techno->Fetch_RTTI() == RTTI_BUILDING) return;
    double stored = techno->Storage.Get_Total_Amount();
    if (stored <= 0.0 || Scen->Special.IsHarvesterImmune) return;
    // don't spill more than it can hold; about half full, recalculated if possible
    double most = 9.0;
    if (most > type->Capacity) most = type->Capacity;
    int value = (int)(most / 2);
    if (type->Capacity > 0) value = (int)(stored / type->Capacity * most);
    CellClass &center = Map[techno->Center_Coord()];
    static FacingType const around[] = {FACING_NONE, FACING_E, FACING_NW, FACING_NE, FACING_S, FACING_SE, FACING_N, FACING_SW, FACING_W};
    int spilled = 0;
    for (FacingType face : around) {
        if (value <= 0) break;
        int amount = Scen->RandomNumber(0, 2);
        CellClass &cell = face == FACING_NONE ? center : center.Adjacent_Cell(face);
        cell.Place_Tiberium((TiberiumType)0, amount);
        value -= amount;
        spilled += amount;
    }
    if (logging()) fprintf(stderr, "ares: %s destroyed, %d bails of its ore spilled\n", type->Name(), spilled);
}

// 0x44D755: a building's tiberium pips: its own storage, else the house's.
int storage_pips(BuildingClass const *building)
{
    BuildingTypeClass const *type = building->Class;
    double amount = 0.0;
    if (type->Capacity > 0) amount = building->Storage.Get_Total_Amount() / type->Capacity;
    else if (building->House && building->House->Capacity > 0)
        amount = building->House->Tiberium.Get_Total_Amount() / building->House->Capacity;
    return (int)(type->Max_Pips() * amount);
}

// 0x709B4E: a building's tiberium pip scale is drawn, except a refinery's that does not use its storage.
bool storage_show_pips(TechnoTypeClass const *type)
{
    if (!type || type->Fetch_RTTI() != RTTI_BUILDINGTYPE) return true;
    BuildingTypeClass const *b = (BuildingTypeClass const *)type;
    if ((b->IsRefinery || b->ResourceDestination) && b->Capacity > 0) {
        StoreType const *e = store_of(type);
        return e && e->use_storage;
    }
    return true;
}
}  // namespace ares
