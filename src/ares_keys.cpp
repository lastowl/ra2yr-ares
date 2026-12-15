// SPDX-License-Identifier: BSD-4-Clause
// More Ares keys Mental Omega sets, in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/WarheadType/Body.cpp, Hooks.cpp 0x702669, Hooks.Damage.cpp 0x5F547E and the
// damage aftermath's Flash.Duration; Ext/Rules/Body.cpp [GlobalControls]; Ext/House/Body.cpp
// HouseExt::CheckBuildability's AllowBypassBuildLimit; Ext/House/Hooks.BasePlan.cpp 0x5D7048, 0x5D6F61;
// Ext/HouseType/Body.cpp; Ext/BuildingType/Body.cpp, Hooks.cpp 0x445F80, 0x4440B0, 0x4444B3, 0x455DA0;
// Ext/Building/Body.cpp UpdateSecretLab, KickOutClones; Ext/TechnoType/Body.cpp SecretLab.*Houses,
// Hooks.cpp 0x4445F6, 0x44441A; Misc/Invalidators.cpp), Copyright (c) 2008+, All Ares Contributors.
//   [Warhead] DeathWeapon.Suppress=<types>, DeathWeapon.SuppressVehicles=, DeathWeapon.SuppressInfantry=:
//     a techno this warhead kills does not fire its death weapon (Mental Omega: 400+ campaign map rules).
//     Flash.Duration=<frames>: what it hits flashes that long (only ever lengthened); a repairing (negative
//     damage) hit flashes that long instead of the game's 7 frames.
//   [GlobalControls] AllowBypassBuildLimit=<bool>,<bool>,<bool>: a computer player of that difficulty ignores
//     BuildLimit= (Mental Omega's "Mental AI" game option: yes,yes,yes).
//   [Country] StartInMultiplayer.WithConst=yes: with bases on, the house starts with the first construction
//     yard of [General] BuildConst= it may own instead of its base unit (the "ConYard Start" game option).
//   [BuildingType] SecretLab.PossibleBoons=<types> (else [General] SecretInfantry/Units/Buildings=),
//     SecretLab.GenerateOnCapture=yes: the lab rolls its boon as it opens for a (not neutral) owner, and again
//     on each capture with GenerateOnCapture; only types the owner cannot build already (Antares
//     RequirementsMet: Forbidden or Incomplete) that [TechnoType] SecretLab.RequiredHouses= (all) lists and
//     SecretLab.ForbiddenHouses= does not.
//   [BuildingType] CloningFacility=yes (not with Factory=): each vehicle a war factory of its owner (of the
//     same Naval=) turns out is cloned out of it too (Cloneable=no types are not).
// Not ported: SW observers' TimerVisibility, ClonedAs=/ClonedAt=, RequirementsMet's Ares-only parts
// (PrerequisiteTheaters, negative prerequisites, stolen tech, reverse engineering) in the boon choice,
// NukeFlash.Duration.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "building.h"
#include "builtype.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "scenario.h"
#include "session.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "ext_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

int __fastcall FUN_00688ED0(ObjectClass * object, Cell const & cell, int flag);   // place near a cell

