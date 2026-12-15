// SPDX-License-Identifier: BSD-4-Clause
// Ares's trigger events, trigger actions, team script actions and AI trigger side check in the native
// Yuri's Revenge (ares/README.md): ported from Antares (vendor/antares/src/Ext/TEvent/Body.cpp HasOccured,
// GetAttachFlags, GetPersistable, ResolveHouseParam; Ext/TEvent/Hooks.cpp 0x71E949, 0x71F06C, 0x71ED01/
// 0x71ED33/0x71F1C9/0x71F1ED, 0x71EE79, 0x71F683, 0x71F9C0, 0x702DD6, 0x7032B0, 0x744745; Ext/TAction/Body.cpp
// and Hooks.cpp 0x6DD8D7, 0x6E3B60, 0x6E3EE0, 0x6E20D8; Ext/Script/Body.cpp and Ext/Team/Hooks.cpp 0x6E9443;
// Ext/Techno/Body.cpp PerformHijackOnArea and Hooks.cpp 0x4DFE00; Ext/Side/Hooks.cpp 0x41E893;
// Ext/House/Hooks.Battery.cpp 0x508C7F; Ext/House/Hooks.cpp 0x4FC731; Ext/WarheadType/Hooks.Damage.cpp
// 0x5F57B5 and the DisableWeapons part of the damage aftermath, 0x6FC0D3; Ext/SWType/Body.cpp Activate's
// SpringHouseTags), Copyright (c) 2008+, All Ares Contributors.
// No INI key turns these on: with Ares, maps (Mental Omega's co-op, challenge and campaign maps) use them.
//   Events (ids past the game's 61): 81 HouseOwnTechnoType, 82 HouseDoesntOwnTechnoType, 83/84
//   AttackedOrDestroyedByAnybody/ByHouse, 85 DestroyedByHouse, 86 TechnoTypeDoesntExistMoreThan, 87/88
//   AllKeepAlives(Building)Destroyed, 75 SuperActivated, 77 SuperNearWaypoint; 60/61 TechTypeExists/
//   DoesntExist redone as Ares does. A house parameter may be <Player @ A>..<H> (4475..4482) or 8997 (the
//   trigger's house) wherever events take a house. Each Ares event attaches and persists as Ares says.
//   62..65 UnderEMP(_ByHouse)/RemoveEMP(_ByHouse) are raised by an EMP warhead (ares_emp.cpp, Antares
//   EMPulse::deliverEMPDamage), 71..74 Abducted(_ByHouse)/AbductSomething(_OfHouse) by an abduction
//   (ares_abduct.cpp, Antares WeaponTypeExt::conductAbduction). The other Ares events (spotlight, driver
//   killed, vehicle taken, super deactivated, reverse engineering: no Mental Omega map uses them) are not
//   raised here: they never fire (the game would treat them as true).
//   Actions: 92/93 Activate/DeactivateFirestorm (the house's Type=Firestorm superweapon), 146 AuxiliaryPower,
//   147 KillDriversOf, 148 SetEVAVoice, 149 SetGroup; Destroy Attached Object counts only what died.
//   Script actions: 64 GarrisonStructure (Ares's own form), 65 AuxiliaryPower, 66 KillDrivers,
//   67 TakeVehicles, 68 ConvertType (each member with a Convert.Script= becomes that type, ares_convert.cpp),
//   69 SonarReveal (the members cannot cloak for that many frames), 70 DisableWeapons.
//   Action 98 PlaySoundEffectRandom: Antares's replacement (0x6E1780): any defined waypoint, no 100 cap (the
//   game's own copies past its 100-entry list), and nothing played when there is none.
//   [Warhead] DisableWeapons.Duration=: a hit (as the warhead's other effects apply) silences the target's
//   weapons for that many frames. Sonar.Duration=: a hit keeps the target from cloaking (and uncloaks it)
//   that many frames (Antares CloakSkipTimer: TechnoExt::CloakDisallowed, hooks 0x6FB757, 0x6FBC90,
//   0x6FBDC0). [CombatDamage] EMPAIRecoverMission= (default Hunt): what a computer player's unit does once
//   an EMP wears off (Antares EMPulse::DisableEMPEffect; a unit whose driver was killed stays Harmless). [BuildingType] Returnable= ([General] ReturnStructures=, no): a captured
//   neutral building goes back to its first owner, not destroyed, when its capturer loses.
//   [AITriggerTypes] side N (5th from last field): the house's side must be N-1, any side (the game's own
//   check knows only three).
// Per-object state (taken vehicles, disabled weapons, the sonar timer, killed drivers) and auxiliary power are
// in saved games (ares_save.cpp chunk TRIG).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "map.h"
#include "scenario.h"
#include "session.h"
#include "super.h"
#include "suprtype.h"
#include "tag.h"
#include "taction.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"
#include "tevent.h"
#include "trigger.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "ext_map.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "voc.h"
#include "ares_hooks.h"
#include "ares_save.h"

extern int DAT_00B1D4C8;   // VoxClass::EVAIndex
HouseClass * __fastcall FUN_00510ED0(int index);   // HouseClass::FindByIndex (<Player @ X>)
bool __fastcall FUN_00510F60(int index);           // HouseClass::Index_IsMP

