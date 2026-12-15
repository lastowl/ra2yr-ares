// SPDX-License-Identifier: BSD-4-Clause
// Ares's EMP warheads in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/EMPulse.cpp, Ext/WarheadType/Hooks.cpp BulletClass_Detonate),
// Copyright (c) 2008+, All Ares Contributors.
//   [Warhead] EMP.Duration= frames a hit paralyses what is in its CellSpread (negative: shortens it),
//   EMP.Cap= the most it stacks to (-1, the default: no stacking, the longer wins; 0: no cap),
//   EMP.Sparkles= the animation on the paralysed.
//   [TechnoType] ImmuneToEMP= (default: not EMP-prone, as Ares: infantry unless Cyborg, organic units,
//   buildings without power use or a special function), EMP.Modifier= (multiplies a positive duration),
//   EMP.Threshold= (inair, the default: a paralysed aircraft in the air comes down; yes; no; or a number
//   of frames past which the paralysed is destroyed, negative: only in the air).
// The paralysis is the game's own (EMPLockRemaining, as the vanilla EMPulseClass sets it and
// TechnoClass::AI ends it). A pulse that frees the techno (a negative EMP.Duration) ends it as TechnoClass::AI
// would, there and then (Antares EMPulse::DisableEMPEffect). The trigger events UnderEMP(_ByHouse) and
// RemoveEMP(_ByHouse) are raised as Antares deliverEMPDamage raises them (ares_trigger.cpp trigger_emp).
// Not ported: the armour verses factor, TypeImmune, veteran EMP immunity, a war factory's immunity, team
// release and Ares's radar blackout.
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "rules.h"
#include "globals.h"
#include "anim.h"
#include "animtype.h"
#include "builtype.h"
#include "building.h"
#include "foot.h"
#include "house.h"
#include "infatype.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct WarheadEmp {
    int duration = 0;
    int cap = -1;
    AnimTypeClass *sparkles = nullptr;
};
struct TypeEmp {
    int immune = -1;        // -1: not EMP-prone
    double modifier = 1.0;
    int threshold = -1;     // -1: in the air
};
ExtMap<WarheadTypeClass, WarheadEmp> warheads;
ExtMap<TechnoTypeClass, TypeEmp> types;
int logged = 0;

bool emp_prone(TechnoTypeClass const *type, RTTIType rtti)
{
    if (rtti == RTTI_BUILDINGTYPE) {
        BuildingTypeClass const *b = (BuildingTypeClass const *)type;
        if (b->IsInvisibleInGame) return false;
        if (b->IsPowered && b->Power < 0) return true;
        return b->IsRadar || b->SuperWeapon != SUPER_NONE || b->SuperWeapon2 != SUPER_NONE || b->UndeploysInto
            || b->PowersUnit || b->IsSensorArray || b->IsLaserFencePost || b->GapGenerator;
    }
    if (rtti == RTTI_INFANTRYTYPE) return ((InfantryTypeClass const *)type)->IsCyborg;
    return !type->Organic;
}

int capped(int current, int duration, int cap)
{
    int proposed = current + duration;
    if (duration > 0) {
        if (cap < 0) return duration > current ? duration : current;
        if (cap > 0) { int c = proposed < cap ? proposed : cap; return c > current ? c : current; }
        return proposed;
    }
    return cap < 0 ? proposed : (proposed < cap ? proposed : cap);
}

void paralyse(TechnoClass *techno, WarheadEmp const &emp)
{
    if (techno->RTTI == RTTI_BUILDING) {
        BuildingClass *building = (BuildingClass *)techno;
        building->Power_Off();
        if (building->Class->IsRadar) building->House->RecalcRadar = true;
    } else if (techno->Is_Foot()) {
        FootClass *foot = (FootClass *)techno;
        if (foot->Locomotion) {
            foot->Locomotion->Power_Off();
            if (foot->Locomotion->Is_Moving()) foot->Locomotion->Stop_Moving();
        }
        AnimTypeClass const *spark = emp.sparkles ? emp.sparkles : Rule->EMPulseSparkles;
        if (spark) {
            AnimClass *anim = new AnimClass(spark, foot->Center_Coord(), 0, 0x7FFF);
            if (anim) anim->Attach_To(foot);
        }
    }
}
// The paralysis ends (what TechnoClass::AI does as EMPLockRemaining runs out, plus Ares's recovery mission).
void unparalyse(TechnoClass *techno)
{
    if (techno->RTTI == RTTI_BUILDING) {
        BuildingClass *building = (BuildingClass *)techno;
        if (!building->Class->IsInvisibleInGame) {
            building->Power_On();
            if (building->Class->IsRadar) building->House->RecalcRadar = true;
        }
    } else if (techno->Is_Foot()) {
        FootClass *foot = (FootClass *)techno;
        if (foot->Locomotion) foot->Locomotion->Power_On();
        for (int i = 0; i < Anims.Count(); ++i) {
            AnimClass *anim = Anims[i];
            if (anim && anim->OwnerObject == techno && anim->Type == Rule->EMPulseSparkles) anim->RemainingIterations = 0;
        }
        emp_recovered(foot);
    }
}
}  // namespace

