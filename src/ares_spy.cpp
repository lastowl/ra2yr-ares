// SPDX-License-Identifier: BSD-4-Clause
// Ares's custom spy infiltration in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Building/Body.cpp BuildingExt::ExtData::InfiltratedBy, Ext/Building/
// Hooks.Infiltrate.cpp BuildingClass_Infiltrate 0x4571E0, Ext/BuildingType/Body.cpp LoadFromINIFile,
// Ext/TechnoType/Body.cpp Prerequisite.StolenTechs, Ext/House/Body.cpp RequirementsMet), Copyright (c)
// 2008+, All Ares Contributors.
//   [Building] SpyEffect.Custom=yes: a spy entering the building does this list instead of the game's
//   effects (BuildingClass::Infiltrate, 0x4571E0, is not run; an owner's or ally's spy does nothing):
//     SpyEffect.ResetRadar          the owner's map is shrouded again (the game's radar effect)
//     SpyEffect.PowerOutageDuration the owner's power goes out for that many frames
//     SpyEffect.StolenTechIndex     a list of bits 0..31 the spy's house gets (Prerequisite.StolenTechs)
//     SpyEffect.UndoReverseEngineer the owner's reverse-engineered types are dropped (there are none here:
//                                   only the announcement)
//     SpyEffect.ResetSuperweapons   the superweapons of the building and its upgrades start charging again
//     SpyEffect.StolenMoneyAmount   that much money (at most what the owner has) moves to the spy's house;
//     SpyEffect.StolenMoneyPercentage else this part of the owner's money
//     SpyEffect.UnitVeterancy       a barracks (Factory=InfantryType) or war factory (UnitType): the spy's
//                                   house builds veterans there (the game's flags);
//     SpyEffect.InfantryVeterancy / .VehicleVeterancy the same, whatever the building makes
//     SpyEffect.RevealProduction    the spy's player sees what the building makes (its cameo) when he
//                                   selects it (the building's SpiedBy bit, the game's own drawing)
//   [TechnoType] Prerequisite.StolenTechs=a,b,...: buildable only once the house holds all those bits.
//   Mental Omega: 68 buildings with SpyEffect.Custom, one Prerequisite.StolenTechs (STARDUSTB: 4).
// Not ported: SpyEffect.RevealRadar/.KeepRadar, .NavalVeterancy/.AircraftVeterancy/.BuildingVeterancy,
// .SuperWeapon/.SuperWeaponPermanent, .SabotageDelay (Mental Omega sets none). A house's stolen bits are
// kept in a saved game (spy_save/spy_load, ares_save.cpp).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "revent.h"
#include "super.h"
#include "suprtype.h"
#include "techtype.h"
#include "vox.h"
#include "ext_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

extern bool DAT_00884B8E;   // Map.IsToRedraw: what the game sets for its own veterancy effects

