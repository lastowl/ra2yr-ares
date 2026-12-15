// SPDX-License-Identifier: BSD-4-Clause
// Ares's house, base plan, team and superweapon hooks not ported elsewhere, in the native Yuri's Revenge
// (ares/README.md): ported from Antares (vendor/antares/src/Ext/House/Hooks.cpp 0x50965E, 0x500CC5, 0x4F62FF;
// Ext/House/Hooks.BasePlan.cpp 0x5055D8, 0x505B58/0x505C34/0x505CF1, 0x50610E, 0x4F65BF, 0x5D7337;
// Ext/House/Hooks.Queue.cpp 0x50B370; Ext/House/Hooks.Battery.cpp 0x508E66; Ext/House/Body.cpp
// BuildLimitRemaining, CountOwnedNowTotal, IsDisabledFromShell; Ext/SWType/Hooks.cpp 0x6A932B, 0x4463F0/
// 0x44656D, 0x450F9E/0x451132, 0x449716 with 0x457630, 0x6CC053, 0x6CBCDE; Ext/SWType/Hooks.Update.cpp
// GetSuperWeaponStatuses's SWAllowed; Ext/SWType/Hooks.Legacy.cpp 0x7187DA; Ext/Team/Hooks.cpp 0x6EF8A1,
// 0x65DBB3; Ext/HouseType/Body.cpp GetParadropPlane; Ext/Building/Body.cpp GetFirstSuperWeapon;
// Ext/BuildingType/Body.cpp GetSuperWeaponIndex; Misc/Crates.cpp 0x481C6C..0x483226), Copyright (c) 2008+,
// All Ares Contributors.
// No INI key turns most of these on: they are how Ares runs the game.
//   Superweapon cameo tip: a superweapon with a negative Money.Amount= shows its price under its name, as a
//     unit's cameo does ("<name>\n$<cost>"; Mental Omega: about 60 superweapons).
//   Superweapon building animations: a building's SuperAnim and its ChargedAnimTime= follow the first of its
//     superweapons (SuperWeapon=, SuperWeapon2=, SuperWeapons=) its owner may have, not "every superweapon
//     whose Type= number equals the building's SuperWeapon index" (the game's: right only for the first 12
//     superweapons in [SuperWeaponTypes]; Mental Omega's Nanofiber Sync, Great Tempest, Blasticade, Boidbase,
//     Rage Inductor and others had no charge animation, the Nuclear Silo played every MultiMissile's).
//   A building with a weapon and a superweapon guards like Ares 3.0p1 does: it attacks on its own unless it has
//     a SuperWeapon2= its owner may have (Antares reproduces Ares's FirstActiveSWIdx reading the second slot).
//   The cameo's charge wedge reaches the full 54 steps (the game stopped at 53: the last wedge never went).
//   The Chronosphere's placement marker stays while any Type=ChronoWarp superweapon (not only index 4) aims.
//   SuperWeaponsAllowed / the "Superweapons" game option never applies to campaign missions (base planning,
//     Can_Build, granting superweapons).
//   An active Type=Battery superweapon keeps the radar on through low power.
//   AI teams: a team is only formed when the house may still build enough of each member (BuildLimit=, minus
//     what it owns; [GlobalControls] AllowBypassBuildLimit= lifts it); "Gather at Enemy Base" (script action
//     53) gathers AISafeDistance plus the action's argument from the enemy base.
//   Sidebar: BuildLimit counts what is owned now with deployed/undeployed forms, upgrades and hijackers, and an
//     object in production is not counted twice (Ares #1286800: a BuildLimit=2 unit could not be queued twice);
//     an AirportBound aircraft is held by its docks and then by BuildLimit too (#896082).
//   Reinforcement paradrops (team types with a paradrop origin) come in the country's (else the side's)
//     ParaDrop.Aircraft= plane, not always PDPLANE (Mental Omega sets PDPLANE2..5 and MIGSPY).
//   Crates: armour, speed, firepower and cloak crates look at what crates gave a unit, not at its biases, so a
//     unit under an AttachEffect (ares_attach.cpp) still gets the upgrade (Ares keeps crate multipliers apart).
//   Robustness, no change for Mental Omega: a chronoshifted iron-curtained unit does not crush itself; a base
//     plan of fewer than four entries is padded instead of read past its end; no shipyard, no base unit, no
//     starting infantry and a house name longer than 20 characters no longer crash or overrun.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "factory.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "session.h"
#include "side.h"
#include "stringtable.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != nullptr; }

