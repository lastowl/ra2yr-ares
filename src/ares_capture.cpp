// SPDX-License-Identifier: BSD-4-Clause
// Ares's taking and moving of units in the native Yuri's Revenge (ares/README.md), part one: the type keys
// and the smaller features. Ported from Antares (vendor/antares/src/Ext/TechnoType/Body.cpp,
// Ext/BuildingType/Body.cpp, Ext/House/Body.cpp ReverseEngineer/ApplyAcademy, Ext/House/Hooks.Academy.cpp,
// Ext/Building/Body.cpp ReverseEngineer/KickOutClones, Ext/Techno/Hooks.cpp (grinders, passengers),
// Ext/Techno/Hooks.Pips.cpp, Ext/Techno/Hooks.Veterancy.cpp, Ext/Infantry/Body.cpp
// GetEngineerEnterEnemyBuildingAction, Misc/Locomotors.cpp TeleportLocomotionClass_MakeRoom),
// Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] CanBeReversed= (yes) / ReversedAs=: a victim that enters a ReverseEngineersVictims=yes
//     building (Mental Omega: NAPRIS, the Field Bureau) unlocks its type (or ReversedAs) for the building's
//     owner: HouseClass::Can_Build lets it through as the secret lab's boons are (factory and build limit
//     still count). SpyEffect.UndoReverseEngineer drops the list (ares_spy.cpp calls reverse_undo).
//   [TechnoType] Passengers.Allowed= / Passengers.Disallowed= (who may board), Passengers.BySize= (yes;
//     no: every passenger takes one slot, SizeLimit still holds), NoManualEnter= / NoManualUnload= (the
//     player cannot order units in / out), PassengerTurret= (turret = passenger count),
//     Experience.PromotePassengers= (an open-topped transport's passengers, or an IFV's gunner, gain the
//     experience once the transport cannot).
//   [TechnoType] Chronoshift.Crushable=no: a Chronosphere'd unit landing on it is destroyed instead.
//   [TechnoType] Cloneable=no: cloning vats do not copy it.
//   [BuildingType] Academy.Types / Academy.Ignore / Academy.InfantryVeterancy / VehicleVeterancy /
//     AircraftVeterancy / BuildingVeterancy: a placed academy gives the owner's new units that much
//     veterancy (1 veteran, 2 elite), at most [General] VeteranCap.
//   [General] EngineerAlwaysCaptureTech= / EngineerDamage=: Ares's multi-engineer rules.
// Each house's reverse-engineered list is kept in a saved game (reverse_save/reverse_load, ares_save.cpp).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "cargo.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "session.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "vox.h"
#include "ext_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
// A list of type names (Ares's ValueableVector<TechnoTypeClass*>), matched by name when used.
struct Names {
    char (*name)[32] = nullptr;
    int count = 0;
    ~Names() { free(name); }
    void read(char const *text)
    {
        free(name);
        name = nullptr;
        count = 0;
        char buffer[1024];
        strncpy(buffer, text, sizeof buffer - 1);
        buffer[sizeof buffer - 1] = 0;
        int n = 1;
        for (char *p = buffer; *p; ++p) n += *p == ',';
        name = (char (*)[32])calloc(n, 32);
        for (char *t = strtok(buffer, ","); t; t = strtok(NULL, ",")) {
            while (*t == ' ' || *t == '\t') ++t;
            size_t l = strlen(t);
            while (l && (t[l - 1] == ' ' || t[l - 1] == '\t')) t[--l] = 0;
            if (!l || !strcasecmp(t, "none")) continue;
            strncpy(name[count], t, 31);
            ++count;
        }
    }
    bool has(AbstractTypeClass const *type) const
    {
        if (!type) return false;
        for (int i = 0; i < count; ++i)
            if (!strcasecmp(name[i], type->Name())) return true;
        return false;
    }
};