void emp_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *section = warhead.Name();
    WarheadEmp &e = *warheads.find_or_make(&warhead);
    e.duration = ini.Get_Int(section, "EMP.Duration", e.duration);
    e.cap = ini.Get_Int(section, "EMP.Cap", e.cap);
    char text[64];
    if (ini.Get_String(section, "EMP.Sparkles", "", text, sizeof text) && text[0])
        e.sparkles = AnimTypeClass::Find_Or_Make(text);
}

void emp_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

void emp_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[32];
    bool any = false;
    TypeEmp e = types.find(&type) ? *types.find(&type) : TypeEmp();
    if (ini.Get_String(section, "ImmuneToEMP", "", text, sizeof text) && text[0]) {
        e.immune = ini.Get_Bool(section, "ImmuneToEMP", false) ? 1 : 0; any = true;
    }
    if (ini.Get_String(section, "EMP.Modifier", "", text, sizeof text) && text[0]) {
        e.modifier = ini.Get_Float(section, "EMP.Modifier", 1.0); any = true;
    }
    if (ini.Get_String(section, "EMP.Threshold", "", text, sizeof text) && text[0]) {
        if (!strcasecmp(text, "inair")) e.threshold = -1;
        else if (!strcasecmp(text, "yes") || !strcasecmp(text, "true")) e.threshold = 1;
        else if (!strcasecmp(text, "no") || !strcasecmp(text, "false")) e.threshold = 0;
        else e.threshold = atoi(text);
        any = true;
    }
    if (any) *types.find_or_make(&type) = e;
}

void emp_type_removed(TechnoTypeClass const *type) { types.remove(type); }

// BulletClass::Detonate (and GenericWarhead superweapons): an EMP warhead's pulse.
void emp_detonate(WarheadTypeClass const *warhead, Coord const &coord, TechnoClass *firer)
{
    if (!warhead) return;
    WarheadEmp *emp = warheads.find(warhead);
    if (!emp || !emp->duration) return;
    HouseClass *house = firer ? firer->House : NULL;
    int reach = (int)(warhead->SpreadFactor * 256.0f);
    int hit = 0;
    for (int i = Technos.Count() - 1; i >= 0; --i) {
        TechnoClass *techno = Technos[i];
        if (!techno || techno->IsInLimbo || !techno->IsActive || techno->Strength <= 0) continue;
        TechnoTypeClass const *type = techno->Techno_Type_Class();
        if (!type) continue;
        if (techno->RTTI == RTTI_BUILDING && ((BuildingClass *)techno)->Class->IsInvisibleInGame) continue;
        int dist = techno->Center_Coord().Distance_To(coord);
        bool air = techno->In_Air();
        if (techno->RTTI == RTTI_AIRCRAFT && air) dist /= 2;
        if (dist > reach) continue;
        if (house && !warhead_can_affect(warhead, techno, house)) continue;
        if (techno->IsIronCurtained()) continue;
        TypeEmp const *te = types.find(type);
        RTTIType trtti = type->Fetch_RTTI();
        bool immune = te && te->immune >= 0 ? te->immune != 0 : !emp_prone(type, trtti);
        if (immune) continue;
        int duration = emp->duration;
        if (duration > 0 && te) duration = (int)(duration * te->modifier);
        int old = (int)techno->EMPLockRemaining;
        int now = capped(old, duration, emp->cap);
        if (now < 0) now = 0;
        if (now == old) continue;
        techno->EMPLockRemaining = now;
        ++hit;
        if (old > 0 && now == 0) {
            unparalyse(techno);
            trigger_emp(techno, false, firer);
            continue;
        }
        if (old == 0 && now > 0) {
            if (techno->RTTI == RTTI_AIRCRAFT && air) {
                int damage = techno->Strength;
                techno->Take_Damage(damage, 0, Rule->C4Warhead, firer, true);
                continue;
            }
            paralyse(techno, *emp);
            trigger_emp(techno, true, firer);
            if (!techno->IsActive || techno->Strength <= 0) continue;
        }
        int threshold = te ? te->threshold : -1;
        if (threshold != 0 && now > (threshold < 0 ? -threshold : threshold) && (threshold > 0 || air)) {
            int damage = techno->Strength;
            techno->Take_Damage(damage, 0, Rule->C4Warhead, firer, true);
        }
    }
    if (hit && getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20)
        fprintf(stderr, "ares: EMP %s paralysed %d for %d frames\n", warhead->Name(), hit, emp->duration);
}
}  // namespace ares