namespace ares {
namespace {
enum { KEY_NAME_MAX = 32, KEY_LIST_MAX = 48 };

struct NameList {
    int count = 0;
    bool set = false;
    char names[KEY_LIST_MAX][KEY_NAME_MAX];
    void read(char *text)
    {
        count = 0;
        set = true;
        for (char *name = strtok(text, ", \t"); name && count < KEY_LIST_MAX; name = strtok(NULL, ", \t")) {
            if (!*name || !strcasecmp(name, "none") || !strcasecmp(name, "<none>")) continue;
            snprintf(names[count++], KEY_NAME_MAX, "%s", name);
        }
    }
    bool has(char const *name) const
    {
        for (int i = 0; i < count; ++i)
            if (!strcasecmp(names[i], name)) return true;
        return false;
    }
};

struct WarheadKeys {
    NameList suppress;
    bool suppress_vehicles = false, suppress_infantry = false;
    int flash = 0;
};
struct BuildingKeys {
    NameList boons;
    bool recalc_on_capture = false;
    signed char cloning = -1;
};
struct TechnoKeys {
    unsigned required = 0xFFFFFFFFu, forbidden = 0;
};
struct Placed { bool placed = false; };

ExtMap<WarheadTypeClass, WarheadKeys> warheads;
ExtMap<AbstractTypeClass, BuildingKeys> buildings;
ExtMap<AbstractTypeClass, TechnoKeys> technos;
ExtMap<BuildingClass, Placed> labs;
ExtMap<AbstractTypeClass, Placed> with_const;   // countries with StartInMultiplayer.WithConst=yes
bool bypass_build_limit_rule[3] = {false, false, false};

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }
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

char const *house_name(HouseClass const *house)
{
    return house && house->Class ? ((AbstractTypeClass const *)house->Class)->Name() : "none";
}

bool present(CCINIClass &ini, char const *section, char const *key, char *text, int size)
{
    return ini.Get_String(section, key, "", text, size) > 0 && text[0];
}

// INIClass::ReadHouseTypesList: country names as bits of their index.
unsigned read_houses(char *text)
{
    unsigned bits = 0;
    for (char *name = strtok(text, ", \t"); name; name = strtok(NULL, ", \t")) {
        int index = (int)HouseTypeClass::From_Name(name);
        if (index >= 0 && index < 32) bits |= 1u << index;
    }
    return bits;
}

TechnoTypeClass *find_techno(char const *name)
{
    for (int i = 0; i < TechnoTypes.Count(); ++i)
        if (TechnoTypes[i] && !strcasecmp(TechnoTypes[i]->Name(), name)) return TechnoTypes[i];
    return NULL;
}

// The house has a secret lab whose boon this is (HouseClass::HasFromSecretLab).
bool has_from_secret_lab(HouseClass const *house, TechnoTypeClass const *type)
{
    for (int i = 0; i < house->SecretLabs.Count(); ++i) {
        BuildingClass const *lab = house->SecretLabs[i];
        if (lab && lab->SecretProduction == type) return true;
    }
    return false;
}

// Antares HouseExt::RequirementsMet, the parts this port has: whether the house cannot build the type now
// (Forbidden or Incomplete), which makes it a boon a secret lab may offer.
bool boon_wanted(HouseClass const *house, TechnoTypeClass const *type)
{
    if (type->Fetch_RTTI() != RTTI_BUILDINGTYPE && !type->Who_Can_Build_Me(true, false, false, (HouseClass *)house))
        return true;   // no factory for it: Incomplete
    if (has_from_secret_lab(house, type)) return false;   // Overridden
    if (house->Is_Human_Player() && type->Level == -1) return true;
    int bit = house->Class ? (int)house->Class->House : -1;
    if (bit >= 0 && bit < 32) {
        if (!(type->RequiredHouses & (1u << bit)) || (type->ForbiddenHouses & (1u << bit))) return true;
    }
    return house->Control.TechLevel < type->Level;
}
}  // namespace

// ---- reading ----

void keys_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *section = warhead.Name();
    char text[1024];
    bool any = false;
    WarheadKeys k = warheads.find(&warhead) ? *warheads.find(&warhead) : WarheadKeys();
    if (present(ini, section, "DeathWeapon.Suppress", text, sizeof text)) { k.suppress.read(text); any = true; }
    if (present(ini, section, "DeathWeapon.SuppressVehicles", text, sizeof text)) {
        k.suppress_vehicles = ini.Get_Bool(section, "DeathWeapon.SuppressVehicles", false); any = true;
    }
    if (present(ini, section, "DeathWeapon.SuppressInfantry", text, sizeof text)) {
        k.suppress_infantry = ini.Get_Bool(section, "DeathWeapon.SuppressInfantry", false); any = true;
    }
    if (present(ini, section, "Flash.Duration", text, sizeof text)) { k.flash = ini.Get_Int(section, "Flash.Duration", 0); any = true; }
    if (any) *warheads.find_or_make(&warhead) = k;
}