struct TypeExt {
    bool can_be_reversed = true;
    char reversed_as[32] = {0};
    Names allowed, disallowed;
    bool by_size = true;
    bool no_manual_enter = false, no_manual_unload = false;
    bool passenger_turret = false;
    bool promote_passengers = false;
    bool crushable = true;
    bool cloneable = true;
    // hijacking (ares_abduct.cpp)
    bool can_drive = false;
    int enter_sound = -1;
    int kill_pilots = 0;
    bool break_mind_control = true;
    bool one_time = false;
};
struct BuildingExt {
    bool reverses = false;
    Names academy_types, academy_ignore;
    double academy[4] = {0, 0, 0, 0};  // infantry, vehicle, aircraft, building
    bool academy_any() const { return academy[0] > 0 || academy[1] > 0 || academy[2] > 0 || academy[3] > 0; }
};
ExtMap<AbstractTypeClass, TypeExt> types;
ExtMap<AbstractTypeClass, BuildingExt> buildings;

// A house's reverse-engineered types (Antares HouseExt::ReverseEngineered).
struct Reversed {
    TechnoTypeClass const **list = nullptr;
    int count = 0, size = 0;
    ~Reversed() { free(list); }
    bool has(TechnoTypeClass const *t) const
    {
        for (int i = 0; i < count; ++i) if (list[i] == t) return true;
        return false;
    }
    void add(TechnoTypeClass const *t)
    {
        if (count == size) {
            size = size ? size * 2 : 8;
            list = (TechnoTypeClass const **)realloc(list, size * sizeof *list);
        }
        list[count++] = t;
    }
};
ExtMap<HouseClass, Reversed> reversed;

bool always_capture_tech = true;
double engineer_damage_part = 0.0;
int logged = 0;

bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 40; }
void say(char const *format, char const *a, char const *b = "", char const *c = "")
{
    if (!log_on()) return;
    ++logged;
    fprintf(stderr, "ares: ");
    fprintf(stderr, format, a, b, c);
    fputc('\n', stderr);
}

bool present(CCINIClass &ini, char const *section, char const *key, char *text, int size)
{
    return ini.Get_String(section, key, "", text, size) && text[0];
}

// Ares's double parser: "50%" is 0.5.
bool read_double(CCINIClass &ini, char const *section, char const *key, double &value)
{
    char text[64];
    if (!present(ini, section, key, text, sizeof text)) return false;
    double v = atof(text);
    if (strchr(text, '%')) v /= 100.0;
    value = v;
    return true;
}

TechnoTypeClass const *techno_type_named(char const *name)
{
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < UnitTypes.Count(); ++i)
        if (UnitTypes[i] && !strcasecmp(UnitTypes[i]->Name(), name)) return UnitTypes[i];
    for (int i = 0; i < InfantryTypes.Count(); ++i)
        if (InfantryTypes[i] && !strcasecmp(InfantryTypes[i]->Name(), name)) return InfantryTypes[i];
    for (int i = 0; i < AircraftTypes.Count(); ++i)
        if (AircraftTypes[i] && !strcasecmp(AircraftTypes[i]->Name(), name)) return AircraftTypes[i];
    for (int i = 0; i < BuildingTypes.Count(); ++i)
        if (BuildingTypes[i] && !strcasecmp(BuildingTypes[i]->Name(), name)) return BuildingTypes[i];
    return NULL;
}

TypeExt const *ext(TechnoTypeClass const *type) { return type ? types.find(type) : NULL; }
TypeExt const &ext_or_default(TechnoTypeClass const *type)
{
    static TypeExt const defaults;
    TypeExt const *e = ext(type);
    return e ? *e : defaults;
}
}  // namespace

// ---- reading -------------------------------------------------------------------------------------------

