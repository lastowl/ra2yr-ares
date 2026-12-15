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
//     SpyEffect.NavalVeterancy / .AircraftVeterancy / .BuildingVeterancy: the spy's house builds veteran
//                                   ships (Naval=yes vehicles), aircraft, buildings (Trainable= ones)
//     SpyEffect.SuperWeapon         the spy's house is given that superweapon, a one-time shot unless
//                                   SpyEffect.SuperWeaponPermanent=yes (then it cannot be put on hold)
//     SpyEffect.SabotageDelay       the building is armed as with a C4 charge (frames; negative: C4Delay)
//     SpyEffect.RevealRadar         the spy's player sees what the owner sees (on a Radar=yes building: the
//                                   game's RadarSpied bits, made again from each such building), for as
//                                   long as the building stands, or for good with SpyEffect.KeepRadar=yes
//                                   (Antares BuildingExt::UpdateDisplayTo, hooks 0x44F7A0, 0x44161C,
//                                   0x448312, 0x448D95)
//   [Country] VeteranBuildings=: the country's buildings that start veteran (Antares BuildingClass_Init_Academy).
// A house's stolen bits, its stolen veterancy and its kept radar reveal are kept in a saved game
// (spy_save/spy_load, ares_save.cpp).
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
#include "_rules.h"
#include "rules.h"
#include "_map.h"
#include "techno.h"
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
    bool naval_veterancy = false, aircraft_veterancy = false, building_veterancy = false;
    bool reveal_radar = false, keep_radar = false, super_permanent = false;
    char super_weapon[32] = "";   // SpyEffect.SuperWeapon, found by name when used
    int sabotage = 0;             // SpyEffect.SabotageDelay
    int power_outage = 0;
    int stolen_money = 0;
    float stolen_money_part = 0.0f;
    unsigned stolen_tech = 0;      // SpyEffect.StolenTechIndex, one bit each
    unsigned required_tech = 0;    // Prerequisite.StolenTechs (any techno type)
    bool any() const
    {
        return custom || reveal_production || reset_supers || reset_radar || unit_veterancy || infantry_veterancy ||
               vehicle_veterancy || undo_reverse || power_outage || stolen_money || stolen_money_part > 0.0f ||
               stolen_tech || required_tech || naval_veterancy || aircraft_veterancy || building_veterancy ||
               reveal_radar || keep_radar || super_weapon[0] || sabotage;
    }
};
struct Stolen {
    unsigned bits = 0;
    bool naval = false, aircraft = false, building = false;   // SpyEffect.<kind>Veterancy taken
    unsigned radar_kept = 0;       // SpyEffect.KeepRadar: houses (by country bit) that keep the reveal
};
struct CountryVet { int count = 0; BuildingTypeClass const *types[64]; };
ExtMap<HouseTypeClass, CountryVet> countries;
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
        s.naval_veterancy = ini.Get_Bool(section, "SpyEffect.NavalVeterancy", s.naval_veterancy);
        s.aircraft_veterancy = ini.Get_Bool(section, "SpyEffect.AircraftVeterancy", s.aircraft_veterancy);
        s.building_veterancy = ini.Get_Bool(section, "SpyEffect.BuildingVeterancy", s.building_veterancy);
        s.reveal_radar = ini.Get_Bool(section, "SpyEffect.RevealRadar", s.reveal_radar);
        s.keep_radar = ini.Get_Bool(section, "SpyEffect.KeepRadar", s.keep_radar);
        s.super_permanent = ini.Get_Bool(section, "SpyEffect.SuperWeaponPermanent", s.super_permanent);
        s.sabotage = ini.Get_Int(section, "SpyEffect.SabotageDelay", s.sabotage);
        if (ini.Get_String(section, "SpyEffect.SuperWeapon", "", text, sizeof text)) {
            if (!strcasecmp(text, "none") || !strcasecmp(text, "<none>")) s.super_weapon[0] = 0;
            else { strncpy(s.super_weapon, text, sizeof s.super_weapon - 1); s.super_weapon[sizeof s.super_weapon - 1] = 0; }
        }
    }
    if (s.any()) *types.find_or_make(&type) = s;
    else types.remove(&type);
}