void keys_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

void keys_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    small_read_type(type, ini);
    char text[1024];
    if (present(ini, section, "SecretLab.RequiredHouses", text, sizeof text))
        technos.find_or_make(&type)->required = read_houses(text);
    if (present(ini, section, "SecretLab.ForbiddenHouses", text, sizeof text))
        technos.find_or_make(&type)->forbidden = read_houses(text);
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    if (present(ini, section, "SecretLab.PossibleBoons", text, sizeof text)) buildings.find_or_make(&type)->boons.read(text);
    if (present(ini, section, "SecretLab.GenerateOnCapture", text, sizeof text))
        buildings.find_or_make(&type)->recalc_on_capture = ini.Get_Bool(section, "SecretLab.GenerateOnCapture", false);
    if (present(ini, section, "CloningFacility", text, sizeof text))
        buildings.find_or_make(&type)->cloning = ini.Get_Bool(section, "CloningFacility", false) ? 1 : 0;
}

void keys_type_removed(AbstractTypeClass const *type)
{
    buildings.remove(type);
    technos.remove(type);
    with_const.remove(type);
    small_type_removed(type);
}

// HouseTypeClass::Read_INI (Antares HouseTypeExt::ExtData::LoadFromINIFile): the rules', then a map's.
void keys_read_country(HouseTypeClass const &country, CCINIClass &ini)
{
    small_read_country(country, ini);
    char text[16];
    char const *section = ((AbstractTypeClass const &)country).Name();
    if (present(ini, section, "StartInMultiplayer.WithConst", text, sizeof text))
        with_const.find_or_make((AbstractTypeClass const *)&country)->placed = ini.Get_Bool(section, "StartInMultiplayer.WithConst", false);
}

// RulesClass's read: [GlobalControls] (Antares RulesExt::ExtData::LoadFromINIFile).
void keys_read_rules(CCINIClass &ini)
{
    small_read_rules(ini);
    char text[64];
    if (!present(ini, "GlobalControls", "AllowBypassBuildLimit", text, sizeof text)) return;
    int read = 0;
    bool values[3] = {false, false, false};
    for (char *v = strtok(text, ", \t"); v && read < 3; v = strtok(NULL, ", \t"))
        values[read++] = *v == '1' || *v == 'y' || *v == 'Y' || *v == 't' || *v == 'T';
    // remapped so that the house's AI difficulty is the index
    for (int i = 0; i < read; ++i) bypass_build_limit_rule[2 - i] = values[i];
    static int told = 0;
    say(told, 3, "[GlobalControls] AllowBypassBuildLimit=%d,%d,%d (by AI difficulty)", bypass_build_limit_rule[0],
        bypass_build_limit_rule[1], bypass_build_limit_rule[2]);
}

// ---- DeathWeapon.Suppress (Antares TechnoClass_ReceiveDamage_SuppressDeathWeapon 0x702669) ----

bool death_weapon_suppressed(TechnoClass const *techno, WarheadTypeClass const *warhead)
{
    WarheadKeys const *k = warhead ? warheads.find(warhead) : NULL;
    if (!k || !techno) return false;
    RTTIType rtti = techno->Fetch_RTTI();
    bool suppressed = (rtti == RTTI_UNIT && k->suppress_vehicles) || (rtti == RTTI_INFANTRY && k->suppress_infantry)
        || k->suppress.has(techno->Techno_Type_Class()->Name());
    static int told = 0;
    if (suppressed) say(told, 5, "DeathWeapon.Suppress: %s killed by %s fires no death weapon", techno->Techno_Type_Class()->Name(), warhead->Name());
    return suppressed;
}

// ---- Flash.Duration ----

// TechnoClass::Take_Damage's aftermath, with the warhead's other effects.
void warhead_flash(TechnoClass *techno, WarheadTypeClass const *warhead)
{
    WarheadKeys const *k = warhead ? warheads.find(warhead) : NULL;
    if (!k || k->flash <= 0 || !techno) return;
    if (k->flash > (int)techno->Flashing.FlashCount) {
        techno->Clicked_As_Target(k->flash);
        static int told = 0;
        say(told, 4, "Flash.Duration: %s flashes %d frames (%s)", techno->Techno_Type_Class()->Name(), k->flash, warhead->Name());
    }
}