void say(int &told, int most, char const *format, ...) __attribute__((format(printf, 3, 4)));
void say(int &told, int most, char const *format, ...)
{
    if (!logging() || told >= most) return;
    ++told;
    va_list args;
    va_start(args, format);
    fputs("ares: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}

char const *house_label(HouseClass const *house)
{
    return house && house->Class ? ((AbstractTypeClass const *)house->Class)->Name() : "?";
}

// [SuperWeaponType] keys this file needs: Money.Amount= (the cameo tip; ares_super.cpp reads it for the
// launch too) and whether Type=Battery.
struct SuperKeys {
    int money = 0;
    bool battery = false;
};
ExtMap<AbstractTypeClass, SuperKeys> supers;

// What crates gave a techno (Antares TechnoExt Crate_*Multiplier, Crate_Cloakable). A techno that was on the
// map when a saved game was loaded has "legacy" set: its crates are not known, the game's own test applies.
struct Crates {
    double mult[3] = {1.0, 1.0, 1.0};   // armour, speed, firepower
    bool cloak = false;
    bool legacy = false;
};
ExtMap<TechnoClass, Crates> crates;

// The superweapon index a building type grants in its n-th slot (Antares BuildingTypeExt::GetSuperWeaponIndex):
// SuperWeapon=, SuperWeapon2=, then SuperWeapons= (here in index order: ares_buildsw.cpp keeps the list by name).
bool super_slot_available(HouseClass const *house, int index)
{
    if (index < 0 || !house || index >= house->SuperWeapon.Count()) return true;
    if (!super_available(house, index)) return false;
    // SWTypeExt::IsAvailable's AuxBuilding= (super_available leaves it to the game's FirstActiveSWIdx)
    BuildingTypeClass const *aux = SuperWeaponTypes[index]->AuxBuilding;
    return !(aux != NULL && house->ABQuantity.Value(aux->HeapID) == 0);
}

// Ares's CountOwnedNow / CountOwnedEver (HouseExt::CountOwnedNowTotal).
int owned_now(HouseClass const *house, TechnoTypeClass const *type)
{
    int sum = 0;
    switch (type->Fetch_RTTI()) {
    case RTTI_BUILDINGTYPE: {
        BuildingTypeClass const *btype = (BuildingTypeClass const *)type;
        if (btype->PowersUpBuilding[0] != '\0') {
            for (int i = 0; i < house->Buildings.Count(); ++i) {
                BuildingClass const *b = house->Buildings[i];
                if (!b || !b->Class || stricmp(b->Class->Name(), (char const *)btype->PowersUpBuilding)) continue;
                for (int u = 0; u < (int)(sizeof b->Upgrades / sizeof b->Upgrades[0]); ++u)
                    if (b->Upgrades[u] == btype) ++sum;
            }
        } else {
            sum = house->BQuantity.Value(type->Fetch_Heap_ID());
            if (type->UndeploysInto) sum += house->UQuantity.Value(type->UndeploysInto->Fetch_Heap_ID());
        }
        break;
    }
    case RTTI_UNITTYPE:
        sum = house->UQuantity.Value(type->Fetch_Heap_ID());
        if (type->DeploysInto) sum += house->BQuantity.Value(type->DeploysInto->Fetch_Heap_ID());
        break;
    case RTTI_INFANTRYTYPE:
        sum = house->IQuantity.Value(type->Fetch_Heap_ID());
        if (((InfantryTypeClass const *)type)->IsVehicleThief) {
            for (int i = 0; i < Units.Count(); ++i) {
                UnitClass const *unit = Units[i];
                if (unit && unit->House == house && (int)unit->EnteredByInfType == type->Fetch_Heap_ID()) ++sum;
            }
        }
        break;
    case RTTI_AIRCRAFTTYPE:
        sum = house->AQuantity.Value(type->Fetch_Heap_ID());
        break;
    default:
        break;
    }
    return sum;
}

int owned_ever(HouseClass const *house, TechnoTypeClass const *type)
{
    switch (type->Fetch_RTTI()) {
    case RTTI_BUILDINGTYPE: return house->PBQuantity.Value(type->Fetch_Heap_ID());
    case RTTI_UNITTYPE: return house->PUQuantity.Value(type->Fetch_Heap_ID());
    case RTTI_INFANTRYTYPE: return house->PIQuantity.Value(type->Fetch_Heap_ID());
    case RTTI_AIRCRAFTTYPE: return house->PAQuantity.Value(type->Fetch_Heap_ID());
    default: return 0;
    }
}

// HouseExt::BuildLimitRemaining.
int build_limit_remaining(HouseClass const *house, TechnoTypeClass const *type)
{
    int limit = type->BuildLimit;
    if (limit >= 0) return limit - owned_now(house, type);
    return -limit - owned_ever(house, type);
}
}  // namespace

// ---- [SuperWeaponType] keys (ares_super.cpp super_read_type / super_type_removed) ----

void house_read_super(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    if (!ini.Is_Present(section)) return;
    char text[64];
    bool has_money = ini.Get_String(section, "Money.Amount", "", text, sizeof text) && text[0];
    bool has_type = ini.Get_String(section, "Type", "", text, sizeof text) && text[0];
    if (!has_money && !has_type && !supers.find(&type)) return;
    SuperKeys &k = *supers.find_or_make(&type);
    if (has_money) k.money = ini.Get_Int(section, "Money.Amount", k.money);
    if (has_type) k.battery = !strcasecmp(text, "Battery");
}

void house_super_removed(AbstractTypeClass const *type) { supers.remove(type); }

// ---- SidebarClass::StripClass::Help_Text (Antares StripClass_GetTip_MoneySW 0x6A932B) ----
// A superweapon that costs money (Money.Amount < 0) shows its price like a unit: TXT_MONEY_FORMAT_2 with its
// name, or TXT_MONEY_FORMAT_1 alone when cameo names are on or it has none; the last space becomes a line
// break. NULL: the game's tip (the name).
unsigned short const *house_super_tip(SuperWeaponTypeClass const *type, unsigned short *buffer, bool cameo_text)
{
    SuperKeys const *k = type ? supers.find(type) : NULL;
    if (!k || k->money >= 0 || !buffer) return NULL;
    enum { TIP_MAX = 0x42 };   // DAT_00B07BC4 holds 66 wide characters (0x100 overflowed into TabButtons)
    int cost = -k->money;
    if (cameo_text || !type->UIName || !type->UIName[0]) {
        wchar_t const *format = StringTable::LoadString("TXT_MONEY_FORMAT_1", NULL, __FILE__, __LINE__);
        ra2__snwprintf(buffer, TIP_MAX, format, cost);
    } else {
        wchar_t const *format = StringTable::LoadString("TXT_MONEY_FORMAT_2", NULL, __FILE__, __LINE__);
        ra2__snwprintf(buffer, TIP_MAX, format, type->UIName, cost);
    }
    buffer[TIP_MAX - 1] = 0;
    for (int i = (int)ra2_wcslen(buffer); i >= 0; --i) {
        if (buffer[i] == L' ') {
            buffer[i] = L'\n';
            break;
        }
    }
    static int told = 0;
    say(told, 3, "superweapon tip: %s costs %d", type->Name(), cost);
    return buffer;
}

// ---- superweapon buildings' animations (Antares BuildingClass_Place_SuperWeaponAnimsA/B 0x4463F0/0x44656D,
// BuildingClass_ProcessAnims_SuperWeaponsA/B 0x450F9E/0x451132; BuildingExt::GetFirstSuperWeapon) ----
// The building's first superweapon its owner may have; NULL: none.
SuperClass *house_first_super(BuildingClass const *building)
{
    if (!building || !building->Class || !building->House) return NULL;
    HouseClass const *house = building->House;
    BuildingTypeClass const *type = building->Class;
    int const count = house->SuperWeapon.Count();
    int first = -1;
    int slots[2] = {(int)type->SuperWeapon, (int)type->SuperWeapon2};
    for (int i = 0; i < 2 && first < 0; ++i)
        if (slots[i] >= 0 && super_slot_available(house, slots[i])) first = slots[i];
    if (first < 0 && building_type_super_count(type) > 0) {
        for (int index = 0; index < SuperWeaponTypes.Count() && first < 0; ++index)
            if (building_type_has_super(type, index) && super_slot_available(house, index)) first = index;
    }
    if (first < 0 || first >= count) return NULL;
    SuperClass *super = house->SuperWeapon[first];
    static int told = 0;
    if (super && type->SuperWeapon != (SuperWeaponType)first)
        say(told, 4, "superweapon anims: %s follows %s", type->Name(), SuperWeaponTypes[first]->Name());
    return super;
}

// BuildingClass::Mission_Guard's "idle" (Antares BuildingClass_Mi_Guard_HasFirstSW 0x449716 with
// BuildingClass_SWAvailable 0x457630): Ares 3.0p1's FirstActiveSWIdx reads the SECOND slot (Antares keeps the
// defect on purpose), so a building is idle (attacks what it targets) unless its SuperWeapon2= is available.
bool house_guard_idle(BuildingClass const *building)
{
    if (!building || !building->Class) return true;
    int index = (int)building->Class->SuperWeapon2;
    if (index >= 0 && !super_slot_available(building->House, index)) index = -1;
    return index == -1;
}

// ---- SWAllowed and campaigns (Antares HouseClass_GenerateAIBuildList_SWAllowed 0x5055D8,
// HouseExt::IsDisabledFromShell, GetSuperWeaponStatuses) ----
// Whether superweapons the shell can disable are allowed: always in a campaign mission.
bool house_sw_allowed()
{
    if (Session.Options.SWAllowed) return true;
    if (Session.Type != GAME_NORMAL) return false;
    static int told = 0;
    say(told, 1, "SWAllowed: off in the options, a campaign mission keeps its superweapons");
    return true;
}

// ---- HouseClass::Recalc_Radar_Availability (Antares HouseClass_UpdateRadar_Battery 0x508E66) ----
// An active (draining) Type=Battery superweapon: the radar works through low power.
bool house_battery_active(HouseClass const *house)
{
    if (!house) return false;
    for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
        SuperClass const *super = house->SuperWeapon[i];
        if (!super || !super->IsPresent || super->ChargeDrainState != SuperClass::FIRESTORM_ON) continue;
        SuperKeys const *k = supers.find(super->Class);
        if (!k || !k->battery) continue;
        static int told = 0;
        say(told, 3, "battery %s keeps %s's radar powered", super->Class->Name(), house_label(house));
        return true;
    }
    return false;
}