namespace ares {
namespace {
enum {
    EV_TECHTYPE_EXISTS = 60, EV_TECHTYPE_DOESNT_EXIST = 61, EV_FIRST_ARES = 62, EV_UNDER_EMP = 62,
    EV_UNDER_EMP_BY_HOUSE = 63, EV_REMOVE_EMP = 64, EV_REMOVE_EMP_BY_HOUSE = 65, EV_ABDUCTED = 71,
    EV_ABDUCTED_BY_HOUSE = 72, EV_ABDUCT_SOMETHING = 73, EV_ABDUCT_SOMETHING_OF_HOUSE = 74, EV_SUPER_ACTIVATED = 75,
    EV_SUPER_DEACTIVATED = 76, EV_SUPER_NEAR_WAYPOINT = 77, EV_HOUSE_OWNS = 81, EV_HOUSE_DOESNT_OWN = 82,
    EV_ATTACKED_OR_DESTROYED_ANY = 83, EV_ATTACKED_OR_DESTROYED_BY_HOUSE = 84, EV_DESTROYED_BY_HOUSE = 85,
    EV_TYPE_NOT_MORE_THAN = 86, EV_KEEP_ALIVES_DESTROYED = 87, EV_KEEP_ALIVE_BUILDINGS_DESTROYED = 88,
    EV_ARES_COUNT = 27,
};
enum { ACT_ACTIVATE_FIRESTORM = 92, ACT_DEACTIVATE_FIRESTORM = 93, ACT_AUX_POWER = 146, ACT_KILL_DRIVERS = 147,
    ACT_SET_EVA_VOICE = 148, ACT_SET_GROUP = 149 };
enum { SCRIPT_GARRISON = 64, SCRIPT_AUX_POWER = 65, SCRIPT_KILL_DRIVERS = 66, SCRIPT_TAKE_VEHICLES = 67,
    SCRIPT_CONVERT_TYPE = 68, SCRIPT_SONAR_REVEAL = 69, SCRIPT_DISABLE_WEAPONS = 70 };

struct TechnoState {
    bool take_vehicle = false; bool driver_killed = false; int disable_until = 0; int sonar_until = 0;
};
struct HouseState { int aux_power = 0; };
struct Flag { bool on = false; };
struct Duration { int disable = 0; int sonar = 0; };
MissionType emp_recover_mission = MISSION_NONE;   // [CombatDamage] EMPAIRecoverMission (none: Hunt)
ExtMap<TechnoClass, TechnoState> technos;
ExtMap<HouseClass, HouseState> houses;
ExtMap<AbstractTypeClass, Flag> returnable;
ExtMap<WarheadTypeClass, Duration> warheads;
bool return_structures = false;   // [General] ReturnStructures

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }
// A few lines per kind of thing, so a long game's log stays readable.
void say(int &count, int cap, char const *format, ...) __attribute__((format(printf, 3, 4)));
void say(int &count, int cap, char const *format, ...)
{
    if (!logging() || count >= cap) return;
    ++count;
    va_list args;
    va_start(args, format);
    fputs("ares: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}
int told_event[EV_ARES_COUNT + 2], told_action[8], told_script[8], told_misc[8];

char const *house_name(HouseClass const *house)
{
    return house && house->Class ? ((AbstractTypeClass const *)house->Class)->Name() : "none";
}

// Antares TEventExt::ResolveHouseParam.
HouseClass *resolve_house(int param, HouseClass *owner)
{
    if (param == 8997) return owner;
    if (FUN_00510F60(param)) return FUN_00510ED0(param);
    return HouseClass::FindByCountryIndex(param);
}

TechnoTypeClass *find_type(char const *name)
{
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < TechnoTypes.Count(); ++i)
        if (TechnoTypes[i] && !strcasecmp(TechnoTypes[i]->Name(), name)) return TechnoTypes[i];
    return NULL;
}

// HouseClass::CountOwnedNow.
int count_owned_now(HouseClass const *house, TechnoTypeClass const *type)
{
    int id = type->Fetch_Heap_ID();
    switch (type->Fetch_RTTI()) {
    case RTTI_BUILDINGTYPE: return house->BQuantity.Value(id);
    case RTTI_UNITTYPE: return house->UQuantity.Value(id);
    case RTTI_INFANTRYTYPE: return house->IQuantity.Value(id);
    case RTTI_AIRCRAFTTYPE: return house->AQuantity.Value(id);
    default: return 0;
    }
}

template<class T> bool count_matches(DynamicVectorClass<T *> &list, TechnoTypeClass const *type, HouseClass const *owner,
    int count)
{
    int matches = 0;
    for (int i = 0; i < list.Count(); ++i) {
        T const *item = list[i];
        if (item && (!owner || owner == item->House) && item->Techno_Type_Class() == type && ++matches >= count) return true;
    }
    return matches >= count;
}

// Antares TEventExt::ExtData::TechTypeExists: the type exists at least count times (owned by owner if given).
bool tech_type_exists(char const *name, int count, HouseClass const *owner)
{
    TechnoTypeClass const *type = find_type(name);
    if (!type) return false;
    if (count <= 0) return true;
    if (!type->IsInsignificant && !type->DontScore) {
        if (owner) return count - count_owned_now(owner, type) <= 0;
        for (int i = 0; i < Houses.Count(); ++i) {
            if (!Houses[i]) continue;
            count -= count_owned_now(Houses[i], type);
            if (count <= 0) return true;
        }
        return false;
    }
    // the game does not count this type: scan the list it lives in
    switch (type->Fetch_RTTI()) {
    case RTTI_AIRCRAFTTYPE: return count_matches(Aircraft, type, owner, count);
    case RTTI_BUILDINGTYPE: return count_matches(Buildings, type, owner, count);
    case RTTI_INFANTRYTYPE: return count_matches(Infantry, type, owner, count);
    default: return count_matches(Units, type, owner, count);
    }
}

void spring(TagClass *tag, int event, ObjectClass *object, TechnoClass *source)
{
    if (tag) tag->Spring((TEventType)event, object, CELL_NONE, false, source);
}

// Antares SpringHouseTags: every tag of the house, the count reread each step (springing may remove one).
void spring_house_tags(HouseClass *house, int event, void *payback)
{
    if (!house) return;
    for (int i = 0; i < house->HouseTags.Count(); ++i)
        if (TagClass *tag = house->HouseTags[i]) spring(tag, event, NULL, (TechnoClass *)payback);
}

struct SuperTarget { SuperClass *super; Cell cell; };   // TEventExt::SuperTarget

// TechnoExt::IsInWarfactory(pThis, true): a vehicle still inside the factory that made it.
bool in_war_factory(TechnoClass *techno)
{
    if (techno->Fetch_RTTI() != RTTI_UNIT) return false;
    UnitClass *unit = (UnitClass *)techno;
    TechnoClass *contact = unit->Contact_With_Whom();
    if (!contact || contact->Fetch_RTTI() != RTTI_BUILDING || !((BuildingClass *)contact)->Class->IsWeaponsFactory) return false;
    return Map[unit->Get_Coord()].Cell_Building() == contact;
}

HouseClass *special_house()
{
    for (int i = 0; i < Houses.Count(); ++i)
        if (Houses[i] && Houses[i]->Class && !strcasecmp(((AbstractTypeClass const *)Houses[i]->Class)->Name(), "Special")) return Houses[i];
    return NULL;
}

// Antares TechnoExt::ExtData::IsDriverKillable(1.0) and ApplyKillDriver(owner, nullptr, false), for the
// trigger action and the script action: true if the techno changed hands.
bool kill_driver_of(TechnoClass *techno, HouseClass *owner, bool &killable)
{
    killable = false;
    TechnoState *state = technos.find(techno);
    if (state && state->driver_killed) return false;
    if (techno->IsBeingWarpedOut() || techno->IsIronCurtained() || in_war_factory(techno)) return false;
    if (!driver_killable(techno, 1.0)) return false;
    killable = true;
    if (!owner) return false;
    bool passive = owner->Class && owner->Class->IsMultiplayPassive;
    technos.find_or_make(techno)->driver_killed = passive;
    if (techno->House == owner) return false;
    techno->Captured(owner, false);
    if (passive) techno->QueueMission(MISSION_HARMLESS, true);
    return true;
}


// Antares TechnoExt::ExtData::PerformHijackOnArea: the nearest thing this infantry could hijack or drive.
bool hijack_on_area_impl(FootClass *foot)
{
    if (!foot || foot->Fetch_RTTI() != RTTI_INFANTRY) return false;
    InfantryClass *thief = (InfantryClass *)foot;
    TechnoClass *target = NULL;
    double best = 1e300;
    int best_id = -1;
    Coord here = thief->Center_Coord();
    for (int i = 0; i < Feet.Count(); ++i) {
        FootClass *other = Feet[i];
        if (!other) continue;
        Coord there = other->Center_Coord();
        double dx = (double)here.X - there.X, dy = (double)here.Y - there.Y, dz = (double)here.Z - there.Z;
        double distance = dx * dx + dy * dy + dz * dz;
        bool closer = distance < best || (distance == best && other->ID < best_id);
        if (closer && hijack_action(thief, other) != 0) {
            target = other;
            best = distance;
            best_id = other->ID;
        }
    }
    bool found = target != NULL;
    thief->ShouldGarrisonStructure = found;
    technos.find_or_make(thief)->take_vehicle = found;
    if (found && (thief->TarCom != target || thief->Get_Mission() != MISSION_ENTER)) {
        thief->Assign_Destination(target, true);
        thief->QueueMission(MISSION_ENTER, true);
    }
    static int told = 0;
    if (found) say(told, 10, "script TakeVehicles: %s heads for %s", thief->Class->Name(), target->Techno_Type_Class()->Name());
    return found;
}
}  // namespace

// Antares TechnoExt::ExtData::DriverKilled, for the KillDriver checks in ares_htmisca.cpp and CanSelfCloakNow
// in ares_htech.cpp.
bool htmisca_driver_killed(TechnoClass const *techno)
{
    TechnoState const *state = technos.find(techno);
    return state && state->driver_killed;
}

void htmisca_set_driver_killed(TechnoClass *techno, bool killed)
{
    if (killed) technos.find_or_make(techno)->driver_killed = true;
    else if (TechnoState *state = technos.find(techno)) state->driver_killed = false;
}

// ---- events ----

// TEventClass::operator() at its start (Antares TEventClass_HasOccured 0x71E949): true if Ares decides the
// event (ret: whether it occurred).
bool event_occurred(TEventClass *e, int event, HouseClass const *house, ObjectClass const *object, TechnoClass *source,
    bool &ret)
{
    int kind = (int)e->Event;
    if (kind < EV_TECHTYPE_EXISTS) return false;
    bool sprung = kind == event;
    char const *name = (char const *)e->String;
    HouseClass *owner = (HouseClass *)house;
    auto source_house = [e, source]() { return source && source->House && (int)source->House->HeapID == e->Data.Value; };
    // the object the tag is attached to has to be a techno (Antares pAttachedTechno)
    TechnoClass const *attached = object && object->Is_Techno() ? (TechnoClass const *)object : NULL;
    ret = false;
    switch (kind) {
    case EV_UNDER_EMP:
    case EV_UNDER_EMP_BY_HOUSE:
    case EV_REMOVE_EMP:
    case EV_REMOVE_EMP_BY_HOUSE:
        if (attached && sprung) {
            int locked = (int)attached->EMPLockRemaining;
            switch (event) {
            case EV_UNDER_EMP: ret = locked > 0; break;
            case EV_UNDER_EMP_BY_HOUSE: ret = source_house() && locked > 0; break;
            case EV_REMOVE_EMP: ret = locked <= 0; break;
            default: ret = source_house() && locked <= 0; break;
            }
        }
        break;
    case EV_ABDUCTED:
    case EV_ABDUCTED_BY_HOUSE:
    case EV_ABDUCT_SOMETHING:
    case EV_ABDUCT_SOMETHING_OF_HOUSE:
        if (attached && sprung) {
            if (event == EV_ABDUCTED || event == EV_ABDUCT_SOMETHING) {
                ret = true;
            } else if (event == EV_ABDUCTED_BY_HOUSE) {
                ret = source && ((AbstractClass const *)source)->Is_Techno() && source_house();
            } else {
                // the payback is a house, like the other _OfHouse events
                AbstractClass const *payback = (AbstractClass const *)source;
                ret = payback && payback->Fetch_RTTI() == RTTI_HOUSE && (int)((HouseClass const *)payback)->HeapID == e->Data.Value;
            }
        }
        break;
    case EV_TECHTYPE_EXISTS: ret = tech_type_exists(name, e->Data.Value, NULL); break;
    case EV_TECHTYPE_DOESNT_EXIST: ret = !tech_type_exists(name, 1, NULL); break;
    case EV_SUPER_ACTIVATED:
    case EV_SUPER_DEACTIVATED: {
        SuperClass *super = (SuperClass *)source;
        ret = sprung && super && super->Class && super->Class->Fetch_Heap_ID() == e->Data.Value;
        break;
    }
    case EV_SUPER_NEAR_WAYPOINT: {
        SuperTarget *target = (SuperTarget *)source;
        if (sprung && target && target->super && target->super->Class && !strcasecmp(target->super->Class->Name(), name)) {
            Cell wp = Scen->Get_Waypoint_Cell(e->Data.Value);
            int dx = target->cell.X - wp.X, dy = target->cell.Y - wp.Y;
            ret = sqrt((double)(dx * dx + dy * dy)) <= 5.0;
        }
        break;
    }
    case EV_HOUSE_OWNS: ret = tech_type_exists(name, e->Data.Value, owner); break;
    case EV_HOUSE_DOESNT_OWN: ret = !tech_type_exists(name, e->Data.Value + 1, owner); break;
    case EV_ATTACKED_OR_DESTROYED_ANY:
    case EV_ATTACKED_OR_DESTROYED_BY_HOUSE:
        ret = sprung && (event == EV_ATTACKED_OR_DESTROYED_ANY || source_house());
        break;
    case EV_DESTROYED_BY_HOUSE: {
        HouseClass const *killer = (HouseClass const *)source;
        ret = sprung && killer && (int)killer->HeapID == e->Data.Value;
        break;
    }
    case EV_TYPE_NOT_MORE_THAN: ret = !tech_type_exists(name, e->Data.Value + 1, NULL); break;
    case EV_KEEP_ALIVES_DESTROYED:
    case EV_KEEP_ALIVE_BUILDINGS_DESTROYED: {
        HouseClass *target = resolve_house(e->Data.Value, NULL);
        // Antares reads the house's counters; a house that is not there has none
        ret = keep_alive_count(target, kind == EV_KEEP_ALIVE_BUILDINGS_DESTROYED) <= 0;
        break;
    }
    case 66:   // EnemyInSpotlightNow (Antares TEventExt::HasOccured), raised by the spotlight row
        ret = sprung;
        break;
    default:
        if (kind < EV_FIRST_ARES + EV_ARES_COUNT) break;   // an Ares event not raised here
        return false;                                      // past Ares's events: the game's own code
    }
    int slot = kind - EV_TECHTYPE_EXISTS;
    if (ret) say(told_event[slot], 3, "trigger event %d (%s%s%d) occurred", kind, name[0] ? name : "", name[0] ? ", " : "",
        e->Data.Value);
    return true;
}

// The house an event's parameter names (Antares 0x71ED01/0x71ED33/0x71F1C9/0x71F1ED, 0x71F06C).
HouseClass *event_house(int param) { return resolve_house(param, NULL); }

bool event_house_is_mp(int param)
{
    if (!FUN_00510F60(param)) return false;
    static int told = 0;
    say(told, 3, "trigger event: <Player @ %c> is not in the game: the event does not occur", 'A' + (param - 4475));
    return true;
}

// TEVENT_ATTACKED_BY's house parameter as a house index (Antares 0x71EE79).
int event_house_index(int param)
{
    if (!FUN_00510F60(param)) return param;
    HouseClass *house = resolve_house(param, NULL);
    return house ? (int)house->HeapID : -1;
}

// Attaches_To (Antares TEventExt::GetAttachFlags): -1 for the game's own events.
int event_attach_flags(int event)
{
    static int const flags[EV_ARES_COUNT] = { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 8, 8, 8, 8, 2, 2, 8, 8, 2, 2,
        8, 16, 8, 8 };
    unsigned index = (unsigned)(event - EV_FIRST_ARES);
    return index < EV_ARES_COUNT ? flags[index] : -1;
}

// TEventClass::Is_To_Flag_As_Tripped (Antares TEventExt::GetPersistable): -1 for the game's own events.
int event_persistable(int event)
{
    static bool const persist[EV_ARES_COUNT] = { false, false, false, false, false, true, true, true, true, true, true,
        true, true, true, true, true, false, true, true, false, false, false, false, true, false, true, true };
    unsigned index = (unsigned)(event - EV_FIRST_ARES);
    return index < EV_ARES_COUNT ? (persist[index] ? 1 : 0) : -1;
}

// ObjectClass::Take_Damage after the attacked events (Antares ObjectClass_ReceiveDamage_Trigger 0x5F57B5).
void trigger_attacked(ObjectClass *object, TechnoClass *source)
{
    auto raise = [object, source](int event) {
        if (object->IsActive && object->Tag) {
            spring(object->Tag, event, object, source);
            return true;
        }
        return false;
    };
    if (raise(EV_ATTACKED_OR_DESTROYED_BY_HOUSE)) raise(EV_ATTACKED_OR_DESTROYED_ANY);
}

// TechnoClass::RegisterDestruction / Record_The_Kill, UnitClass::RegisterDestruction (Antares 0x702DD6,
// 0x7032B0, 0x744745): DestroyedByHouse, its source slot holding the killer's house.
void trigger_destroyed_by(TechnoClass *techno, HouseClass *killer, bool unit)
{
    if (!killer || !techno->Tag || (!unit && !techno->IsActive)) return;
    static int told = 0;
    say(told, 5, "trigger: %s destroyed by %s", techno->Techno_Type_Class()->Name(), house_name(killer));
    spring(techno->Tag, EV_DESTROYED_BY_HOUSE, techno, (TechnoClass *)killer);
}

// SuperClass::Launch, when it is done (Antares SWTypeExt::Activate's SpringHouseTags).
void trigger_super_launched(SuperClass *super, Cell const &cell)
{
    if (!super || !super->House) return;
    SuperTarget target = { super, cell };
    spring_house_tags(super->House, EV_SUPER_NEAR_WAYPOINT, &target);
    spring_house_tags(super->House, EV_SUPER_ACTIVATED, super);
}

// An EMP warhead changed the techno's paralysis (Antares EMPulse::deliverEMPDamage): now_under is whether it is
// newly paralysed (else it was just freed). The by-house event goes first and the plain one only if the
// techno is still there; each rereads the tag, as springing can detach it.
void trigger_emp(TechnoClass *techno, bool now_under, TechnoClass *firer)
{
    if (!techno) return;
    static int told = 0;
    if (techno->Tag) say(told, 6, "trigger: %s %s EMP", techno->Techno_Type_Class()->Name(), now_under ? "under" : "freed of");
    if (now_under) {
        if (!techno->IsActive) return;
        bool still_there = true;
        if (techno->Tag) {
            spring(techno->Tag, EV_UNDER_EMP_BY_HOUSE, techno, firer);
            still_there = techno->IsActive;
        }
        if (still_there && techno->Tag) spring(techno->Tag, EV_UNDER_EMP, techno, NULL);
    } else {
        if (techno->Tag) spring(techno->Tag, EV_REMOVE_EMP_BY_HOUSE, techno, firer);
        if (techno->IsActive && techno->Tag) spring(techno->Tag, EV_REMOVE_EMP, techno, NULL);
    }
}

// A techno was abducted (Antares WeaponTypeExt::conductAbduction): two pairs, one on each side.
void trigger_abducted(TechnoClass *target, TechnoClass *attacker, HouseClass *victim_owner)
{
    if (!target || !attacker) return;
    static int told = 0;
    if (target->Tag || attacker->Tag)
        say(told, 6, "trigger: %s abducted by %s", target->Techno_Type_Class()->Name(), attacker->Techno_Type_Class()->Name());
    if (target->Tag) spring(target->Tag, EV_ABDUCTED_BY_HOUSE, target, attacker);
    if (target->IsActive && target->Tag) spring(target->Tag, EV_ABDUCTED, target, NULL);
    if (attacker->Tag) spring(attacker->Tag, EV_ABDUCT_SOMETHING_OF_HOUSE, attacker, (TechnoClass *)victim_owner);
    if (attacker->IsActive && attacker->Tag) spring(attacker->Tag, EV_ABDUCT_SOMETHING, attacker, NULL);
}

// ---- actions ----

// TActionClass::operator() before its switch (Antares TActionClass_Execute 0x6DD8D7).
bool action_execute(TActionClass *action, HouseClass *house, ObjectClass *object, TriggerClass *trigger, Cell const &,
    bool &success)
{
    switch ((int)action->Action) {
    case ACT_ACTIVATE_FIRESTORM:
    case ACT_DEACTIVATE_FIRESTORM: {
        bool on = action->Action == ACT_ACTIVATE_FIRESTORM;
        if (house && house->FirestormDefenseActivated != on) {
            int index = firestorm_super_index(house);
            if (index >= 0) house->Place_Special_Blast((SuperWeaponType)index, CELL_NONE);
            say(told_action[0], 4, "trigger action %d: %s's firestorm %s (superweapon %d)", (int)action->Action,
                house_name(house), on ? "on" : "off", index);
        }
        success = true;
        return true;
    }
    case ACT_AUX_POWER: {
        HouseClass *target = action->FindHouseByIndex(trigger, action->Data.Value);
        if (target) {
            houses.find_or_make(target)->aux_power += action->Value2;
            target->RecalcPower = true;
            say(told_action[1], 4, "trigger action AuxiliaryPower: %s %+d (now %d)", house_name(target), action->Value2,
                houses.find(target)->aux_power);
        }
        success = true;
        return true;
    }
    case ACT_KILL_DRIVERS: {
        HouseClass *target = action->FindHouseByIndex(trigger, action->Data.Value);
        if (!target) target = special_house();
        bool affected = false, changed;
        int taken = 0;
        do {
            changed = false;
            for (int i = 0; i < Technos.Count(); ++i) {
                TechnoClass *techno = Technos[i];
                if (!techno || techno->Strength <= 0 || !techno->IsActive || !techno->IsDown || techno->IsInLimbo) continue;
                if (!techno->Tag || !techno->Tag->Is_Trigger_Attached(trigger)) continue;
                bool killable;
                bool took = kill_driver_of(techno, target, killable);
                if (!killable) continue;
                if (took) {
                    changed = true;
                    ++taken;
                    --i;
                }
                affected = true;
            }
        } while (changed);
        say(told_action[2], 4, "trigger action KillDriversOf: %d vehicles to %s", taken, house_name(target));
        success = affected;
        return true;
    }
    case ACT_SET_EVA_VOICE: {
        int value = action->Data.Value;
        if (value < eva_type_count() + 3) DAT_00B1D4C8 = value < -1 ? -1 : value;
        say(told_action[3], 4, "trigger action SetEVAVoice: %d", value);
        success = true;
        return true;
    }
    case ACT_SET_GROUP:
        if (object && object->Is_Techno()) {
            ((TechnoClass *)object)->Group = action->Data.Value;
            say(told_action[4], 4, "trigger action SetGroup: %d", (int)action->Data.Value);
        }
        success = true;
        return true;
    default:
        return false;
    }
}

// TActionClass::TAction_PLAY_SOUND_RANDOM (Antares TActionClass_PlayAudioAtRandomWP 0x6E1780, #1004906): a
// random one of every defined waypoint, however many; none, nothing played.
bool play_sound_random_waypoint(int sound)
{
    int eligible[WAYPT_COUNT];
    int count = 0;
    for (int i = 0; i < WAYPT_COUNT; ++i)
        if (Scen->Is_Valid_Waypoint((WAYPOINT)i)) eligible[count++] = i;
    if (count > 0) {
        int index = Scen->RandomNumber(0, count - 1);
        Cell cell = Scen->Get_Waypoint_Cell(eligible[index]);
        VocClass::PlayIndexAtPos(sound, Coord(cell), 0);
        static int told = 0;
        say(told, 3, "trigger action PlaySoundEffectRandom: sound %d at waypoint %d of %d", sound, eligible[index], count);
    }
    return true;
}

// TActionClass::GetMode (Antares TActionExt::GetMode): -1 for the game's own actions.
int action_mode(int action)
{
    switch (action) {
    case ACT_AUX_POWER: return 46;
    case ACT_KILL_DRIVERS: return 0;
    case ACT_SET_EVA_VOICE:
    case ACT_SET_GROUP: return 10;
    default: return -1;
    }
}

// Action_Flags (Antares TActionExt::GetFlags): -1 for the game's own actions.
int action_flags(int action)
{
    switch (action) {
    case ACT_AUX_POWER:
    case ACT_SET_EVA_VOICE: return 0;
    case ACT_KILL_DRIVERS:
    case ACT_SET_GROUP: return 2;
    default: return -1;
    }
}

// ---- team script actions (Antares ScriptExt::Handled, TeamClass_Update 0x6E9443) ----

bool team_script(TeamClass *team, int mission, int argument)
{
    switch (mission) {
    case SCRIPT_GARRISON:
    case SCRIPT_TAKE_VEHICLES: {
        bool hijack = mission == SCRIPT_TAKE_VEHICLES;
        int sent = 0;
        FootClass *member = team->Member;
        while (member) {
            FootClass *next = member->Member;
            technos.find_or_make(member)->take_vehicle = hijack;
            if (member->GarrisonStructure()) {
                team->Remove(member, -1, true);
                ++sent;
            }
            member = next;
        }
        say(told_script[0], 6, "script %s (team %s): %d members sent", hijack ? "TakeVehicles" : "GarrisonStructure",
            team->Class ? team->Class->Name() : "?", sent);
        team->IsNextMission = true;
        return true;
    }
    case SCRIPT_AUX_POWER:
        houses.find_or_make(team->House)->aux_power += argument;
        team->House->RecalcPower = true;
        say(told_script[1], 4, "script AuxiliaryPower: %s %+d", house_name(team->House), argument);
        break;
    case SCRIPT_KILL_DRIVERS: {
        HouseClass *target = special_house();
        bool changed;
        int taken = 0;
        do {
            changed = false;
            for (FootClass *member = team->Member; member; member = member->Member) {
                if (member->Strength <= 0 || !member->IsActive || !member->IsDown || member->IsInLimbo) continue;
                bool killable;
                if (kill_driver_of(member, target, killable)) {
                    changed = true;
                    ++taken;
                    break;   // the member left the team: walk it again
                }
            }
        } while (changed);
        say(told_script[2], 4, "script KillDrivers: %d", taken);
        break;
    }
    case SCRIPT_CONVERT_TYPE: {
        // members without Convert.Script are left alone; no "already this type" short-circuit
        int converted = 0;
        for (FootClass *member = team->Member; member; member = member->Member)
            if (convert_script(member)) ++converted;
        say(told_script[4], 4, "script ConvertType (team %s): %d members converted", team->Class ? team->Class->Name() : "?",
            converted);
        break;
    }
    case SCRIPT_SONAR_REVEAL:
    case SCRIPT_DISABLE_WEAPONS: {
        bool sonar = mission == SCRIPT_SONAR_REVEAL;
        for (FootClass *member = team->Member; member; member = member->Member) {
            TechnoState *state = technos.find_or_make(member);
            int &until = sonar ? state->sonar_until : state->disable_until;
            int left = until > Frame ? until - Frame : 0;
            if (argument > 0) {
                if (argument > left) until = Frame + argument;   // only ever extend
            } else if (argument == 0) {
                until = 0;
            }
        }
        say(told_script[sonar ? 5 : 3], 4, "script %s: %d frames", sonar ? "SonarReveal" : "DisableWeapons", argument);
        break;
    }
    default:
        return false;
    }
    team->IsNextMission = true;
    return true;
}

// FootClass::GarrisonStructure at its start (Antares FootClass_GarrisonStructure_TakeVehicle 0x4DFE00).
bool take_vehicle_mode(FootClass const *foot)
{
    TechnoState const *state = technos.find(foot);
    return state && state->take_vehicle;
}

bool hijack_on_area(FootClass *foot) { return hijack_on_area_impl(foot); }

// ---- the AI trigger's side (Antares AITriggerTypeClass_ConditionMet_SideIndex 0x41E893) ----

bool ai_trigger_side_allows(int side, HouseClass const *house)
{
    if (!side) return true;
    bool ok = side - 1 == (int)house->ActLike;
    static int told = 0;
    if (!ok) say(told, 3, "AI trigger for side %d not for %s (side %d)", side, house_name(house), (int)house->ActLike);
    return ok;
}

// ---- Antares HouseClass_CTOR_FixSideIndices (0x4F645F) ----
// The game gives a house a side only for the first three sides (GDI, Nod,
// Civilian); Ares gives every house its country's side, so Mental Omega's
// Foehn houses act like side 3, except Neutral and Special, which get none.
bool house_fix_side_index(HouseClass *house)
{
    if (!house->Class) return false;
    char const *id = ((AbstractTypeClass const *)house->Class)->Name();
    if (strcasecmp(id, "Neutral") && strcasecmp(id, "Special")) house->ActLike = (HousesType)house->Class->Side;
    static int told = 0;
    if ((int)house->Class->Side > 2) say(told, 4, "house %s acts like side %d", id, (int)house->ActLike);
    return true;
}

// ---- auxiliary power (Antares HouseClass_UpdatePower_Auxiliary 0x508C7F) ----

void aux_power_apply(HouseClass *house)
{
    // Antares AuxPower: the triggers' and scripts' plus each active battery's Battery.Power (ares_swtypes.cpp).
    HouseState const *state = houses.find(house);
    int const battery = swtypes_battery_power(house);
    int power = (state ? state->aux_power : 0) + battery;
    if (!power) return;
    static int told = 0;
    if (battery && told < 4 && getenv("RA2_NATIVE_ARES_LOG")) {
        ++told;
        fprintf(stderr, "ares: %s auxiliary power %d (batteries %d)\n", ((AbstractTypeClass const *)house->Class)->Name(), power, battery);
    }
    house->Power = power > 0 ? power : 0;
    house->Drain = power < 0 ? -power : 0;
}

// ---- Returnable (Antares HouseClass_DestroyAll_ReturnStructures 0x4FC731) ----

bool return_structure(HouseClass *loser, TechnoClass *techno)
{
    if (Session.Type == GAME_NORMAL || !techno || techno->Fetch_RTTI() != RTTI_BUILDING) return false;
    BuildingClass *building = (BuildingClass *)techno;
    HouseClass *first = building->InitialOwner;
    if (first && !(first->Class && first->Class->IsMultiplayPassive)) return false;
    int occupants = building->GetOccupantCount();
    if (first == loser && occupants <= 0) return false;
    Flag const *f = returnable.find(building->Class);
    if (!(f ? f->on : return_structures)) return false;
    if (occupants) building->KillOccupants(NULL);
    if (building->House != loser) return false;
    if (!first) {
        // HouseClass::FindCivilianSide: the first house of the civilian side
        for (int i = 0; i < Houses.Count() && !first; ++i)
            if (Houses[i] && Houses[i]->Class && Houses[i]->Class->IsMultiplayPassive) first = Houses[i];
    }
    if (!first || !building->Captured(first, false)) return false;
    building->Guard();
    if (building->Class->NeedsEngineer) {
        building->HasEngineer = false;
        building->Power_Off();   // BuildingClass::DisableStuff (0x452480)
    }
    static int told = 0;
    say(told, 6, "Returnable: %s goes back to %s", building->Class->Name(), house_name(first));
    return true;
}

// ---- DisableWeapons ----

void trigger_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char text[16];
    if (ini.Get_String(warhead.Name(), "DisableWeapons.Duration", "", text, sizeof text) && text[0])
        warheads.find_or_make(&warhead)->disable = ini.Get_Int(warhead.Name(), "DisableWeapons.Duration", 0);
    if (ini.Get_String(warhead.Name(), "Sonar.Duration", "", text, sizeof text) && text[0])
        warheads.find_or_make(&warhead)->sonar = ini.Get_Int(warhead.Name(), "Sonar.Duration", 0);
}