namespace ares {
namespace {
struct SpyType {
    bool custom = false;
    bool reveal_production = false;
    bool reset_supers = false;
    bool reset_radar = false;
    bool unit_veterancy = false;
    bool infantry_veterancy = false;
    bool vehicle_veterancy = false;
    bool undo_reverse = false;
    int power_outage = 0;
    int stolen_money = 0;
    float stolen_money_part = 0.0f;
    unsigned stolen_tech = 0;      // SpyEffect.StolenTechIndex, one bit each
    unsigned required_tech = 0;    // Prerequisite.StolenTechs (any techno type)
    bool any() const
    {
        return custom || reveal_production || reset_supers || reset_radar || unit_veterancy || infantry_veterancy ||
               vehicle_veterancy || undo_reverse || power_outage || stolen_money || stolen_money_part > 0.0f ||
               stolen_tech || required_tech;
    }
};
struct Stolen { unsigned bits = 0; };
ExtMap<AbstractTypeClass, SpyType> types;
ExtMap<HouseClass, Stolen> houses;

bool log_on()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

void say(char const *format, ...)
{
    static int told = 0;
    if (!log_on() || told >= 48) return;
    ++told;
    va_list args;
    va_start(args, format);
    fprintf(stderr, "ares: spy ");
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}

// A list of numbers 0..31 as bits (Antares: strtok on ",", atoi; -1 and other negatives are skipped).
unsigned read_bits(char *text, char const *section, char const *key)
{
    unsigned bits = 0;
    for (char *cur = strtok(text, ","); cur; cur = strtok(NULL, ",")) {
        int idx = atoi(cur);
        if ((unsigned)idx < 32u) bits |= 1u << idx;
        else if (idx >= 0 && log_on()) fprintf(stderr, "ares: [%s] %s: %d is not 0..31\n", section, key, idx);
    }
    return bits;
}

// Ares's BuildingTypeExt::GetSuperWeaponIndex(i, house) over SuperWeapon=, SuperWeapon2= and SuperWeapons=:
// each one the house may have is reset (the AuxBuilding is not asked, as in Ares).
bool reset_supers_of(BuildingTypeClass const *type, HouseClass *owner)
{
    if (!type || !owner) return false;
    bool any = false;
    int count = owner->SuperWeapon.Count();
    for (int s = 0; s < count; ++s) {
        if (s != type->SuperWeapon && s != type->SuperWeapon2 && !building_type_has_super(type, s)) continue;
        if (!super_available(owner, s) || !owner->SuperWeapon[s]) continue;
        owner->SuperWeapon[s]->Reset();
        any = true;
    }
    return any;
}
}  // namespace

// TechnoTypeClass::Read_INI's end: the SpyEffect.* keys of a building type, Prerequisite.StolenTechs of any.
// A key not in this INI keeps what an earlier one gave (Ares's Valueable::Read).
void spy_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    SpyType const *had = types.find(&type);
    SpyType s = had ? *had : SpyType();
    char text[256];
    if (ini.Get_String(section, "Prerequisite.StolenTechs", "", text, sizeof text))
        s.required_tech = read_bits(text, section, "Prerequisite.StolenTechs");
    if (type.Fetch_RTTI() == RTTI_BUILDINGTYPE) {
        s.custom = ini.Get_Bool(section, "SpyEffect.Custom", s.custom);
        s.reveal_production = ini.Get_Bool(section, "SpyEffect.RevealProduction", s.reveal_production);
        s.reset_supers = ini.Get_Bool(section, "SpyEffect.ResetSuperweapons", s.reset_supers);
        s.reset_radar = ini.Get_Bool(section, "SpyEffect.ResetRadar", s.reset_radar);
        s.unit_veterancy = ini.Get_Bool(section, "SpyEffect.UnitVeterancy", s.unit_veterancy);
        s.infantry_veterancy = ini.Get_Bool(section, "SpyEffect.InfantryVeterancy", s.infantry_veterancy);
        s.vehicle_veterancy = ini.Get_Bool(section, "SpyEffect.VehicleVeterancy", s.vehicle_veterancy);
        s.undo_reverse = ini.Get_Bool(section, "SpyEffect.UndoReverseEngineer", s.undo_reverse);
        s.power_outage = ini.Get_Int(section, "SpyEffect.PowerOutageDuration", s.power_outage);
        s.stolen_money = ini.Get_Int(section, "SpyEffect.StolenMoneyAmount", s.stolen_money);
        s.stolen_money_part = (float)ini.Get_Float(section, "SpyEffect.StolenMoneyPercentage", s.stolen_money_part);
        if (ini.Get_String(section, "SpyEffect.StolenTechIndex", "", text, sizeof text))
            s.stolen_tech = read_bits(text, section, "SpyEffect.StolenTechIndex");
    }
    if (s.any()) *types.find_or_make(&type) = s;
    else types.remove(&type);
}

void spy_type_removed(AbstractTypeClass const *type) { types.remove(type); }

// HouseClass's destructor, and after a load: the house's stolen bits go with it.
void spy_house_removed(HouseClass const *house) { houses.remove(house); }
void spy_clear() { houses.clear(); }

// The saved game's stolen technologies (ares_save.cpp; Antares HouseExt StolenTech).
int spy_save(SaveOut &out)
{
    int entries = 0;
    houses.each([&](HouseClass const *, Stolen *) { ++entries; });
    out.i32(entries);
    houses.each([&](HouseClass const *house, Stolen *stolen) { out.house(house); out.u32(stolen->bits); });
    return entries;
}

int spy_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        HouseClass *house = in.house();
        unsigned bits = in.u32();
        if (!house || !in.ok) continue;
        houses.find_or_make(house)->bits = bits;
        house->IsRecalcNeeded = true;
        ++restored;
    }
    return restored;
}

// HouseClass::Can_Build (Antares HouseExt::RequirementsMet, before PrerequisiteOverride): every bit of the
// type's Prerequisite.StolenTechs must have been stolen by the house.
bool spy_stolen_tech_met(HouseClass const *house, TechnoTypeClass const *type)
{
    SpyType const *s = type ? types.find(type) : NULL;
    if (!s || !s->required_tech) return true;
    Stolen const *h = house ? houses.find(house) : NULL;
    return h && (h->bits & s->required_tech) == s->required_tech;
}