// ---- HouseClass::Can_Create_Team (Antares HouseClass_CanInstantiateTeam 0x50965E) ----
// A member type the house has a factory for: may it build `amount` more (BuildLimit; AllowBypassBuildLimit
// lifts it)? false: the team is only possible by recruiting (campaign), as for a type without a factory.
bool house_team_member_buildable(HouseClass const *house, TechnoTypeClass const *type, int amount)
{
    if (!house || !type) return true;
    if (bypass_build_limit(house)) return true;
    int remaining = build_limit_remaining(house, type);
    if (remaining >= amount) return true;
    static int told = 0;
    say(told, 5, "team: %s may build %d more %s, the task force wants %d", house_label(house), remaining,
        type->Name(), amount);
    return false;
}

// ---- HouseClass::FUN_0050B370, the sidebar's "cameo disabled" (Antares HouseClass_ShouldDisableCameo 0x50B370)
// without its factory test (the game's function has none either). factory: the type's primary factory.
bool house_disable_cameo(HouseClass const *house, TechnoTypeClass const *type, FactoryClass *factory)
{
    if (!type) return true;
    if (type->Fetch_RTTI() == RTTI_AIRCRAFTTYPE && ((AircraftTypeClass const *)type)->IsAirportBound) {
        int owned = 0, queued = 0;
        for (int i = 0; i < Rule->PadAircraft.Count(); ++i) {
            AircraftTypeClass const *pad = Rule->PadAircraft[i];
            if (!pad) continue;
            owned += house->AAQuantity.Value(pad->Fetch_Heap_ID());
            if (factory) queued += factory->Total(pad);
        }
        // #896082: the docks, then BuildLimit too
        if (owned + queued >= house->AirportDocks) return true;
    }
    int queued = 0;
    if (factory) {
        queued = factory->Total(type);
        // #1286800: the object in production is in the queue and already in the house's counts
        TechnoClass const *object = factory->Get_Object();
        if (object && object->Techno_Type_Class() == type && type->BuildLimit > 0) --queued;
    }
    bool disabled = build_limit_remaining(house, type) - queued <= 0;
    static int told = 0;
    if (!disabled && type->BuildLimit > 1 && queued > 0)
        say(told, 4, "BuildLimit: %s may queue another %s (%d queued)", house_label(house), type->Name(), queued);
    return disabled;
}

