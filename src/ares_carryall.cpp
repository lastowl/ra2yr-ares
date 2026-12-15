// SPDX-License-Identifier: BSD-4-Clause
// Ares's carryall limits in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/TechnoType/Body.cpp CarryallCanLift; Ext/Techno/Hooks.cpp
// AircraftClass_GetActionOnObject_CanTote 0x417D75, AircraftClass_Mi_MoveCarryall_CanTote 0x416E37),
// Copyright (c) 2008+, All Ares Contributors.
//   [VehicleType] Carryall.Allowed=: whether a carryall may lift it (default: not Organic= and not
//   NonVehicle=); a unit a parasite is eating is never lifted. [AircraftType] Carryall.SizeLimit=: the
//   largest Size= it lifts (-1 or unset: any). Red Resurrection sets Carryall.Allowed on 101 types.
#include "always.h"
#include "ccini.h"
#include "aircraft.h"
#include "airctype.h"
#include "foot.h"
#include "unit.h"
#include "unittype.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Carry { int allowed = -1; bool size_set = false; int size = -1; };   // allowed -1: unset
ExtMap<TechnoTypeClass, Carry> types;
}  // namespace

void carryall_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    char text[32];
    bool allowed = ini.Get_String(s, "Carryall.Allowed", "", text, sizeof text) && text[0];
    bool size = ini.Get_String(s, "Carryall.SizeLimit", "", text, sizeof text) && text[0];
    if (!allowed && !size) return;
    Carry &c = *types.find_or_make(&type);
    if (allowed) c.allowed = ini.Get_Bool(s, "Carryall.Allowed", c.allowed > 0) ? 1 : 0;
    if (size) { c.size_set = true; c.size = ini.Get_Int(s, "Carryall.SizeLimit", c.size); }
}

void carryall_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// Antares TechnoTypeExt::CarryallCanLift.
bool carryall_can_lift(TechnoClass const *carryall, ObjectClass const *object)
{
    if (!carryall || !object || object->Fetch_RTTI() != RTTI_UNIT) return true;
    UnitClass const *target = (UnitClass const *)object;
    if (target->ParasiteEatingMe) return false;
    UnitTypeClass const *tt = target->Class;
    Carry const *t = types.find(tt);
    bool can = !tt->Organic && !tt->NonVehicle;
    if (t && t->allowed >= 0) can = t->allowed != 0;
    if (!can) return false;
    Carry const *c = types.find(carryall->Techno_Type_Class());
    if (c && c->size_set && c->size != -1) return c->size >= (int)tt->Size;
    return true;
}
}  // namespace ares
