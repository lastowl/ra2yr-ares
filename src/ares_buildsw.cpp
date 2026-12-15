// SPDX-License-Identifier: BSD-4-Clause
// Ares's SuperWeapons= on a building type in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/BuildingType/Body.cpp GetSuperWeaponIndex, Ext/Building/Body.cpp
// HasSuperWeapon), Copyright (c) 2008+, All Ares Contributors.
//   [Building] SuperWeapons=a,b,...: superweapons the building grants past its SuperWeapon= and
//   SuperWeapon2= (the game's two). A superweapon's AuxBuilding= still applies. Mental Omega gives 13
//   buildings a third or more (its Nuclear Reactor upgrade: four).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "super.h"
#include "suprtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { SUPERS_MAX = 16 };
// The names are kept and looked up at the first use: a building can be read before the superweapon list.
struct Supers { int count = 0; char names[SUPERS_MAX][32]; int index[SUPERS_MAX]; bool resolved = false; };
ExtMap<AbstractTypeClass, Supers> types;

Supers const *resolved(BuildingTypeClass const *type)
{
    Supers *s = type ? types.find(type) : NULL;
    if (!s || s->resolved) return s;
    s->resolved = true;
    int kept = 0;
    for (int i = 0; i < s->count; ++i) {
        int index = SuperWeaponTypeClass::From_Name(s->names[i]);
        if (index >= 0) s->index[kept++] = index;
        else if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: [%s] SuperWeapons: no superweapon %s\n", type->Name(), s->names[i]);
    }
    s->count = kept;
    return s;
}
}  // namespace

void building_supers_read(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char text[512];
    if (!ini.Get_String(type.Name(), "SuperWeapons", "", text, sizeof text)) return;
    Supers &s = *types.find_or_make(&type);
    s.count = 0;
    s.resolved = false;
    for (char *name = strtok(text, ", \t"); name && s.count < SUPERS_MAX; name = strtok(NULL, ", \t"))
        if (*name) snprintf(s.names[s.count++], sizeof s.names[0], "%s", name);
    if (!s.count) types.remove(&type);
}

void building_supers_removed(AbstractTypeClass const *type) { types.remove(type); }

int building_type_super_count(BuildingTypeClass const *type)
{
    Supers const *s = resolved(type);
    return s ? s->count : 0;
}

// An upgrade's (or any building type's) list: the AuxBuilding is the building's own check.
bool building_type_has_super(BuildingTypeClass const *type, int index)
{
    Supers const *s = resolved(type);
    if (!s) return false;
    for (int i = 0; i < s->count; ++i) if (s->index[i] == index) return true;
    return false;
}

// BuildingClass::FirstActiveSWIdx's rule, for SuperWeapons=: the superweapon's AuxBuilding must be owned.
bool building_has_super(BuildingClass const *building, int index)
{
    if (!building || !building_type_has_super(building->Class, index)) return false;
    BuildingTypeClass const *aux = SuperWeaponTypes[index]->AuxBuilding;
    return !(aux != NULL && building->House && building->House->ABQuantity.Value(aux->HeapID) == 0);
}
}  // namespace ares