// BuildingClass::Infiltrate's start (Antares BuildingClass_Infiltrate 0x4571E0 -> InfiltratedBy): true when the
// building has SpyEffect.Custom and its effects were done here (the game's are then skipped).
bool spy_infiltrate(BuildingClass *building, HouseClass *enterer)
{
    if (!building || !enterer || !building->Class) return false;
    SpyType const *t = types.find(building->Class);
    if (!t || !t->custom) return false;
    HouseClass *owner = building->House;
    if (!owner || owner == enterer || enterer->Is_Ally(owner)) return true;

    char const *name = building->Class->Name();
    char const *who = enterer->Class ? enterer->Class->Name() : "?";
    char const *whose = owner->Class ? owner->Class->Name() : "?";

    bool eva = false;
    if (enterer->Is_Player_Control() || owner->Is_Player_Control()) {
        if (RadarEventClass::Create(RADAREVENT_BUILDING_INFILTRATED, building->PositionCell)) eva = true;
    }
    bool eva_owner = owner->Is_Player_Control() && eva;
    bool eva_enterer = enterer->Is_Player_Control() && eva;
    bool applied = false;

    if (t->reset_radar) {
        owner->ReshroudMap();
        if (!owner->SpySatActive && eva_owner) VoxClass::Play("EVA_RadarSabotaged");
        if (!owner->SpySatActive && eva_enterer) VoxClass::Play("EVA_BuildingInfRadarSabotaged");
        applied = true;
        say("%s in %s's %s: radar reset", who, whose, name);
    }

    if (t->power_outage > 0) {
        owner->CreatePowerOutage(t->power_outage);
        if (eva_owner) VoxClass::Play("EVA_PowerSabotaged");
        if (eva_enterer) {
            VoxClass::Play("EVA_BuildingInfiltrated");
            VoxClass::Play("EVA_EnemyBasePoweredDown");
        }
        applied = true;
        say("%s in %s's %s: power outage", who, whose, name);
    }

    if (t->stolen_tech) {
        houses.find_or_make(enterer)->bits |= t->stolen_tech;
        enterer->IsRecalcNeeded = true;
        if (eva_owner) VoxClass::Play("EVA_TechnologyStolen");
        if (eva_enterer) {
            VoxClass::Play("EVA_BuildingInfiltrated");
            VoxClass::Play("EVA_NewTechnologyAcquired");
        }
        applied = true;
        say("%s in %s's %s: stolen tech now %08x", who, whose, name, houses.find(enterer)->bits);
    }

    // No reverse engineering here: the list Ares clears is always empty; the rest is Ares's.
    if (t->undo_reverse) {
        reverse_undo(owner);
        owner->IsRecalcNeeded = true;
        if (eva_owner) VoxClass::Play("EVA_BuildingInfiltrated");
        if (eva_enterer) VoxClass::Play("EVA_BuildingInfiltrated");
        applied = true;
        say("%s in %s's %s: reverse engineering undone", who, whose, name);
    }

    if (t->reset_supers) {
        bool reset = reset_supers_of(building->Class, owner);
        int upgrades = building->Class->Upgrades;
        if (upgrades > BUILDING_UPGRADE_MAX) upgrades = BUILDING_UPGRADE_MAX;
        for (int i = 0; i < upgrades; ++i)
            if (building->Upgrades[i] && reset_supers_of(building->Upgrades[i], owner)) reset = true;
        if (reset) {
            if (eva_owner || eva_enterer) VoxClass::Play("EVA_BuildingInfiltrated");
            applied = true;
            say("%s in %s's %s: superweapons reset", who, whose, name);
        }
    }

    int bounty = 0;
    int available = (int)owner->Available_Money();
    if (t->stolen_money > 0) bounty = t->stolen_money;
    else if (t->stolen_money_part > 0.0f) bounty = (int)(available * t->stolen_money_part);
    if (bounty > 0) {
        if (bounty > available) bounty = available;
        owner->Spend_Money(bounty);
        enterer->Refund_Money(bounty);
        if (eva_owner) VoxClass::Play("EVA_CashStolen");
        if (eva_enterer) VoxClass::Play("EVA_BuildingInfCashStolen");
        applied = true;
        say("%s in %s's %s: %d money stolen", who, whose, name, bounty);
    }

    bool promoted = false;
    if (t->unit_veterancy) {
        if (building->Class->ToBuild == RTTI_INFANTRYTYPE) {
            enterer->BarracksInfiltrated = true;
            promoted = true;
        } else if (building->Class->ToBuild == RTTI_UNITTYPE) {
            enterer->WarFactoryInfiltrated = true;
            promoted = true;
        }
    }
    if (t->infantry_veterancy) {
        enterer->BarracksInfiltrated = true;
        promoted = true;
    }
    if (t->vehicle_veterancy) {
        enterer->WarFactoryInfiltrated = true;
        promoted = true;
    }
    if (promoted) {
        enterer->IsRecalcNeeded = true;
        if (enterer->Is_Player_Control()) DAT_00884B8E = true;
        if (eva_owner) VoxClass::Play("EVA_TechnologyStolen");
        if (eva_enterer) {
            VoxClass::Play("EVA_BuildingInfiltrated");
            VoxClass::Play("EVA_NewTechnologyAcquired");
        }
        applied = true;
        say("%s in %s's %s: veterans", who, whose, name);
    }

    // RA1's spying (Ares #633): the game draws the building's production for the houses in SpiedBy.
    if (t->reveal_production && enterer->Class) {
        building->SpiedBy |= 1u << enterer->Class->House;
        if (eva_owner || eva_enterer) VoxClass::Play("EVA_BuildingInfiltrated");
        applied = true;
        say("%s in %s's %s: production shown", who, whose, name);
    }

    if (applied) building->Mark(MARK_CHANGE);
    return true;
}
}  // namespace ares