// ObjectClass::Take_Damage's repair (Antares ObjectClass_ReceiveDamage_RepairFlash 0x5F547E).
int warhead_repair_flash(WarheadTypeClass const *warhead)
{
    WarheadKeys const *k = warhead ? warheads.find(warhead) : NULL;
    return k && k->flash > 0 ? k->flash : 7;
}

// ---- AllowBypassBuildLimit (Antares HouseExt::CheckBuildability, before CheckBuildLimit) ----

bool bypass_build_limit(HouseClass const *house)
{
    if (!house || house->Is_Human_Player()) return false;
    int difficulty = (int)house->Difficulty;
    if (difficulty < 0 || difficulty > 2 || !bypass_build_limit_rule[difficulty]) return false;
    static int told = 0;
    say(told, 3, "AllowBypassBuildLimit: %s (AI difficulty %d) ignores BuildLimit", house_name(house), difficulty);
    return true;
}

// ---- StartInMultiplayer.WithConst (Antares MPGameMode_SpawnBaseUnit_BuildConst 0x5D7048 and
// MPGameModeClass_CreateStartingUnits_BaseCenter 0x5D6F61) ----

// MultiplayerGameMode::SpawnBaseUnits once bases are on: -1 when the country does not start with its
// construction yard (the game places its base unit), else whether the yard was placed.
int spawn_base_conyard(HouseClass *house)
{
    if (!house || !house->Class) return -1;
    char const *section = ((AbstractTypeClass const *)house->Class)->Name();
    Placed const *on = with_const.find((AbstractTypeClass const *)house->Class);
    if (!on || !on->placed) return -1;
    Cell saved = house->BaseSpawnCell;
    BuildingTypeClass const *type = house->Get_First_Ownable(Rule->BuildConst);
    if (!type) {
        fprintf(stderr, "ares: house of country [%s] cannot build anything from [General]BuildConst=\n", section);
        return 0;
    }
    BuildingClass *yard = (BuildingClass *)type->Create_One_Of(house);
    if (!yard) return 0;
    yard->Set_Mission(MISSION_GUARD);
    // larger buildings are centred on the spawn cell
    if (type->Width() > 2 || type->Height(false) > 2) {
        --house->BaseSpawnCell.X;
        --house->BaseSpawnCell.Y;
    }
    if (!house->Is_Human_Player()) {
        house->Begin_Construction();
        Cell center = house->Get_Base_Center();
        house->Base.PlacementCenter = center;
        if (house->Base.Nodes.Count() > 0) house->Base.Nodes[0].CellID = center;
        house->IsStarted = true;
        house->IsAITriggersOn = true;
        house->IsBaseBuilding = true;
    }
    if (!yard->Unlimbo(house->FUN_0050DF30()) && !FUN_00688ED0(yard, house->Get_Base_Center(), 1)) {
        delete yard;
        return 0;
    }
    // let the pre-placed yards finish their buildup
    for (int i = 0; i < house->ConYards.Count(); ++i) {
        BuildingClass *conyard = house->ConYards[i];
        if (!conyard) continue;
        conyard->QueueMission(MISSION_CONSTRUCTION, true);
        ++ScenarioInit;
        conyard->Enter_Idle_Mode(false, true);
        --ScenarioInit;
    }
    if (house->BaseSpawnCell.X == 0 && house->BaseSpawnCell.Y == 0) house->BaseSpawnCell = saved;
    static int told = 0;
    say(told, 8, "StartInMultiplayer.WithConst: %s starts with %s", section, type->Name());
    return 1;
}

// ---- secret labs (Antares BuildingClass_Place 0x445F80, BuildingExt::ExtData::UpdateSecretLab) ----

