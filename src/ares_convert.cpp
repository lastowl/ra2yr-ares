// SPDX-License-Identifier: BSD-4-Clause
// Ares's type conversions in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Body.cpp TechnoExt::UpdateType; Ext/Techno/Hooks.Convert.cpp
// UnitClass_Mi_Unload_SimpleDeployer 0x73DE90; Ext/Techno/Hooks.cpp TechnoClass_Update 0x6F9E50;
// Ext/TechnoType/Body.cpp Convert.*), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] Convert.Deploy=<type>: an IsSimpleDeployer vehicle that has just deployed becomes that
//   type instead (and counts as not deployed): Mental Omega's two-mode vehicles (TRIKE/TRIKE2, BURA/BURA2,
//   SUB/SUB2, ...), 28 types.
//   Convert.Water=<type>, Convert.Land=<type>: the techno becomes the water one while over water or beach
//   (not on a bridge) and the land one anywhere else (ROBO/ROBOW, REAP/REAPL, MSA/MSAW).
//   Convert.Script=<type>: team script action 68 ConvertType turns the member into it (Antares
//   ScriptExt::Handled; ares_trigger.cpp): Mental Omega's campaign maps (STARDUST* in AHAMARTIA, EMIGDAL, ...).
// The change is in place (TechnoExt::UpdateType): the house's counts move from the old type to the new, the
// health ratio is kept, ammo is capped at the new type's, the facings take the new ROT, the barrel the new
// FireAngle, the locomotor is replaced when the new type names another, and the old type's own attached
// effect goes (ares_attach.cpp attach_type_changed) so the new type's goes on.
// The names are looked up each time a conversion is due (a type is found among the techno's own kind: a
// vehicle only becomes a vehicle type), so nothing points at a type that has gone.
// Promote.VeteranType / Promote.EliteType use the same change (ares_promote.cpp).
// Not ported: Ares's spotlight (Is_Spotlighted) and TurretROT= (both not in this port: the turret takes ROT).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "aircraft.h"
#include "airctype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "ipiggy.h"
#include "map.h"
#include "techno.h"
#include "techtype.h"
#include "temporal.h"
#include "unit.h"
#include "unittype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { TYPE_NAME_MAX = 32 };
struct TypeConvert {
    char deploy[TYPE_NAME_MAX];
    char water[TYPE_NAME_MAX];
    char land[TYPE_NAME_MAX];
    char script[TYPE_NAME_MAX];
    TypeConvert() { deploy[0] = water[0] = land[0] = script[0] = 0; }
};
ExtMap<TechnoTypeClass, TypeConvert> types;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

// Reads one Convert key into name when present ("none" clears it); whether it was.
bool read_name(CCINIClass &ini, char const *section, char const *key, char *name)
{
    char text[TYPE_NAME_MAX];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    if (!strcmpi(text, "none") || !strcmpi(text, "<none>")) name[0] = 0;
    else { strncpy(name, text, TYPE_NAME_MAX - 1); name[TYPE_NAME_MAX - 1] = 0; }
    return true;
}

// The type of that name of the techno's own kind (Antares UpdateType refuses any other), or NULL.
TechnoTypeClass const *same_kind(TechnoClass const *techno, char const *name)
{
    if (!name || !name[0]) return NULL;
    int i;
    switch (techno->Fetch_RTTI()) {
    case RTTI_UNIT:
        i = UnitTypeClass::From_Name(name);
        return i >= 0 && i < UnitTypes.Count() ? UnitTypes[i] : NULL;
    case RTTI_INFANTRY:
        i = InfantryTypeClass::From_Name(name);
        return i >= 0 && i < InfantryTypes.Count() ? InfantryTypes[i] : NULL;
    case RTTI_AIRCRAFT:
        i = AircraftTypeClass::From_Name(name);
        return i >= 0 && i < AircraftTypes.Count() ? AircraftTypes[i] : NULL;
    default:
        return NULL;
    }
}

TechnoTypeClass const *target(TechnoClass const *techno, char const *name, char const *key)
{
    TechnoTypeClass const *to = same_kind(techno, name);
    static int told = 0;
    if (!to && name[0] && logging() && told < 10) {
        ++told;
        fprintf(stderr, "ares: [%s] %s=%s: no such type of its kind\n", techno->Techno_Type_Class()->Name(), key, name);
    }
    return to;
}
}  // namespace

void convert_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    TypeConvert c = types.find(&type) ? *types.find(&type) : TypeConvert();
    bool any = read_name(ini, section, "Convert.Deploy", c.deploy);
    any |= read_name(ini, section, "Convert.Water", c.water);
    any |= read_name(ini, section, "Convert.Land", c.land);
    any |= read_name(ini, section, "Convert.Script", c.script);
    if (any) *types.find_or_make(&type) = c;
}

void convert_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// The techno becomes the type of that name of its own kind (Promote.VeteranType / EliteType, ares_promote.cpp).
bool convert_to_named(TechnoClass *techno, char const *name, char const *key)
{
    TechnoTypeClass const *to = techno ? target(techno, name, key) : NULL;
    return to && convert_techno(techno, to);
}

