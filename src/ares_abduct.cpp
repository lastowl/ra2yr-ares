// SPDX-License-Identifier: BSD-4-Clause
// Ares's taking of units in the native Yuri's Revenge (ares/README.md), part two: abductor weapons and
// vehicle thieves / drivers. Ported from Antares (vendor/antares/src/Ext/WeaponType/Body.cpp
// conductAbduction/Abduct, Ext/WarheadType/Hooks.cpp BulletClass_Detonate 0x46920B; Ext/Techno/Body.cpp
// GetActionHijack/PerformActionHijack, Ext/Techno/Hooks.cpp 0x5202F9, 0x5203F7, 0x51E7BF),
// Copyright (c) 2008+, All Ares Contributors.
//   [WeaponType] Abductor=yes: a projectile that reaches its target (within 64 leptons) puts it in the
//     firer's passenger hold instead of hurting it, when the target is a foot unit, not
//     ImmuneToAbduction=yes, not iron-curtained, the warhead can affect it, its health is at most
//     Abductor.AbductBelowPercent= (1.0) and at most Abductor.MaxHealth= (0: any), and it fits (Size within
//     SizeLimit and the room left). Abductor.ChangeOwner=yes: it changes sides (unless ImmuneToPsionics);
//     Abductor.Anim= plays where it was. Mental Omega: ChronoImprison (CHRP), StunGun, RuptureBeam.
//   [TechnoType] CanDrive=yes: the infantry can take any vehicle owned by a neutral (MultiplayPassive) house,
//     such as one whose driver a KillDriver warhead killed (ares_killdriver.cpp); VehicleThief=yes (the
//     game's) still steals enemy vehicles. VehicleThief.EnterSound= plays when it gets in,
//     VehicleThief.BreakMindControl=no keeps a thief off mind-controlled vehicles. A mind-controlled
//     hijacker hands its controller the vehicle. The AI's taken vehicle hunts, a human's guards.
// An abduction raises the trigger events Abducted(_ByHouse) and AbductSomething(_OfHouse) (ares_trigger.cpp).
// Abductor.Temporal=yes: a temporal (Warp) weapon that is also Abductor=yes takes in what it would erase.
// Not ported: the VehicleTaken trigger events, detaching an
// abducted spawn from its spawner (spawned units are not abducted), SlaveManager.ZeroOutSlaves,
// Operator= drivers (who ride as passengers), driving aircraft and strange buildings (the game's
// Theft_AI takes units only), VehicleThief.LeaveSound/KillPilots/OneTime (read; ares_survivor.cpp
// would use them when the vehicle dies).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "anim.h"
#include "animtype.h"
#include "bullet.h"
#include "building.h"
#include "builtype.h"
#include "capmgr.h"
#include "cargo.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "piggyback.h"
#include "slavemgr.h"
#include "spawnmgr.h"
#include "tag.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"
#include "temporal.h"
#include "unit.h"
#include "voc.h"
#include "warhead.h"
#include "weapon.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Abductor {
    bool on = false;
    bool change_owner = false;
    bool temporal = false;   // Abductor.Temporal
    double below = 1.0;
    int max_health = 0;
    AnimTypeClass *anim = nullptr;
};
ExtMap<WeaponTypeClass, Abductor> weapons;
struct Immune { bool immune = false; };
ExtMap<AbstractTypeClass, Immune> immune_types;
int logged = 0;

bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 30; }

bool present(CCINIClass &ini, char const *section, char const *key, char *text, int size)
{
    return ini.Get_String(section, key, "", text, size) && text[0];
}

HouseClass *special_house()
{
    for (int i = 0; i < Houses.Count(); ++i) {
        HouseClass *house = Houses[i];
        if (house && house->Class && !strcasecmp(((AbstractTypeClass const *)house->Class)->Name(), "Special")) return house;
    }
    return NULL;
}

bool immune_to_abduction(TechnoTypeClass const *type)
{
    Immune const *i = type ? immune_types.find(type) : NULL;
    return i && i->immune;
}
}  // namespace

// ---- reading -------------------------------------------------------------------------------------------

void abduct_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    char const *section = weapon.Name();
    char text[128];
    if (!present(ini, section, "Abductor", text, sizeof text) && !weapons.find(&weapon)) return;
    Abductor &a = *weapons.find_or_make(&weapon);
    a.on = ini.Get_Bool(section, "Abductor", a.on);
    a.change_owner = ini.Get_Bool(section, "Abductor.ChangeOwner", a.change_owner);
    if (present(ini, section, "Abductor.AbductBelowPercent", text, sizeof text)) {
        a.below = atof(text);
        if (strchr(text, '%')) a.below /= 100.0;
    }
    a.max_health = ini.Get_Int(section, "Abductor.MaxHealth", a.max_health);
    a.temporal = ini.Get_Bool(section, "Abductor.Temporal", a.temporal);
    if (present(ini, section, "Abductor.Anim", text, sizeof text))
        a.anim = strcasecmp(text, "none") ? AnimTypeClass::Find_Or_Make(text) : nullptr;
    if (!a.on) weapons.remove(&weapon);
}