void trigger_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

// TechnoClass::Take_Damage, with the warhead's other effects (Antares TechnoClass_ReceiveDamage_Aftermath).
void warhead_timers(TechnoClass *techno, WarheadTypeClass const *warhead)
{
    Duration const *d = warheads.find(warhead);
    if (!d || !techno) return;
    if (d->sonar > 0) {
        TechnoState *state = technos.find_or_make(techno);
        int left = state->sonar_until > Frame ? state->sonar_until - Frame : 0;
        if (d->sonar > left) state->sonar_until = Frame + d->sonar;
        static int told = 0;
        say(told, 5, "Sonar.Duration: %s cannot cloak for %d frames (%s)", techno->Techno_Type_Class()->Name(), d->sonar, warhead->Name());
    }
    if (d->disable > 0) {
        TechnoState *state = technos.find_or_make(techno);
        int left = state->disable_until > Frame ? state->disable_until - Frame : 0;
        if (d->disable > left) state->disable_until = Frame + d->disable;
        static int told = 0;
        say(told, 5, "DisableWeapons: %s silenced %d frames by %s", techno->Techno_Type_Class()->Name(), d->disable, warhead->Name());
    }
}

// The sonar timer runs (Antares TechnoExt::CloakDisallowed's CloakSkipTimer.InProgress()): the techno may not
// cloak (TechnoClass::Cloaking_AI 0x6FB757, Is_Ready_To_Cloak 0x6FBDC0) and uncloaks (Should_Uncloak 0x6FBC90).
bool cloak_skip(TechnoClass const *techno)
{
    TechnoState const *state = technos.find(techno);
    bool skip = state && state->sonar_until > Frame;
    static int told = 0;
    if (skip && techno->Cloak != UNCLOAKED) say(told, 5, "sonar: %s is kept from cloaking", techno->Techno_Type_Class()->Name());
    return skip;
}