// Antares TechnoExt::UpdateType: the techno (infantry, vehicle or aircraft) becomes type to, in place.
bool convert_techno(TechnoClass *techno, TechnoTypeClass const *to)
{
    if (!techno || !to) return false;
    TechnoTypeClass const *from = techno->Techno_Type_Class();
    if (!from || from == to) return false;
    RTTIType kind = techno->Fetch_RTTI();
    RTTIType want = kind == RTTI_UNIT ? RTTI_UNITTYPE : kind == RTTI_INFANTRY ? RTTI_INFANTRYTYPE
                  : kind == RTTI_AIRCRAFT ? RTTI_AIRCRAFTTYPE : RTTI_NONE;
    if (want == RTTI_NONE || to->Fetch_RTTI() != want) return false;

    // Its temporal weapon lets go (a detach would leave the victim frozen).
    if (TemporalClass *temporal = techno->TemporalImUsing)
        if (temporal->Target) temporal->LetGo();

    HouseClass *house = techno->House;
    double ratio = from->MaxStrength > 0 ? (double)techno->Strength / from->MaxStrength : 1.0;
    if (house) {
        if (!techno->IsInLimbo) house->Tracking_Active_Remove(techno, false);
        house->Tracking_Remove(techno);
    }

    switch (kind) {
    case RTTI_UNIT: ((UnitClass *)techno)->Class = (UnitTypeClass *)to; break;
    case RTTI_INFANTRY: ((InfantryClass *)techno)->Class = (InfantryTypeClass *)to; break;
    default: ((AircraftClass *)techno)->Class = (AircraftTypeClass *)to; break;
    }
    techno->Set_Health_Ratio(ratio);
    techno->EstimatedHealth = techno->Strength;

    if (house) {
        house->Tracking_Add(techno);
        if (!techno->IsInLimbo) house->Tracking_Active_Add(techno, true);
        house->IsRecalcNeeded = true;
    }

    // The old type's own attached effect goes with it (Antares: AttachedEffects erase, RecalculateStats).
    attach_type_changed(techno, from);
    if (from->IsCloakable != to->IsCloakable && techno->IsCloakable == from->IsCloakable)
        techno->IsCloakable = to->IsCloakable;

    if (to->MaxAmmo < techno->Ammo) techno->Ammo = to->MaxAmmo;

    techno->PrimaryFacing.Set_ROT(to->ROT);
    techno->SecondaryFacing.Set_ROT(to->ROT);
    // The barrel would keep the old type's angle until it next fires.
    if (kind == RTTI_UNIT) techno->BarrelPitch.Set(DirType(0x4000 - (to->FireAngle << 8)));

    FootClass *foot = (FootClass *)techno;
    if (memcmp(&to->Locomotor, &from->Locomotor, sizeof to->Locomotor)) {
        IPiggybackPtr piggy(foot->Locomotion);
        if (piggy != NULL && piggy->Is_Piggybacking()) {
            // A magnetron or similar holds it: its own locomotor comes back when that ends.
            if (logging()) fprintf(stderr, "ares: Convert %s -> %s: locomotor kept (piggybacked)\n", from->Name(), to->Name());
        } else {
            ILocomotionPtr locomotion(to->Locomotor, NULL, CLSCTX_ALL);
            if (locomotion != NULL) {
                locomotion->Link_To_Object(foot);
                foot->Locomotion = locomotion;
            }
        }
    }
    static int told = 0;
    if (logging() && told < 40) {
        ++told;
        fprintf(stderr, "ares: Convert %s -> %s (strength %d/%d)\n", from->Name(), to->Name(), techno->Strength, to->MaxStrength);
    }
    return true;
}

// UnitClass::Do_MISSION_UNLOAD, a simple deployer after its Deploy()/Undeploy() step (Antares
// UnitClass_Mi_Unload_SimpleDeployer 0x73DE90): deployed, it becomes its Convert.Deploy type, not deployed.
void convert_deploy(TechnoClass *unit)
{
    if (!unit || unit->Fetch_RTTI() != RTTI_UNIT) return;
    UnitClass *u = (UnitClass *)unit;
    if (!u->Deployed) return;
    TypeConvert const *c = types.find(u->Class);
    if (!c || !c->deploy[0]) return;
    TechnoTypeClass const *to = target(unit, c->deploy, "Convert.Deploy");
    if (to && convert_techno(unit, to)) u->Deployed = false;
}

// TechnoClass::AI's start (Antares TechnoClass_Update 0x6F9E50): Convert.Water over water or beach (not on a
// bridge), Convert.Land anywhere else.
void convert_amphibious(TechnoClass *techno)
{
    if (!techno || techno->IsInLimbo) return;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    TypeConvert const *c = type ? types.find(type) : NULL;
    if (!c || (!c->water[0] && !c->land[0])) return;
    char const *name = c->water;
    char const *key = "Convert.Water";
    if (techno->IsOnBridge) {
        name = c->land; key = "Convert.Land";
    } else {
        CellClass *cell = techno->Get_Cell_Ptr();
        LandType land = cell ? cell->Land_Type() : LAND_CLEAR;
        if (land != LAND_WATER && land != LAND_BEACH) { name = c->land; key = "Convert.Land"; }
    }
    if (!name[0]) return;
    TechnoTypeClass const *to = target(techno, name, key);
    if (to && to != type) convert_techno(techno, to);
}
// Team script action 68 ConvertType (Antares ScriptExt::Handled): the member becomes its Convert.Script type;
// whether it did.
bool convert_script(TechnoClass *techno)
{
    if (!techno) return false;
    TypeConvert const *c = types.find(techno->Techno_Type_Class());
    if (!c || !c->script[0]) return false;
    TechnoTypeClass const *to = target(techno, c->script, "Convert.Script");
    TechnoTypeClass const *from = techno->Techno_Type_Class();
    if (!to || !convert_techno(techno, to)) return false;
    static int told = 0;
    if (logging() && told < 10) {
        ++told;
        fprintf(stderr, "ares: Convert.Script: %s became %s\n", from->Name(), to->Name());
    }
    return true;
}
}  // namespace ares