void abduct_weapon_removed(WeaponTypeClass const *weapon) { weapons.remove(weapon); }

void abduct_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char text[32];
    if (!present(ini, type.Name(), "ImmuneToAbduction", text, sizeof text)) return;
    immune_types.find_or_make(&type)->immune = ini.Get_Bool(type.Name(), "ImmuneToAbduction", false);
}

void abduct_type_removed(AbstractTypeClass const *type) { immune_types.remove(type); }

// ---- abduction -----------------------------------------------------------------------------------------

// BulletClass::Detonate, before the warhead's effects (Antares 0x46920B conductAbduction): true if the
// target was taken (the bullet is neutered and limboed; the area effects are skipped).
namespace {
bool take(Abductor const *a, WeaponTypeClass const *weapon, TechnoClass *attacker, FootClass *target);
}

bool abduct_detonate(BulletClass *bullet, Coord const &coord, TechnoClass *attacker)
{
    if (!bullet || !bullet->WeaponType || !attacker || !bullet->TarCom) return false;
    Abductor const *a = weapons.find(bullet->WeaponType);
    if (!a || !a->on) return false;
    // Ares snaps to a target closer than 64 leptons; only then is there an abduction
    if (!(bullet->TarCom->AbstractFlags & 4)) return false;  // a foot object
    FootClass *target = (FootClass *)bullet->TarCom;
    if (target->Center_Coord().Distance_To(coord) >= 64) return false;
    if (!take(a, bullet->WeaponType, attacker, target)) return false;
    bullet->Strength = 0;
    bullet->DamageMultiplier = 0;
    bullet->Limbo();
    return true;
}

// TemporalClass::AI, the target erased (Antares TemporalClass_Update_Abductor 0x71AAAC): Abductor.Temporal=yes
// on the warp weapon takes the target in instead. true: taken (the temporal has let go of it).
bool temporal_abduct(TechnoClass *owner, TechnoClass *target)
{
    if (!owner || !target || !(target->AbstractFlags & 4)) return false;
    WeaponTypeClass const *weapon = temporal_weapon(owner, target);
    Abductor const *a = weapon ? weapons.find(weapon) : nullptr;
    if (!a || !a->on || !a->temporal) return false;
    return take(a, weapon, owner, (FootClass *)target);
}

namespace {
bool take(Abductor const *a, WeaponTypeClass const *weapon, TechnoClass *attacker, FootClass *target)
{
    if (!attacker->IsActive || !target->IsActive || target->IsInLimbo) return false;
    TechnoTypeClass const *ttype = target->Techno_Type_Class();
    TechnoTypeClass const *atype = attacker->Techno_Type_Class();
    if (!ttype || !atype || immune_to_abduction(ttype)) return false;
    if (!warhead_can_affect(weapon->WarheadPtr, target, attacker->House)) return false;
    if (target->IsIronCurtained()) return false;
    if (a->below < target->Get_Health_Ratio()) return false;
    if (a->max_health > 0 && a->max_health < target->Strength) return false;
    if (ttype->Size > atype->SizeLimit || ttype->Size > atype->MaxPassengers - attacker->Cargo.GetTotalSize()) return false;
    if (target->SpawnOwner != NULL) return false;  // not ported: detaching a spawn
    HouseClass *victim_owner = target->House;   // for AbductSomething_OfHouse, before any change of owner

    target->Stop_Driver();
    target->Assign_Destination(NULL, true);
    target->Assign_Target(NULL);
    target->CurrentTargets.Clear();
    target->Assign_Archive_Target(NULL);
    target->QueueMission(MISSION_SLEEP, true);
    target->MissionAccumulateTime = 0;
    target->CurrentGattlingStage = 0;
    target->SetCurrentWeaponStage(0);
    if (target->Team) target->Team->Remove(target);
    if (target->MindControlledBy && target->MindControlledBy->CaptureManager)
        target->MindControlledBy->CaptureManager->FreeUnit(target);
    if (target->CaptureManager) target->CaptureManager->FreeAll();
    if (target->TemporalTargetingMe) target->TemporalTargetingMe->Detach();
    if (target->SpawnManager) {
        target->SpawnManager->KillNodes();
        target->SpawnManager->ResetTarget();
    }
    if (target->SlaveOwner && target->Fetch_RTTI() == RTTI_INFANTRY) {
        TechnoClass *owner = target->SlaveOwner;
        if (owner->SlaveManager) owner->SlaveManager->LostSlave((InfantryClass *)target);
        target->SlaveOwner = NULL;
        if (HouseClass *special = special_house()) target->Captured(special, true);
    }
    if (target->SlaveManager) target->SlaveManager->Killed(attacker);

    if (a->anim) new AnimClass(a->anim, target->Center_Coord());
    target->Flashing.FlashCount = 0;

    if (a->change_owner && !ttype->ImmuneToPsionics && target->House != attacker->House)
        target->Captured(attacker->House, true);

    target->Limbo();
    target->IsOnBridge = false;

    // a new locomotor of the type's own kind, piggybacking ended
    for (int guard = 0; guard < 8; ++guard) {
        IPiggybackPtr piggy(target->Locomotion);
        if (piggy == NULL || !piggy->Is_Piggybacking()) break;
        piggy->End_Piggyback(&target->Locomotion);
    }
    {
        ILocomotionPtr fresh(ttype->Locomotor, NULL, CLSCTX_ALL);
        if (fresh != NULL) {
            target->Locomotion = fresh;
            target->Locomotion->Link_To_Object(target);
        }
    }
    target->IsAttackedByLocomotor = false;
    target->IsLetGoByLocomotor = false;

    target->Transporter = attacker;
    if (atype->OpenTopped && target->House->Is_Ally(attacker)) attacker->EnteredOpenTopped(target);
    if (attacker->Fetch_RTTI() == RTTI_BUILDING) target->Absorbed = true;
    attacker->AddPassenger(target);
    trigger_abducted(target, attacker, victim_owner);

    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s abducted %s with %s\n", atype->Name(), ttype->Name(), weapon->Name());
    }
    return true;
}
}  // namespace