// TechnoClass::AI, as a foot object's EMP wears off (Antares EMPulse::DisableEMPEffect's last part): a unit
// whose driver was killed stays Harmless; a computer player's unit (not a harvester) takes
// [CombatDamage] EMPAIRecoverMission (Hunt when not set).
void emp_recovered(FootClass *foot)
{
    if (!foot) return;
    TechnoState const *state = technos.find(foot);
    if (state && state->driver_killed) {
        foot->QueueMission(MISSION_HARMLESS, true);
        return;
    }
    if (foot->Fetch_RTTI() == RTTI_UNIT) {
        UnitClass const *unit = (UnitClass const *)foot;
        // Antares sends harvesters back to their last mission (it records it as they are deactivated; the game's
        // own EMP leaves their mission alone here)
        if (unit->Class->Harvester || unit->Class->ResourceGatherer) return;
    }
    if (foot->House && !foot->House->Is_Human_Player()) {
        MissionType mission = emp_recover_mission != MISSION_NONE ? emp_recover_mission : MISSION_HUNT;
        foot->QueueMission(mission, false);
        static int told = 0;
        say(told, 5, "EMPAIRecoverMission: %s (%s) recovers to mission %d", foot->Techno_Type_Class()->Name(),
            house_name(foot->House), (int)mission);
    }
}