// ---- TeamClass::TMission_MOVE_TO_ENEMY_APPROACH (Antares TeamClass_GatherAtEnemyBase_Distance 0x6EF8A1) ----
int house_enemy_gather_distance(int argument)
{
    static int told = 0;
    if (argument) say(told, 5, "Gather at Enemy Base: %d cells (AISafeDistance + %d)", Rule->AISafeDistance + argument, argument);
    return Rule->AISafeDistance + argument;
}

// ---- reinforcement paradrops (Antares TeamTypeClass_CreateInstance_Plane 0x65DBB3,
// HouseTypeExt::GetParadropPlane): [Country] ParaDrop.Aircraft=, else [Side]'s, else PDPLANE ----
TechnoTypeClass const *house_paradrop_plane(HouseClass const *house)
{
    if (!RuleINI || !house || !house->Class) return NULL;
    CCINIClass &ini = *RuleINI;
    char text[64];
    char const *country = ((AbstractTypeClass const *)house->Class)->Name();
    int side = house->Class->Side;
    int index = -1;
    if (ini.Get_String(country, "ParaDrop.Aircraft", "", text, sizeof text) && text[0])
        index = (int)AircraftTypeClass::From_Name(text);
    if (index < 0 && side >= 0 && side < Sides.Count()
        && ini.Get_String(Sides[side]->Name(), "ParaDrop.Aircraft", "", text, sizeof text) && text[0])
        index = (int)AircraftTypeClass::From_Name(text);
    if (index < 0 || index >= AircraftTypes.Count()) return NULL;
    static int told = 0;
    say(told, 4, "reinforcement paradrop for %s in %s", country, AircraftTypes[index]->Name());
    return AircraftTypes[index];
}