// ---- vehicle thieves and drivers -----------------------------------------------------------------------

// Antares TechnoExt::GetActionHijack: 0 none, 1 hijack (an enemy's vehicle), 2 drive (a neutral's).
int hijack_action(InfantryClass const *thief, TechnoClass const *target)
{
    if (!thief || !target || !thief->IsActive || !target->IsActive) return 0;
    InfantryTypeClass const *type = thief->Class;
    TechnoTypeClass const *ttype = target->Techno_Type_Class();
    bool thief_type = type->IsVehicleThief;
    bool driver = can_drive(type);
    if (!ttype || (!thief_type && !driver)) return 0;
    RTTIType what = target->Fetch_RTTI();
    if (what != RTTI_AIRCRAFT && what != RTTI_UNIT && (!thief_type || what != RTTI_BUILDING)) return 0;
    if (target->Get_Mission() == MISSION_DECONSTRUCTION || target->IsBeingWarpedOut() || ttype->IsTrain || ttype->BalloonHover)
        return 0;
    if (what != RTTI_UNIT && !target->IsStrange()) return 0;
    if (target->In_Air()) return 0;
    if (target->BunkerLinkedItem) return 0;
    if (thief_type && target->IsMindControlled() && !hijacker_breaks_mind_control(type)) return 0;
    bool special = target->House && target->House->Class->IsMultiplayPassive;
    if (special && driver) return 2;
    if (thief_type) {
        if (thief->House->Is_Ally(target->House) || special) return 0;
        if (!hijack_allowed(target)) return 0;
        return 1;
    }
    return 0;
}

// InfantryClass::Theft_AI, the thief at its target (Antares PerformActionHijack, 0x5203F7): true if the thief
// got in (the caller deletes it).
bool hijack_perform(InfantryClass *thief, TechnoClass *target)
{
    int action = hijack_action(thief, target);
    if (action == 0) {
        thief->Assign_Destination(NULL, true);
        thief->Scatter(target->Center_Coord(), true, false);
        return false;
    }
    if (target->MindControlledBy && target->MindControlledBy->CaptureManager)
        target->MindControlledBy->CaptureManager->FreeUnit(target);
    target->MindControlledByAUnit = false;
    if (target->MindControlRingAnim) {
        delete target->MindControlRingAnim;
        target->MindControlRingAnim = NULL;
    }
    if (target->Tag) target->Tag->Spring(TEVENT_DESTROYED_ANY, thief);
    target->House->IsThieved = true;
    if (thief->Tag && thief->Tag->Is_To_Inherit()) target->Attach_Tag(thief->Tag);

    TechnoClass *controller = thief->MindControlledBy;
    if (controller && controller->CaptureManager) {
        ++ScenarioInit;
        controller->CaptureManager->FreeUnit(thief);
        --ScenarioInit;
    }

    target->Captured(thief->House, true);
    htmisca_set_driver_killed(target, false);
    target->GotHijacked();
    int sound = hijacker_enter_sound(thief->Class);
    if (sound != -1) VocClass::PlayAt(sound, target->PositionCoord);
    if (action == 1) target->EnteredByInfType = (InfantryType)thief->Class->Fetch_Heap_ID();

    if (controller && controller->CaptureManager) {
        ++ScenarioInit;
        controller->CaptureManager->CaptureUnit(target);
        --ScenarioInit;
    }
    target->QueueMission(thief->House->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT, true);
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s %s %s\n", thief->Class->Name(), action == 1 ? "hijacked" : "drives",
            target->Techno_Type_Class()->Name());
    }
    return true;
}
}  // namespace ares