void capture_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[1024];
    bool any = false;
    static char const *const keys[] = {"CanBeReversed", "ReversedAs", "Passengers.Allowed", "Passengers.Disallowed",
        "Passengers.BySize", "NoManualEnter", "NoManualUnload", "PassengerTurret", "Experience.PromotePassengers",
        "Chronoshift.Crushable", "Cloneable", "CanDrive", "VehicleThief.EnterSound", "VehicleThief.KillPilots",
        "VehicleThief.BreakMindControl", "VehicleThief.OneTime"};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0] && !any; ++i)
        any = present(ini, section, keys[i], text, sizeof text);
    if (any) {
        TypeExt &e = *types.find_or_make(&type);
        e.can_be_reversed = ini.Get_Bool(section, "CanBeReversed", e.can_be_reversed);
        if (present(ini, section, "ReversedAs", text, sizeof text)) {
            if (!strcasecmp(text, "none")) e.reversed_as[0] = 0;
            else { strncpy(e.reversed_as, text, 31); e.reversed_as[31] = 0; }
        }
        if (present(ini, section, "Passengers.Allowed", text, sizeof text)) e.allowed.read(text);
        if (present(ini, section, "Passengers.Disallowed", text, sizeof text)) e.disallowed.read(text);
        e.by_size = ini.Get_Bool(section, "Passengers.BySize", e.by_size);
        e.no_manual_enter = ini.Get_Bool(section, "NoManualEnter", e.no_manual_enter);
        e.no_manual_unload = ini.Get_Bool(section, "NoManualUnload", e.no_manual_unload);
        e.passenger_turret = ini.Get_Bool(section, "PassengerTurret", e.passenger_turret);
        e.promote_passengers = ini.Get_Bool(section, "Experience.PromotePassengers", e.promote_passengers);
        e.crushable = ini.Get_Bool(section, "Chronoshift.Crushable", e.crushable);
        e.cloneable = ini.Get_Bool(section, "Cloneable", e.cloneable);
        e.can_drive = ini.Get_Bool(section, "CanDrive", e.can_drive);
        if (present(ini, section, "VehicleThief.EnterSound", text, sizeof text))
            e.enter_sound = strcasecmp(text, "none") ? VocClass::FindIndex(text) : -1;
        e.kill_pilots = ini.Get_Int(section, "VehicleThief.KillPilots", e.kill_pilots);
        e.break_mind_control = ini.Get_Bool(section, "VehicleThief.BreakMindControl", e.break_mind_control);
        e.one_time = ini.Get_Bool(section, "VehicleThief.OneTime", e.one_time);
    }

    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    static char const *const bkeys[] = {"ReverseEngineersVictims", "Academy.Types", "Academy.Ignore",
        "Academy.InfantryVeterancy", "Academy.VehicleVeterancy", "Academy.AircraftVeterancy", "Academy.BuildingVeterancy"};
    any = false;
    for (unsigned i = 0; i < sizeof bkeys / sizeof bkeys[0] && !any; ++i)
        any = present(ini, section, bkeys[i], text, sizeof text);
    if (!any) return;
    BuildingExt &b = *buildings.find_or_make(&type);
    b.reverses = ini.Get_Bool(section, "ReverseEngineersVictims", b.reverses);
    if (present(ini, section, "Academy.Types", text, sizeof text)) b.academy_types.read(text);
    if (present(ini, section, "Academy.Ignore", text, sizeof text)) b.academy_ignore.read(text);
    read_double(ini, section, "Academy.InfantryVeterancy", b.academy[0]);
    read_double(ini, section, "Academy.VehicleVeterancy", b.academy[1]);
    read_double(ini, section, "Academy.AircraftVeterancy", b.academy[2]);
    read_double(ini, section, "Academy.BuildingVeterancy", b.academy[3]);
    if (b.academy_any()) say("academy [%s]", section);
}

void capture_type_removed(AbstractTypeClass const *type)
{
    types.remove(type);
    buildings.remove(type);
}