// ---- house names (Antares HouseClass_CTOR_FixNameOverflow 0x4F62FF, HouseClass_InitFromINI_FixBufferLimits
// 0x500CC5): at most 20 characters into HouseClass::UIName[21] ----
void house_copy_ui_name(wchar_t *name, wchar_t const *from)
{
    int n = 0;
    if (from) for (; n < 20 && from[n]; ++n) name[n] = from[n];
    name[n] = 0;
}

// ---- crates (Antares Misc/Crates.cpp CellClass_CrateBeingCollected_Armor1/Speed1/Firepower1/Cloak1 and
// _Armor2/Speed2/Firepower2/Cloak2) ----
// kind 0 armour, 1 speed, 2 firepower: has a crate of this kind already upgraded the techno (the crate turns
// into money)?
bool house_crate_taken(TechnoClass const *techno, int kind)
{
    if (!techno || kind < 0 || kind > 2) return false;
    Crates const *c = crates.find(techno);
    if (c && !c->legacy) return c->mult[kind] != 1.0;
    // not known (on the map when a game was loaded): the game's test
    double bias = kind == 0 ? techno->ArmorBias : kind == 2 ? techno->FirepowerBias
        : techno->Is_Foot() ? ((FootClass const *)techno)->SpeedBias : 1.0;
    return bias != 1.0;
}