void spy_type_removed(AbstractTypeClass const *type) { types.remove(type); }

// HouseClass's destructor, and after a load: the house's stolen bits go with it.
void spy_house_removed(HouseClass const *house) { houses.remove(house); degrade_house_removed(house); }
void spy_clear() { houses.clear(); degrade_clear(); }

// The saved game's stolen technologies (ares_save.cpp; Antares HouseExt StolenTech).
int spy_save(SaveOut &out)
{
    int entries = 0;
    houses.each([&](HouseClass const *, Stolen *) { ++entries; });
    out.i32(entries);
    houses.each([&](HouseClass const *house, Stolen *stolen) {
        out.house(house);
        out.u32(stolen->bits);
        out.flag(stolen->naval);
        out.flag(stolen->aircraft);
        out.flag(stolen->building);
        out.u32(stolen->radar_kept);
    });
    return entries;
}

int spy_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        HouseClass *house = in.house();
        unsigned bits = in.u32();
        Stolen more;
        if (in.version >= 2) {
            more.naval = in.flag();
            more.aircraft = in.flag();
            more.building = in.flag();
            more.radar_kept = in.u32();
        }
        if (!house || !in.ok) continue;
        more.bits = bits;
        *houses.find_or_make(house) = more;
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

    if (t->super_weapon[0]) {
        int index = -1;
        for (int i = 0; i < SuperWeaponTypes.Count(); ++i)
            if (SuperWeaponTypes[i] && !strcasecmp(SuperWeaponTypes[i]->Name(), t->super_weapon)) { index = i; break; }
        SuperClass *super = index >= 0 && index < enterer->SuperWeapon.Count() ? enterer->SuperWeapon[index] : NULL;
        if (super) {
            bool permanent = t->super_permanent;
            bool on_hold = super->Class->IsPowered && enterer->Power_Fraction() < 1.0;
            if (super->Grant(!permanent, enterer == PlayerPtr, on_hold)) {
                if (permanent) super->NeedsBuilding = false;
                if (enterer == PlayerPtr) {
                    Map.Add(RTTI_SPECIAL, index);
                    Map.Flag_To_Redraw(GS_REDRAW_ALL);
                }
                if (eva_owner || eva_enterer) VoxClass::Play("EVA_BuildingInfiltrated");
                applied = true;
                say("%s in %s's %s: superweapon %s given%s", who, whose, name, t->super_weapon, permanent ? " for good" : "");
            }
        }
    }

    if (int sabotage = t->sabotage) {
        if (sabotage < 0) sabotage = (int)(Rule->C4Delay * 900.0);
        if (sabotage >= 0) {
            building->IsGoingToBlow = true;
            building->CountDown = sabotage;
            say("%s in %s's %s: sabotaged, %d frames", who, whose, name, sabotage);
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
    if (t->naval_veterancy || t->aircraft_veterancy || t->building_veterancy) {
        Stolen &h = *houses.find_or_make(enterer);
        h.naval = h.naval || t->naval_veterancy;
        h.aircraft = h.aircraft || t->aircraft_veterancy;
        h.building = h.building || t->building_veterancy;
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

    if (t->reveal_radar && enterer->Class) {
        unsigned bit = 1u << enterer->Class->House;
        if (t->keep_radar) houses.find_or_make(owner)->radar_kept |= bit;
        building->SpiedBy |= bit;
        spy_update_radar(building);
        if (eva_owner || eva_enterer) VoxClass::Play("EVA_BuildingInfiltrated");
        Map.Complete_Radar_Refresh();
        Map.Flag_To_Redraw(GS_REDRAW_ALL);
        applied = true;
        say("%s in %s's %s: radar revealed%s", who, whose, name, t->keep_radar ? " for good" : "");
    }

    if (applied) building->Mark(MARK_CHANGE);
    return true;
}

// BuildingClass::Update_Radar_Spied (Antares BuildingExt::UpdateDisplayTo, 0x44F7A0): on a Radar= building,
// the owner's RadarSpied is made again from the kept reveals and the SpiedBy bits of its standing buildings
// with SpyEffect.RevealRadar=yes. True if done (the game's own is then skipped).
bool spy_update_radar(BuildingClass *building)
{
    if (!building || !building->Class) return true;
    if (!building->Class->IsRadar) return true;
    HouseClass *house = building->House;
    if (!house) return true;
    Stolen const *h = houses.find(house);
    house->RadarSpied = h ? h->radar_kept : 0;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass const *b = house->Buildings[i];
        if (!b || b->IsInLimbo || !b->Class) continue;
        SpyType const *t = types.find(b->Class);
        if (t && t->reveal_radar) house->RadarSpied |= b->SpiedBy;
    }
    Map.Flag_To_Redraw(GS_REDRAW_ALL);
    return true;
}

// The units' initialisation (Antares *_Init_Academy): SpyEffect.NavalVeterancy / AircraftVeterancy /
// BuildingVeterancy and the country's VeteranBuildings=. kind: 0 infantry, 1 vehicle, 2 aircraft, 3 building.
void spy_veterancy(TechnoClass *techno, int kind)
{
    if (!techno || !techno->House) return;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (!type) return;
    HouseClass const *house = techno->House;
    Stolen const *h = houses.find(house);
    bool vet = false;
    if (kind == 1 && h && h->naval && type->IsTrainable && type->Naval) vet = true;
    if (kind == 2 && h && h->aircraft && type->IsTrainable) vet = true;
    if (kind == 3) {
        if (h && h->building && type->IsTrainable) vet = true;
        CountryVet const *c = house->Class ? countries.find(house->Class) : NULL;
        if (c) for (int i = 0; i < c->count; ++i) if (c->types[i] == type) vet = true;
    }
    if (vet && techno->Veterancy.Is_Rookie()) techno->Veterancy.Set_Veteran(true);
}

// TechnoTypeExt::CameoIsElite's Ares parts for the player: true if the type will start veteran.
bool spy_cameo_elite(TechnoTypeClass const *type)
{
    if (!PlayerPtr || !type) return false;
    Stolen const *h = houses.find(PlayerPtr);
    switch (type->Fetch_RTTI()) {
    case RTTI_UNITTYPE: return h && h->naval && type->IsTrainable && type->Naval;
    case RTTI_AIRCRAFTTYPE: return h && h->aircraft && type->IsTrainable;
    case RTTI_BUILDINGTYPE:
        if (type->UndeploysInto) return h && h->naval && type->IsTrainable && type->Naval;
        if (h && h->building && type->IsTrainable) return true;
        if (CountryVet const *c = PlayerPtr->Class ? countries.find(PlayerPtr->Class) : NULL)
            for (int i = 0; i < c->count; ++i) if (c->types[i] == type) return true;
        return false;
    default: return false;
    }
}

// HouseTypeClass::Read_INI: VeteranBuildings= (Antares HouseTypeExt).
void spy_read_country(HouseTypeClass const &country, CCINIClass &ini)
{
    degrade_read_country(country, ini);
    char const *section = ((AbstractTypeClass const &)country).Name();
    char text[512];
    if (!ini.Get_String(section, "VeteranBuildings", "", text, sizeof text)) return;
    CountryVet &c = *countries.find_or_make(&country);
    c.count = 0;
    for (char *cur = strtok(text, ", \t"); cur && c.count < 64; cur = strtok(NULL, ", \t"))
        if (BuildingTypeClass const *b = BuildingTypeClass::Find_Or_Make(cur)) c.types[c.count++] = b;
}

void spy_country_removed(HouseTypeClass const *country) { countries.remove(country); degrade_country_removed(country); }
}  // namespace ares