void capture_read_rules(CCINIClass &ini)
{
    // RulesClass::Objects runs for the rules and again for a map: a key the map leaves out keeps its value
    always_capture_tech = ini.Get_Bool("General", "EngineerAlwaysCaptureTech", always_capture_tech);
    read_double(ini, "General", "EngineerDamage", engineer_damage_part);
}

void capture_after_load()
{
    reversed.clear();
    always_capture_tech = true;
    engineer_damage_part = 0.0;
    if (RuleINI) capture_read_rules(*RuleINI);
}

// ---- reverse engineering -------------------------------------------------------------------------------

// HouseClass::Can_Build: the house reverse-engineered the type.
bool reverse_engineered(HouseClass const *house, TechnoTypeClass const *type)
{
    Reversed const *r = house ? reversed.find(house) : NULL;
    return r && r->has(type);
}

// InfantryClass/UnitClass::Per_Cell_Process, a victim eaten by a grinder (Antares 0x5198AD, 0x73A1BC).
void reverse_grinded(BuildingClass *grinder, TechnoClass *victim)
{
    if (!grinder || !victim || !grinder->House) return;
    BuildingExt const *b = buildings.find(grinder->Class);
    if (!b || !b->reverses) return;
    TechnoTypeClass const *type = victim->Techno_Type_Class();
    TypeExt const &e = ext_or_default(type);
    if (!type || !e.can_be_reversed) return;
    if (e.reversed_as[0]) {
        TechnoTypeClass const *as = techno_type_named(e.reversed_as);
        if (as) type = as;
    }
    Reversed &r = *reversed.find_or_make(grinder->House);
    if (r.has(type)) return;
    r.add(type);
    grinder->House->IsRecalcNeeded = true;
    if (victim->House == PlayerPtr) {
        bool infantry = victim->Fetch_RTTI() == RTTI_INFANTRY;
        VoxClass::Play(infantry ? "EVA_ReverseEngineeredInfantry" : "EVA_ReverseEngineeredVehicle");
        VoxClass::Play("EVA_NewTechnologyAcquired");
    }
    say("%s reverse engineered %s in %s", ((AbstractTypeClass const *)grinder->House->Class)->Name(), type->Name(),
        grinder->Class->Name());
}

// SpyEffect.UndoReverseEngineer (ares_spy.cpp).
void reverse_undo(HouseClass *house)
{
    Reversed *r = house ? reversed.find(house) : NULL;
    if (r) r->count = 0;
}

void reverse_house_removed(HouseClass const *house) { reversed.remove(house); }

// The saved game's reverse-engineered types (ares_save.cpp; Antares HouseExt ReverseEngineered).
int reverse_save(SaveOut &out)
{
    int entries = 0;
    reversed.each([&](HouseClass const *, Reversed *) { ++entries; });
    out.i32(entries);
    reversed.each([&](HouseClass const *house, Reversed *r) {
        out.house(house);
        out.i32(r->count);
        for (int i = 0; i < r->count; ++i) out.type(ST_TECHNO, r->list[i]);
    });
    return entries;
}

int reverse_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        HouseClass *house = in.house();
        int count = in.i32();
        Reversed *r = house ? reversed.find_or_make(house) : NULL;
        for (int k = 0; k < count && in.ok; ++k) {
            TechnoTypeClass const *type = (TechnoTypeClass const *)in.type(ST_TECHNO);
            if (r && type && !r->has(type)) r->add(type);
        }
        if (!house || !in.ok) continue;
        house->IsRecalcNeeded = true;
        ++restored;
    }
    return restored;
}

// ---- passengers ----------------------------------------------------------------------------------------

bool passenger_allowed(TechnoTypeClass const *transport, TechnoTypeClass const *passenger)
{
    TypeExt const *e = ext(transport);
    if (!e) return true;
    bool allowed = (e->allowed.count == 0 || e->allowed.has(passenger)) && !e->disallowed.has(passenger);
    if (!allowed) say("%s may not board %s", passenger ? passenger->Name() : "?", transport->Name());
    return allowed;
}
bool passengers_by_size(TechnoTypeClass const *type) { return ext_or_default(type).by_size; }
bool no_manual_enter(TechnoTypeClass const *type) { return ext_or_default(type).no_manual_enter; }
bool no_manual_unload(TechnoTypeClass const *type) { return ext_or_default(type).no_manual_unload; }