// TechnoClass::Can_Fire (Antares TechnoClass_CanFire_DisableWeapons 0x6FC0D3).
bool weapons_disabled(TechnoClass const *techno)
{
    TechnoState const *state = technos.find(techno);
    return state && state->disable_until > Frame;
}

// ---- types, rules, objects ----

void trigger_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char text[16];
    if (!(ini.Get_String(type.Name(), "Returnable", "", text, sizeof text) && text[0])) return;
    returnable.find_or_make(&type)->on = ini.Get_Bool(type.Name(), "Returnable", false);
}

void trigger_type_removed(AbstractTypeClass const *type) { returnable.remove(type); }

void trigger_read_rules(CCINIClass &ini)
{
    return_structures = ini.Get_Bool("General", "ReturnStructures", return_structures);
    if (&ini == RuleINI) emp_recover_mission = MISSION_NONE;   // the rules first, a map's own rules after
    keys_read_rules(ini);
    char text[32];
    if (ini.Get_String("CombatDamage", "EMPAIRecoverMission", "", text, sizeof text) && text[0]) {
        MissionType mission = MissionClass::Mission_From_Name(text);
        if (mission != MISSION_NONE) emp_recover_mission = mission;
        static int told = 0;
        say(told, 3, "[CombatDamage] EMPAIRecoverMission=%s (mission %d)", text, (int)mission);
    }
}