// The crate upgrades the techno by `multiplier` (the game then multiplies its bias, on top of what attached
// effects put there): false if a crate of this kind already did.
bool house_crate_apply(TechnoClass *techno, int kind, double multiplier)
{
    if (!techno || kind < 0 || kind > 2 || house_crate_taken(techno, kind)) return false;
    Crates &c = *crates.find_or_make(techno);
    if (c.legacy) {
        // known now: what the biases hold is the crates'
        c.legacy = false;
        c.mult[0] = techno->ArmorBias;
        c.mult[1] = techno->Is_Foot() ? ((FootClass const *)techno)->SpeedBias : 1.0;
        c.mult[2] = techno->FirepowerBias;
    }
    c.mult[kind] = multiplier;
    static int told = 0;
    say(told, 6, "crate: %s %s x%.2f", techno->Techno_Type_Class()->Name(),
        kind == 0 ? "armour" : kind == 1 ? "speed" : "firepower", multiplier);
    return true;
}

// The cloak crate: money if the techno cloaks by itself (TechnoExt::CanICloakByDefault: its type's Cloakable=
// or a veterancy cloak ability) or a crate already made it cloakable; an attached effect's cloak does not
// count.
bool house_crate_cloak_taken(TechnoClass const *techno)
{
    if (!techno) return false;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if ((type && type->IsCloakable) || techno->Has_Ability(ABILITY_CLOAK)) return true;
    Crates const *c = crates.find(techno);
    if (c && c->legacy) return techno->IsCloakable;   // not known: the game's test
    return c && c->cloak;
}

void house_crate_cloak(TechnoClass *techno)
{
    if (!techno) return;
    Crates &c = *crates.find_or_make(techno);
    if (c.legacy) {
        c.legacy = false;
        c.mult[0] = techno->ArmorBias;
        c.mult[1] = techno->Is_Foot() ? ((FootClass const *)techno)->SpeedBias : 1.0;
        c.mult[2] = techno->FirepowerBias;
    }
    c.cloak = true;
    static int told = 0;
    say(told, 3, "crate: %s cloakable", techno->Techno_Type_Class()->Name());
}

// TechnoClass's destructor: its crate record goes (not behind ares::enabled: it only drops data).
void house_crate_removed(TechnoClass const *techno) { crates.remove(techno); }

// Load_Game (ares_load.cpp after_load): the loaded technos' crates are not in the save; the game's test
// stands for them until one of them takes a crate.
void house_after_load()
{
    crates.clear();
    for (int i = 0; i < Technos.Count(); ++i)
        if (Technos[i]) crates.find_or_make(Technos[i])->legacy = true;
}
}  // namespace ares