// TechnoClass::AI, after the type conversions (Antares TechnoClass_Update, #1208).
void passenger_turret(TechnoClass *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    TypeExt const *e = ext(type);
    if (!e || !e->passenger_turret) return;
    int n = techno->Cargo.How_Many();
    if (n > 17) n = 17;
    if (n > type->TurretCount - 1) n = type->TurretCount - 1;
    if (n < 0) n = 0;
    techno->CurrentTurretNumber = n;
}

// TechnoClass::RegisterDestruction (Antares 0x702E9D, the passenger part only): the open-topped
// transport's passenger or the IFV's gunner gets the kill when Experience.PromotePassengers= says so.
// true: handled (the game's own veterancy code is skipped).
bool passenger_experience(TechnoClass *victim, TechnoClass *killer, int points)
{
    if (!killer) return false;
    TechnoTypeClass const *ktype = killer->Techno_Type_Class();
    TechnoClass *transport = killer->Transporter;
    TechnoClass *experience = NULL;
    if (killer->InOpenToppedTransport && transport) {
        TechnoTypeClass const *ttype = transport->Techno_Type_Class();
        TypeExt const &te = ext_or_default(ttype);
        if (!te.promote_passengers) return false;  // the game's rule (Ares's own, with its defaults)
        bool allied = transport->House->Is_Ally(killer);
        if ((!ttype->IsTrainable || te.promote_passengers) && (transport->Veterancy.Is_Elite() || !allied) && ktype->IsTrainable)
            experience = killer;
        else if (ttype->IsTrainable && allied)
            experience = transport;
    } else if (ktype->Gunner) {
        TypeExt const &ke = ext_or_default(ktype);
        if (!ke.promote_passengers) return false;
        FootClass *gunner = killer->Cargo.Is_Something_Attached() ? (FootClass *)killer->Cargo.Attached_Object() : NULL;
        if (ktype->IsTrainable && !killer->Veterancy.Is_Elite())
            experience = killer;
        else if (gunner && killer->Veterancy.Is_Elite() && gunner->Techno_Type_Class()->IsTrainable)
            experience = gunner;
    } else {
        return false;
    }
    if (experience && experience->House->Is_Ally(killer)) {
        int cost = experience->Techno_Type_Class()->Cost_Of(experience->House);
        if (cost > 0 && points > 0) experience->Veterancy.Made_A_Kill(cost, points);
        if (experience != killer && experience != transport)
            say("gunner %s of %s gets the kill of %s", experience->Techno_Type_Class()->Name(), ktype->Name(),
                victim ? victim->Techno_Type_Class()->Name() : "?");
        else if (experience == killer && transport)
            say("passenger %s of %s gets the kill of %s", ktype->Name(), transport->Techno_Type_Class()->Name(),
                victim ? victim->Techno_Type_Class()->Name() : "?");
    }
    return true;
}

// ---- Chronosphere, cloning -------------------------------------------------------------------------------

bool chrono_crushable(ObjectClass const *object)
{
    TechnoTypeClass const *type = object ? object->Techno_Type_Class() : NULL;
    bool crushable = ext_or_default(type).crushable;
    if (!crushable) say("%s cannot be crushed by a chronoshift", type->Name());
    return crushable;
}

bool cloneable(TechnoTypeClass const *type)
{
    bool yes = ext_or_default(type).cloneable;
    if (!yes) say("%s is not cloned", type->Name());
    return yes;
}

// ---- academies -----------------------------------------------------------------------------------------