void trigger_techno_removed(TechnoClass const *techno)
{
    technos.remove(techno);
    keys_techno_removed(techno);
}

// A new or loaded game: no object or house carries any of this.
void trigger_clear()
{
    technos.clear();
    houses.clear();
    keys_clear();
}

// ---- saved games (chunk TRIG): the per-techno and per-house state above ----

int trigger_save(SaveOut &out)
{
    out.i32((int)emp_recover_mission);   // a map's [CombatDamage] may have set it; after_load reads only the rules
    int count = 0;
    technos.each([&](TechnoClass const *techno, TechnoState *) { if (techno->IsActive) ++count; });
    out.i32(count);
    technos.each([&](TechnoClass const *techno, TechnoState *state) {
        if (!techno->IsActive) return;
        out.techno(techno);
        out.flag(state->take_vehicle);
        out.flag(state->driver_killed);
        out.i32(state->disable_until);
        out.i32(state->sonar_until);
    });
    int house_count = 0;
    houses.each([&](HouseClass const *, HouseState *) { ++house_count; });
    out.i32(house_count);
    houses.each([&](HouseClass const *house, HouseState *state) {
        out.house(house);
        out.i32(state->aux_power);
    });
    return count + house_count;
}

int trigger_load(SaveIn &in)
{
    int restored = 0;
    int mission = in.i32();
    if (in.ok) emp_recover_mission = (MissionType)mission;
    int count = in.i32();
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        TechnoState state;
        state.take_vehicle = in.flag();
        state.driver_killed = in.flag();
        state.disable_until = in.i32();
        state.sonar_until = in.i32();
        if (!techno || !in.ok) continue;
        *technos.find_or_make(techno) = state;
        ++restored;
    }
    int house_count = in.i32();
    for (int n = 0; n < house_count && in.ok; ++n) {
        HouseClass *house = in.house();
        int aux = in.i32();
        if (!house || !in.ok) continue;
        houses.find_or_make(house)->aux_power = aux;
        house->RecalcPower = true;
        ++restored;
    }
    return restored;
}
}  // namespace ares
