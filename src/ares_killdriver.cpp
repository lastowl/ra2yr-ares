// SPDX-License-Identifier: BSD-4-Clause
// Ares's KillDriver warheads in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/WarheadType/Body.cpp applyKillDriver, Ext/Techno/Body.cpp IsDriverKillable and
// ApplyKillDriver, Hooks.Damage.cpp TechnoClass_ReceiveDamage_Aftermath), Copyright (c) 2008+, All Ares
// Contributors.
//   [Warhead] KillDriver=yes: a vehicle or aircraft it hits (and does not destroy) loses its driver and
//   goes to KillDriver.Owner= (special, the default; civilian/neutral; killer), when its health is at or
//   below KillDriver.KillBelowPercent= (1.0) and KillDriver.Chance= (1.0) allows;
//   KillDriver.RemoveVeterancy=. [TechnoType] ProtectedDriver=yes: the driver dies only at or below
//   ProtectedDriver.MinHealth= (default 0: never; without ProtectedDriver, 1.0).
// The hand-over is the game's own capture (TechnoClass::Captured, as a hijack's), which frees what it
// controls. Not ported: Operator= drivers among passengers, the passengers' ejection, a passive
// owner's Harmless mission, trigger events, the war factory exception.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "airctype.h"
#include "house.h"
#include "houstype.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "scenario.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum Owner { OWNER_SPECIAL, OWNER_CIVILIAN, OWNER_KILLER };
struct KillDriver { double below = 1.0, chance = 1.0; int owner = OWNER_SPECIAL; bool remove_veterancy = false; };
struct Protected { bool on = false; double min_health = -1.0; };
ExtMap<WarheadTypeClass, KillDriver> warheads;
ExtMap<AbstractTypeClass, Protected> types;
int logged = 0;

HouseClass *house_of_type(char const *id)
{
    for (int i = 0; i < Houses.Count(); ++i) {
        HouseClass *house = Houses[i];
        if (house && house->Class && !strcasecmp(((AbstractTypeClass const *)house->Class)->Name(), id)) return house;
    }
    return NULL;
}
}  // namespace

void kill_driver_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *section = warhead.Name();
    char text[32];
    if (!ini.Get_String(section, "KillDriver", "", text, sizeof text) || !text[0]) return;
    if (!ini.Get_Bool(section, "KillDriver", false)) { warheads.remove(&warhead); return; }
    KillDriver &k = *warheads.find_or_make(&warhead);
    k.below = ini.Get_Float(section, "KillDriver.KillBelowPercent", k.below);
    k.chance = ini.Get_Float(section, "KillDriver.Chance", k.chance);
    k.remove_veterancy = ini.Get_Bool(section, "KillDriver.RemoveVeterancy", k.remove_veterancy);
    if (ini.Get_String(section, "KillDriver.Owner", "", text, sizeof text) && text[0]) {
        if (!strcasecmp(text, "killer") || !strcasecmp(text, "invoker")) k.owner = OWNER_KILLER;
        else if (!strcasecmp(text, "civilian") || !strcasecmp(text, "neutral")) k.owner = OWNER_CIVILIAN;
        else k.owner = OWNER_SPECIAL;
    }
}

void kill_driver_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

void protected_driver_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[16];
    bool any = ini.Get_String(section, "ProtectedDriver", "", text, sizeof text) && text[0];
    bool any2 = ini.Get_String(section, "ProtectedDriver.MinHealth", "", text, sizeof text) && text[0];
    if (!any && !any2) return;
    Protected &p = *types.find_or_make(&type);
    if (any) p.on = ini.Get_Bool(section, "ProtectedDriver", false);
    if (any2) p.min_health = ini.Get_Float(section, "ProtectedDriver.MinHealth", 0.0);
}

void protected_driver_removed(AbstractTypeClass const *type) { types.remove(type); }

// Antares TechnoExt::ExtData::IsDriverKillable's type and health checks (the caller checks the Iron Curtain,
// a warp and the war factory): a vehicle or aircraft that may lose its driver at below the given health.
bool driver_killable(TechnoClass const *target, double below)
{
    if (!target) return false;
    RTTIType rtti = target->RTTI;
    if (rtti != RTTI_UNIT && rtti != RTTI_AIRCRAFT) return false;
    TechnoTypeClass const *type = target->Techno_Type_Class();
    if (!type || type->Natural || type->Organic) return false;
    if (rtti == RTTI_AIRCRAFT && (((AircraftTypeClass const *)type)->IsAirportBound || type->Dock.Count() > 0)) return false;
    Protected const *p = types.find(type);
    double max_health = (p && p->min_health >= 0.0) ? p->min_health : ((p && p->on) ? 0.0 : 1.0);
    if (below < max_health) max_health = below;
    return target->Get_Health_Ratio() <= max_health;
}

// TechnoClass::Take_Damage, at its end: the warhead's KillDriver on a target it did not destroy.
void kill_driver(TechnoClass *target, WarheadTypeClass const *warhead, TechnoClass *source)
{
    if (!target || !warhead || !source || !source->House) return;
    KillDriver *k = warheads.find(warhead);
    if (!k) return;
    if (!target->IsActive || target->IsInLimbo || target->Strength <= 0) return;
    RTTIType rtti = target->RTTI;
    if (rtti != RTTI_UNIT && rtti != RTTI_AIRCRAFT) return;
    TechnoTypeClass const *type = target->Techno_Type_Class();
    if (!type || type->Natural || type->Organic) return;
    if (rtti == RTTI_AIRCRAFT && (((AircraftTypeClass const *)type)->IsAirportBound || type->Dock.Count() > 0)) return;
    if (target->IsIronCurtained()) return;
    if (!warhead_can_affect(warhead, target, source->House)) return;
    Protected const *p = types.find(type);
    double max_health = (p && p->min_health >= 0.0) ? p->min_health : ((p && p->on) ? 0.0 : 1.0);
    if (k->below < max_health) max_health = k->below;
    if (target->Get_Health_Ratio() > max_health) return;
    if (k->chance < 1.0 && Scen->RandomNumber(0, 999) >= (int)(k->chance * 1000.0)) return;
    HouseClass *owner = k->owner == OWNER_KILLER ? source->House
        : k->owner == OWNER_CIVILIAN ? house_of_type("Neutral") : house_of_type("Special");
    if (!owner) owner = house_of_type("Neutral");
    if (!owner) return;
    bool passive = owner->Class && owner->Class->IsMultiplayPassive;
    htmisca_set_driver_killed(target, passive);
    if (owner == target->House) return;
    if (k->remove_veterancy) { target->Veterancy.Set_Rookie(true); }
    if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20)
        fprintf(stderr, "ares: KillDriver %s took %s's driver (to %s)\n", warhead->Name(), type->Name(),
            ((AbstractTypeClass const *)owner->Class)->Name());
    target->Captured(owner, false);
    if (passive) target->QueueMission(MISSION_HARMLESS, true);
}
}  // namespace ares