// InfantryClass/UnitClass/AircraftClass/BuildingClass::Init (Antares Hooks.Academy.cpp): kind 0 infantry,
// 1 vehicle, 2 aircraft, 3 building. Ares keeps a list of each house's placed academies; here the house's
// placed buildings are looked through, which is the same set.
void academy_apply(TechnoClass *techno, int kind)
{
    if (ScenarioInit || !techno || !techno->House || buildings.size() == 0) return;
    if (kind == 1 && techno->Fetch_RTTI() == RTTI_UNIT) {
        TechnoTypeClass const *t = techno->Techno_Type_Class();
        if (t->ConsideredAircraft) kind = 2;
        else if (t->Organic) kind = 0;
    }
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    double bonus = 0.0;
    BuildingClass const *from = NULL;
    for (int i = 0; i < Buildings.Count(); ++i) {
        BuildingClass const *b = Buildings[i];
        if (!b || b->House != techno->House || b->IsInLimbo || !b->IsActive) continue;
        BuildingExt const *e = buildings.find(b->Class);
        if (!e || !e->academy_any()) continue;
        if ((e->academy_types.count == 0 || e->academy_types.has(type)) && !e->academy_ignore.has(type)) {
            if (e->academy[kind] > bonus) { bonus = e->academy[kind]; from = b; }
        }
    }
    if (!type->IsTrainable || bonus <= techno->Veterancy.Experience) return;
    techno->Veterancy.Experience = (float)(bonus < Rule->VeteranCap ? bonus : Rule->VeteranCap);
    say("academy %s trains %s", from->Class->Name(), type->Name());
}

// ---- engineers -----------------------------------------------------------------------------------------

namespace {
// Antares InfantryExt::GetEngineerEnterEnemyBuildingAction: 0 capture, 1 damage, 2 no entry.
int engineer_choice(BuildingClass const *building)
{
    bool allow = Session.Type != GAME_SKIRMISH || Session.Options.CrapEngineers;
    if (Session.Type == GAME_NORMAL) allow = false;
    if (!allow) return 0;
    bool tech = building->InitialOwner != NULL && building->InitialOwner->Class->IsMultiplayPassive;
    if (tech && always_capture_tech) return 0;
    if (building->Get_Health_Ratio() > Rule->EngineerCaptureLevel) return engineer_damage_part > 0.0 ? 1 : 2;
    return 0;
}
}  // namespace

// InfantryClass::What_Action, an engineer over an enemy building it could capture: the action to show
// (ACTION_DAMAGE, ACTION_NO_ENTER), or 0 for the game's capture.
int engineer_action(BuildingClass const *building)
{
    switch (engineer_choice(building)) {
    case 1: return ACTION_DAMAGE;
    case 2: return ACTION_NO_ENTER;
    }
    return 0;
}

// InfantryClass::Per_Cell_Process, an engineer in an enemy building (Antares 0x519D9C): true if it damaged
// the building (the engineer is used up), false to capture.
bool engineer_damage(InfantryClass *engineer, BuildingClass *building)
{
    if (engineer_choice(building) != 1) return false;
    int damage = (int)ceil(building->Class->MaxStrength * engineer_damage_part);
    building->Take_Damage(damage, 0, Rule->C4Warhead, engineer, true, false, NULL);
    say("engineer damages %s", building->Class->Name());
    return true;
}

// ---- for ares_abduct.cpp -------------------------------------------------------------------------------

bool can_drive(TechnoTypeClass const *type) { return ext_or_default(type).can_drive; }
int hijacker_enter_sound(TechnoTypeClass const *type) { return ext_or_default(type).enter_sound; }
int hijacker_kill_pilots(TechnoTypeClass const *type) { return ext_or_default(type).kill_pilots; }
bool hijacker_breaks_mind_control(TechnoTypeClass const *type) { return ext_or_default(type).break_mind_control; }
bool hijacker_one_time(TechnoTypeClass const *type) { return ext_or_default(type).one_time; }
}  // namespace ares