void secret_lab_update(BuildingClass *lab)
{
    if (!lab || !lab->Class || !lab->Class->SecretLab) return;
    HouseClass *owner = lab->House;
    if (!owner || !owner->Class || owner->Class->IsMultiplayPassive) return;
    BuildingTypeClass const *type = lab->Class;
    if (type->SecretInfantry || type->SecretUnit || type->SecretBuilding) return;   // a fixed boon
    BuildingKeys const *k = buildings.find(type);
    Placed *placed = labs.find(lab);
    if (placed && placed->placed && !(k && k->recalc_on_capture)) return;
    int bit = (int)owner->Class->House;
    unsigned owner_bit = bit >= 0 && bit < 32 ? 1u << bit : 0;
    DynamicVectorClass<TechnoTypeClass *> options;
    auto consider = [&](TechnoTypeClass *option) {
        if (!option) return;
        TechnoKeys const *t = technos.find(option);
        unsigned required = t ? t->required : 0xFFFFFFFFu, forbidden = t ? t->forbidden : 0;
        if ((required & owner_bit) && !(forbidden & owner_bit) && boon_wanted(owner, option)) options.Add(option);
    };
    if (k && k->boons.set) {
        for (int i = 0; i < k->boons.count; ++i) consider(find_techno(k->boons.names[i]));
    } else {
        for (int i = 0; i < Rule->SecretInfantry.Count(); ++i) consider((TechnoTypeClass *)Rule->SecretInfantry[i]);
        for (int i = 0; i < Rule->SecretUnits.Count(); ++i) consider((TechnoTypeClass *)Rule->SecretUnits[i]);
        for (int i = 0; i < Rule->SecretBuildings.Count(); ++i) consider((TechnoTypeClass *)Rule->SecretBuildings[i]);
    }
    static int told = 0;
    if (options.Count() > 0) {
        TechnoTypeClass *result = options[Scen->RandomNumber(0, options.Count() - 1)];
        lab->SecretProduction = result;
        labs.find_or_make(lab)->placed = true;
        say(told, 6, "SecretLab: %s rolled %s for %s (%d options)", type->Name(), result->Name(), house_name(owner), options.Count());
    } else {
        say(told, 6, "SecretLab: %s has no boons for country %s", type->Name(), house_name(owner));
    }
}

// ---- CloningFacility (Antares 0x4440B0, 0x4444B3, 0x455DA0, KickOutClones from 0x4445F6/0x44441A) ----

bool cloning_facility(BuildingTypeClass const *type)
{
    BuildingKeys const *k = type ? buildings.find(type) : NULL;
    if (!k || k->cloning <= 0) return false;
    if (type->ToBuild != RTTI_NONE) {   // Misc/Invalidators.cpp: not with Factory=
        static int told = 0;
        say(told, 3, "[%s] cannot have both CloningFacility= and Factory= (CloningFacility ignored)", type->Name());
        return false;
    }
    return true;
}

// BuildingClass::Exit_Object, a war factory's vehicle just out: a clone of it from each of the owner's cloning
// facilities (of the factory's Naval=).
void kick_out_clones(BuildingClass *factory, TechnoClass *production)
{
    // the whole of Antares KickOutClones (ClonedAt=, ClonedAs=, the vats for infantry) is ares_rtechno.cpp's now
    rtechno_kick_out_clones(factory, production);
}

// ---- objects, saved games ----

void keys_techno_removed(TechnoClass const *techno)
{
    // from the destructor: no virtual call (the object's kind is gone); a pointer that is no lab is not found
    labs.remove((BuildingClass const *)techno);
}

void keys_clear() { labs.clear(); }

int keys_save(SaveOut &out)
{
    int count = 0;
    labs.each([&](BuildingClass const *lab, Placed *p) { if (p->placed && lab->IsActive) ++count; });
    out.i32(count);
    labs.each([&](BuildingClass const *lab, Placed *p) {
        if (p->placed && lab->IsActive) out.techno(lab);
    });
    return count;
}

int keys_load(SaveIn &in)
{
    int count = in.i32(), restored = 0;
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        if (!techno || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        labs.find_or_make((BuildingClass *)techno)->placed = true;
        ++restored;
    }
    return restored;
}
}  // namespace ares
