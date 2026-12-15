// SPDX-License-Identifier: BSD-4-Clause
// Ares's techno art and techno-level keys in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src: Ext/TechnoType/Body.cpp and Hooks.cpp TechnoTypeClass_LoadFromINI_EarlyReader 0x715320;
// Ext/TechnoType/Hooks.Art.cpp ObjectTypeClass_LoadFromINI 0x5F9634, ObjectTypeClass_Load2DArt 0x5F9070;
// Ext/Techno/Hooks.Art.cpp UnitClass_DrawVXL_WaterType 0x73B4A0, UnitClass_DrawSHP_WaterType 0x73C5FC,
// UnitClass_DrawSHP_ChangeType1 0x73C655/0x73C69D/0x73C702; Ext/Techno/Body.cpp GetUnitType, IsPowered;
// Ext/Techno/Hooks.Spotlights.cpp BuildingLightClass_Draw_430/400/250 0x436072/0x4360D8/0x4360FF;
// Misc/JammerClass.cpp; Ext/Techno/Hooks.cpp TechnoClass_Update 0x6F9E50, TechnoClass_ChangeOwnership_RadarJammer
// 0x7014D5, TemporalClass_UpdateA 0x71A84E, TechnoClass_Remove 0x6F6AC9, TechnoClass_Init_1 0x6F407D;
// Ext/House/Hooks.cpp HouseClass_Radar_Update_CheckEligible 0x508EBC, HouseClass_SpySat_Update_CheckEligible
// 0x508F91; Misc/PoweredUnitClass.cpp; Misc/EMPulse.cpp EnableEMPEffect2/DisableEMPEffect2; Misc/Invalidators.cpp;
// Ext/House/Body.cpp RequirementsMet/CheckFactoryOwners; Misc/Bugfixes.cpp UnitClass_Deploy_Transfer 0x739956,
// BuildingClass_Mi_Selling_Transfer 0x44A03C), Copyright (c) 2008+, All Ares Contributors.
//   [UnitType] WaterImage=<vehicle>: drawn with that vehicle's voxel or SHP while over water and not on a bridge
//   (Mental Omega's amphibious UMIN, BOREK, ARMA, COYO, MARA, GHTNK, ARCH and their twins).
//   [TechnoType] AlternateTheaterArt=yes: the SHP image name gets the theater's letter (SEAL -> SEALA in snow,
//   SEALD in desert) when ARTMO.INI has such a section (Mental Omega's [GHOST] Navy SEAL).
//   [TechnoType] Spotlight.StartHeight= (430): the height of the spotlight cone's top above its owner; the two
//   lower points sit 30 and 180 below it, never under the game's 400 and 250. Spotlight.Distance= (1024) is read:
//   Ares uses it only for spotlights on non-buildings (see NOTES.md).
//   [TechnoType] RadarJamRadius=<cells>: every 30 frames, enemy radar and spy-satellite buildings within that many
//   cells are jammed (the owner's radar goes off / its spy satellite stops) while the jammer is active.
//   [TechnoType] PoweredBy=<buildings>: every 15 frames, the techno is shut down (as by EMP) unless its owner has
//   one of those buildings online and not under EMP; a flying aircraft (or anything in the air with the default
//   EMP.Threshold) is destroyed instead. Power coming back switches it on again.
//   [TechnoType] FactoryOwners=<countries>, FactoryOwners.Forbidden=<countries>, FactoryOwners.HasAllPlans=yes:
//   the type can only be built by a house whose own (parent) country passes the lists, or that owns a factory
//   of the type's kind (or a HasAllPlans building) originally built by a country that does.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "_theater.h"
#include "theater.h"
#include "scenario.h"
#include "aircraft.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "capmgr.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "infatype.h"
#include "infantry.h"
#include "houstype.h"
#include "objtype.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"
#include "temporal.h"
#include "unit.h"
#include "unittype.h"
#include "ext_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum { NAME_MAX_LEN = 32, POWERED_BY_MAX = 16, OWNERS_MAX = 32, SPOT_HEIGHT = 430, SPOT_DISTANCE = 1024 };

struct TypeArt {
    // WaterImage: the name, and the type it names (looked up again whenever a type has gone).
    char water[NAME_MAX_LEN];
    UnitTypeClass *water_type;
    unsigned water_gen;
    bool theater_art;               // AlternateTheaterArt
    int spot_height;                // Spotlight.StartHeight
    int spot_distance;              // Spotlight.Distance
    bool spotlighted;               // HasSpotlight (non-buildings; a building's is the game's own)
    int spot_attach;                // Spotlight.AttachedTo: 0 body, 1 turret, 2 barrel
    unsigned spot_flags;            // Spotlight.DisableColor/Red/Green/Blue: SpotLightClass flags 1/2/4/8
    InfantryTypeClass const *operators[POWERED_BY_MAX];   // Operator=: who may operate it
    int operator_count;
    bool operator_any;              // Operator=_ANY_: any passenger operates it
    bool can_be_driven;             // CanBeDriven= (read; Ares 3.0 reads it and uses it nowhere)
    int jam_radius;                 // RadarJamRadius, cells
    BuildingTypeClass const *powered_by[POWERED_BY_MAX];
    int powered_count;
    bool emp_threshold;             // EMP.Threshold is not 0 (Ares's default "inair" is -1)
    HouseTypeClass const *owners[OWNERS_MAX];
    int owner_count;
    HouseTypeClass const *forbidden[OWNERS_MAX];
    int forbidden_count;
    bool has_all_plans;             // FactoryOwners.HasAllPlans
    TypeArt()
        : water_type(NULL), water_gen(0), theater_art(false), spot_height(SPOT_HEIGHT),
          spot_distance(SPOT_DISTANCE), spotlighted(false), spot_attach(0), spot_flags(0), operator_count(0), operator_any(false),
          can_be_driven(true), jam_radius(0), powered_count(0), emp_threshold(true), owner_count(0),
          forbidden_count(0), has_all_plans(false)
    {
        water[0] = 0;
    }
};

// What Antares keeps on each techno for these keys (TechnoExt: OriginalHouseType, RadarJam, PoweredUnit).
struct TechnoArt {
    HouseTypeClass const *original;  // the country that built it (its parent country)
    bool jammer;                     // a JammerClass exists
    bool jam_registered;
    int jam_scan;
    bool powered_unit;               // a PoweredUnitClass exists
    bool powered;
    int power_scan;
    MissionType last_mission;        // EMPLastMission: what it did before PoweredBy shut it down
    TechnoArt()
        : original(NULL), jammer(false), jam_registered(false), jam_scan(0), powered_unit(false), powered(true),
          power_scan(0), last_mission(MISSION_NONE) {}
};

// BuildingExt::RegisteredJammers: the jammers in range of a radar or spy-satellite building.
struct JamSet {
    TechnoClass const **list;
    int count;
    int cap;
    JamSet() : list(NULL), count(0), cap(0) {}
    ~JamSet() { free(list); }
    bool insert(TechnoClass const *t)
    {
        for (int i = 0; i < count; ++i)
            if (list[i] == t) return false;
        if (count == cap) {
            int n = cap ? cap * 2 : 4;
            TechnoClass const **grown = (TechnoClass const **)realloc(list, n * sizeof *list);
            if (!grown) return false;
            list = grown;
            cap = n;
        }
        list[count++] = t;
        return true;
    }
    bool erase(TechnoClass const *t)
    {
        for (int i = 0; i < count; ++i)
            if (list[i] == t) {
                list[i] = list[--count];
                return true;
            }
        return false;
    }
};

ExtMap<TechnoTypeClass, TypeArt> types;
ExtMap<TechnoClass, TechnoArt> technos;
ExtMap<BuildingClass, JamSet> jammed;
// The spotlight a non-building techno carries (Antares TechnoExt Spotlight), and back.
struct Carried { BuildingLightClass *light; Carried() : light(NULL) {} };
struct Carrier { TechnoClass *owner; Carrier() : owner(NULL) {} };
ExtMap<TechnoClass, Carried> carried;
ExtMap<BuildingLightClass, Carrier> carriers;
unsigned type_gen = 1;          // bumped whenever a type goes: WaterImage looks its type up again
bool any_factory_owners = false;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

bool log_cap(int &count, int cap)
{
    if (!logging() || count >= cap) return false;
    ++count;
    return true;
}

bool is_techno_type(ObjectTypeClass const &type)
{
    switch (type.Fetch_RTTI()) {
    case RTTI_UNITTYPE:
    case RTTI_INFANTRYTYPE:
    case RTTI_AIRCRAFTTYPE:
    case RTTI_BUILDINGTYPE:
        return true;
    default:
        return false;
    }
}

bool none_value(char const *text)
{
    return !text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>");
}

// HouseTypeClass::FindParentCountry, else the country itself (Antares TechnoClass_Init_1 / HouseClass init).
HouseTypeClass const *parent_country(HouseTypeClass const *country)
{
    if (!country) return NULL;
    char const *parent = country->ParentCountry;
    if (parent && parent[0]) {
        int i = (int)HouseTypeClass::From_Name(parent);
        if (i >= 0 && i < HouseTypes.Count() && HouseTypes[i]) return HouseTypes[i];
    }
    return country;
}

// A comma list of country names (ValueableVector<HouseTypeClass*>::Read); whether the key was there.
bool read_countries(CCINIClass &ini, char const *section, char const *key, HouseTypeClass const **list, int &count)
{
    char text[512];
    if (!ini.Get_String(section, key, "", text, sizeof text)) return false;
    // A type can be read before [Countries] exists (an early pass with no HouseTypes): keep the list for
    // the later read rather than dropping every name.
    if (HouseTypes.Count() == 0) return false;
    count = 0;
    for (char *tok = strtok(text, ","); tok; tok = strtok(NULL, ",")) {
        while (*tok == ' ' || *tok == '\t') ++tok;
        char *end = tok + strlen(tok);
        while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
        if (none_value(tok)) continue;
        int i = (int)HouseTypeClass::From_Name(tok);
        if (i < 0 || i >= HouseTypes.Count() || !HouseTypes[i]) {
            static int told = 0;
            if (log_cap(told, 10)) fprintf(stderr, "ares: [%s] %s: no country %s\n", section, key, tok);
            continue;
        }
        if (count < OWNERS_MAX) list[count++] = HouseTypes[i];
    }
    static int read_told = 0;
    if (count && log_cap(read_told, 3)) fprintf(stderr, "ares: [%s] %s: %d countries\n", section, key, count);
    return true;
}

bool listed(HouseTypeClass const *const *list, int count, HouseTypeClass const *country)
{
    for (int i = 0; i < count; ++i)
        if (list[i] == country) return true;
    return false;
}

UnitTypeClass *water_type(TypeArt &t)
{
    if (!t.water[0]) return NULL;
    if (t.water_gen != type_gen) {
        t.water_gen = type_gen;
        int i = (int)UnitTypeClass::From_Name(t.water);
        t.water_type = i >= 0 && i < UnitTypes.Count() ? UnitTypes[i] : NULL;
        static int told = 0;
        if (!t.water_type && log_cap(told, 10)) fprintf(stderr, "ares: WaterImage=%s: no such vehicle\n", t.water);
    }
    return t.water_type;
}

// ---- RadarJamRadius (Antares Misc/JammerClass.cpp) ----

void unjam(TechnoClass const *jammer, BuildingClass *building)
{
    JamSet *set = jammed.find(building);
    if (set && set->erase(jammer) && !set->count && building->House) building->House->RecalcRadar = true;
}

void unjam_all(TechnoClass const *jammer, TechnoArt &e)
{
    if (!e.jam_registered) return;
    e.jam_registered = false;
    for (int i = 0; i < Buildings.Count(); ++i)
        if (Buildings[i]) unjam(jammer, Buildings[i]);
}

// RadarJam = nullptr: the JammerClass goes (its destructor unjams everything).
void drop_jammer(TechnoClass const *jammer, TechnoArt &e)
{
    if (!e.jammer) return;
    unjam_all(jammer, e);
    e.jammer = false;
    e.jam_scan = 0;
}

void jam_update(TechnoClass *jammer, TypeArt const &t, TechnoArt &e)
{
    if (Frame - e.jam_scan < 30) return;
    e.jam_scan = Frame;
    HouseClass *house = jammer->House;
    if (!house) return;
    double range = 256.0 * t.jam_radius;
    Coord at = jammer->Position;
    static int told = 0;
    for (int i = 0; i < Buildings.Count(); ++i) {
        BuildingClass *b = Buildings[i];
        if (!b || !b->Class || !b->House) continue;
        // IsEligible: not an ally (nor itself), and a radar or a spy satellite.
        if (house->Is_Ally(b->House) || !(b->Class->IsRadar || b->Class->SpySat)) continue;
        double dx = b->Position.X - at.X, dy = b->Position.Y - at.Y, dz = b->Position.Z - at.Z;
        if (dx * dx + dy * dy + dz * dz <= range * range) {
            JamSet *set = jammed.find_or_make(b);
            if (set->insert(jammer)) {
                if (set->count == 1) {
                    b->House->RecalcRadar = true;
                    if (log_cap(told, 8))
                        fprintf(stderr, "ares: RadarJamRadius: [%s] jams [%s]\n", jammer->TClass->Name(), b->Class->Name());
                }
                e.jam_registered = true;
            }
        } else {
            unjam(jammer, b);
        }
    }
}

// ---- PoweredBy (Antares Misc/PoweredUnitClass.cpp, EMPulse::EnableEMPEffect2 / DisableEMPEffect2) ----

bool deactivation_advisable(TechnoClass const *t)
{
    switch (t->CurrentMission) {
    case MISSION_DECONSTRUCTION:
    case MISSION_CONSTRUCTION:
    case MISSION_UNLOAD:
        return false;
    default:
        return true;
    }
}

// PoweredUnitClass::IsPoweredBy (Operator= is not in this port: every building counts as operated).
bool powered_by(TechnoClass const *t, TypeArt const &ty)
{
    HouseClass const *house = t->House;
    if (!house) return false;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass *b = house->Buildings[i];
        if (!b) continue;
        bool in = false;
        for (int k = 0; k < ty.powered_count && !in; ++k) in = ty.powered_by[k] == b->Class;
        if (in && !b->BeingWarpedOut && !b->IsUnderEMP() && b->IsPowerOnline()) return true;
    }
    return false;
}

void radar_blackout(BuildingClass *b)
{
    if (b->Class->IsRadar || b->Class->SpySat) b->House->RecalcRadar = true;
}

// EMPulse::EnableEMPEffect2: true when the techno should be destroyed instead.
bool emp_effect_on(TechnoClass *t, TechnoArt &e)
{
    RTTIType rtti = t->Fetch_RTTI();
    if (rtti == RTTI_BUILDING) {
        BuildingClass *b = (BuildingClass *)t;
        b->House->IsRecalcNeeded = true;
        b->House->RecalcPower = true;
        b->DisableStuff();
        radar_blackout(b);
    } else if (rtti == RTTI_AIRCRAFT) {
        AircraftClass *a = (AircraftClass *)t;
        if (a->Get_Height() > 0 && !a->IsLetGoByLocomotor && !a->IsAttackedByLocomotor) return true;
    }

    if (!t->Deactivated && deactivation_advisable(t)) {
        e.last_mission = t->CurrentMission;
        if (t->IsWarpingSomethingOut() && t->TemporalImUsing) t->TemporalImUsing->LetGo();
        if (t->LocomotorTarget) t->ReleaseLocomotor(true);
        if (t->Is_Foot()) {
            FootClass *foot = (FootClass *)t;
            if (foot->Team) foot->Team->Remove(foot);
        }
        bool selected = t->IsSelected;
        AbstractClass *focus = t->ArchiveTarget;
        t->Deactivate();
        if (selected) t->Select();
        if (rtti == RTTI_BUILDING) t->ArchiveTarget = focus;
        if (t->Is_Foot()) t->QueueMission(MISSION_SLEEP, true);
        if (t->CaptureManager) t->CaptureManager->FreeAll();
    }
    return false;
}

// EMPulse::DisableEMPEffect2 for a PoweredBy techno (IsPowered: the PoweredUnitClass's answer).
void emp_effect_off(TechnoClass *t, TechnoArt &e)
{
    RTTIType rtti = t->Fetch_RTTI();
    bool power = e.powered;
    if (rtti == RTTI_BUILDING) {
        BuildingClass *b = (BuildingClass *)t;
        power = power && b->IsPowerOnline();
        b->House->IsRecalcNeeded = true;
        b->House->RecalcPower = true;
        if (power) b->EnableStuff();
        radar_blackout(b);
    }
    if (!power || !t->Deactivated) return;
    AbstractClass *focus = t->ArchiveTarget;
    t->Reactivate();
    if (rtti == RTTI_BUILDING) t->ArchiveTarget = focus;
    if (t->Is_Foot()) {
        bool mission = false;
        if (rtti == RTTI_UNIT) {
            UnitClass *u = (UnitClass *)t;
            if (u->Class->Harvester || u->Class->ResourceGatherer) {
                u->QueueMission(e.last_mission != MISSION_GUARD && e.last_mission != MISSION_NONE ? e.last_mission : MISSION_ENTER, true);
                mission = true;
            }
        }
        if (!mission && t->House && !t->House->Is_Human_Player()) t->QueueMission(MISSION_HUNT, false);
    }
}

// PoweredUnitClass::Update: false when the techno is to be destroyed.
bool powered_update(TechnoClass *t, TypeArt const &ty, TechnoArt &e)
{
    if (Frame - e.power_scan < 15) return true;
    if (!t->IsActive || t->Strength <= 0 || t->IsInLimbo) return true;
    e.power_scan = Frame;
    bool power = powered_by(t, ty);
    e.powered = power;
    static int told = 0;
    if (power && t->Deactivated) {
        if (log_cap(told, 8)) fprintf(stderr, "ares: PoweredBy: [%s] powered again\n", t->TClass->Name());
        if (!t->IsUnderEMP()) emp_effect_off(t, e);
    } else if (!power && !t->Deactivated) {
        RTTIType rtti = t->Fetch_RTTI();
        // Not inside a factory (war factory, barracks, shipyard): that would lock the factory up.
        CellClass *cell = t->Get_Cell_Ptr();
        if ((rtti != RTTI_INFANTRY && rtti != RTTI_UNIT) || !cell || !cell->Cell_Building()) {
            if (log_cap(told, 8)) fprintf(stderr, "ares: PoweredBy: [%s] lost its power\n", t->TClass->Name());
            if (deactivation_advisable(t) && (emp_effect_on(t, e) || (ty.emp_threshold && t->In_Air()))) return false;
        }
    }
    return true;
}
}  // namespace

void technoart_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    TypeArt c = types.find(&type) ? *types.find(&type) : TypeArt();
    bool any = false;
    char text[512];

    if (ini.Get_String(section, "WaterImage", "", text, sizeof text)) {
        if (none_value(text)) c.water[0] = 0;
        else { strncpy(c.water, text, NAME_MAX_LEN - 1); c.water[NAME_MAX_LEN - 1] = 0; }
        c.water_gen = 0;
        any = true;
    }
    if (ini.Is_Present(section, "AlternateTheaterArt")) {
        c.theater_art = ini.Get_Bool(section, "AlternateTheaterArt", c.theater_art);
        any = true;
    }
    if (ini.Is_Present(section, "Spotlight.StartHeight")) {
        c.spot_height = ini.Get_Int(section, "Spotlight.StartHeight", c.spot_height);
        any = true;
    }
    if (ini.Is_Present(section, "Spotlight.Distance")) {
        c.spot_distance = ini.Get_Int(section, "Spotlight.Distance", c.spot_distance);
        any = true;
    }
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE && ini.Is_Present(section, "HasSpotlight")) {
        c.spotlighted = ini.Get_Bool(section, "HasSpotlight", c.spotlighted);
        any = true;
    }
    if (ini.Get_String(section, "Spotlight.AttachedTo", "", text, sizeof text) && text[0]) {
        if (!strcasecmp(text, "body")) c.spot_attach = 0;
        else if (!strcasecmp(text, "turret")) c.spot_attach = 1;
        else if (!strcasecmp(text, "barrel")) c.spot_attach = 2;
        else if (logging()) fprintf(stderr, "ares: [%s] Spotlight.AttachedTo=%s is not body, turret or barrel\n", section, text);
        any = true;
    }
    {
        static char const *const keys[4] = {"Spotlight.DisableColor", "Spotlight.DisableRed", "Spotlight.DisableGreen", "Spotlight.DisableBlue"};
        for (int i = 0; i < 4; ++i) {
            if (!ini.Is_Present(section, keys[i])) continue;
            if (ini.Get_Bool(section, keys[i], (c.spot_flags & (1u << i)) != 0)) c.spot_flags |= 1u << i;
            else c.spot_flags &= ~(1u << i);
            any = true;
        }
    }
    if (ini.Get_String(section, "Operator", "", text, sizeof text) && text[0]) {
        // Antares: "_ANY_" (any passenger), else the infantry types that may operate it.
        c.operator_any = !strcmp(text, "_ANY_");
        c.operator_count = 0;
        if (!c.operator_any) {
            for (char *tok = strtok(text, ", \t"); tok && c.operator_count < POWERED_BY_MAX; tok = strtok(NULL, ", \t")) {
                int i = InfantryTypeClass::From_Name(tok);
                if (i >= 0 && i < InfantryTypes.Count()) c.operators[c.operator_count++] = InfantryTypes[i];
                else if (logging()) fprintf(stderr, "ares: [%s] Operator=%s is not an infantry type\n", section, tok);
            }
        }
        any = true;
    }
    if (ini.Is_Present(section, "CanBeDriven")) {
        c.can_be_driven = ini.Get_Bool(section, "CanBeDriven", c.can_be_driven);
        any = true;
    }
    if (ini.Is_Present(section, "RadarJamRadius")) {
        c.jam_radius = ini.Get_Int(section, "RadarJamRadius", c.jam_radius);
        any = true;
    }
    if (ini.Get_String(section, "PoweredBy", "", text, sizeof text) || ini.Is_Present(section, "PoweredBy")) {
        c.powered_count = 0;
        for (char *tok = strtok(text, ","); tok; tok = strtok(NULL, ",")) {
            while (*tok == ' ' || *tok == '\t') ++tok;
            char *end = tok + strlen(tok);
            while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
            if (none_value(tok)) continue;
            int i = (int)BuildingTypeClass::From_Name(tok);
            if (i < 0 || i >= BuildingTypes.Count() || !BuildingTypes[i]) {
                static int told = 0;
                if (log_cap(told, 10)) fprintf(stderr, "ares: [%s] PoweredBy: no building %s\n", section, tok);
                continue;
            }
            if (c.powered_count < POWERED_BY_MAX) c.powered_by[c.powered_count++] = BuildingTypes[i];
        }
        any = true;
    }
    if (ini.Get_String(section, "EMP.Threshold", "", text, sizeof text)) {
        // Ares: inair (-1, the default), yes, no (0) or a number of frames; only "is it 0" matters here.
        c.emp_threshold = !(!strcasecmp(text, "no") || !strcasecmp(text, "false") || !strcasecmp(text, "0")
                            || toupper((unsigned char)text[0]) == 'N' || toupper((unsigned char)text[0]) == 'F');
        any = true;
    }
    any |= read_countries(ini, section, "FactoryOwners", c.owners, c.owner_count);
    any |= read_countries(ini, section, "FactoryOwners.Forbidden", c.forbidden, c.forbidden_count);
    if (ini.Is_Present(section, "FactoryOwners.HasAllPlans")) {
        c.has_all_plans = ini.Get_Bool(section, "FactoryOwners.HasAllPlans", c.has_all_plans);
        any = true;
    }
    if (c.owner_count || c.forbidden_count) any_factory_owners = true;

    // Misc/Invalidators.cpp: PoweredUnit=yes and PoweredBy= together: PoweredBy wins.
    if (c.powered_count && type.PoweredUnit) {
        if (logging()) fprintf(stderr, "ares: [%s] uses both PoweredUnit=yes and PoweredBy=\n", section);
        const_cast<TechnoTypeClass &>(type).PoweredUnit = false;
    }

    if (any) *types.find_or_make(&type) = c;
}

void technoart_type_removed(AbstractTypeClass const *type)
{
    types.remove((TechnoTypeClass const *)type);
    ++type_gen;
}

// After a saved game is loaded: the technos and buildings are new objects. technoart_load puts back the
// FactoryOwners original countries and the PoweredBy state its save has (else the original country falls back
// to the owner's, NOTES.md); the radar jammers find their buildings again at their next scan.
void technoart_after_load()
{
    technos.clear();
    carried.clear();
    carriers.clear();
    jammed.clear();
    ++type_gen;
}

// Antares TechnoExt::ExtData::IsPowered's PoweredBy half (#617): the PoweredUnitClass's last answer
// (ares_htech.cpp: Reactivate's abort, the unpowered unit's sparks).
bool technoart_powered(TechnoClass const *techno)
{
    TechnoArt const *e = technos.find(techno);
    return !e || !e->powered_unit || e->powered;
}

// ObjectTypeClass::Read_INI, before the SHP image is fetched (Antares ObjectTypeClass_LoadFromINI 0x5F9634).
void theater_art_read(ObjectTypeClass const &type, CCINIClass &ini)
{
    if (!is_techno_type(type)) return;
    char const *section = type.Name();
    if (!ini.Is_Present(section, "AlternateTheaterArt")) return;
    TechnoTypeClass const *t = (TechnoTypeClass const *)&type;
    TypeArt *e = types.find_or_make(t);
    e->theater_art = ini.Get_Bool(section, "AlternateTheaterArt", e->theater_art);
}

// ObjectTypeClass::Fetch_Normal_Image's start (Antares ObjectTypeClass_Load2DArt 0x5F9070): true when
// AlternateTheaterArt took the place of the game's AlternateArcticArt.
bool theater_art_fetch(ObjectTypeClass &type)
{
    if (!is_techno_type(type)) return false;
    TypeArt *e = types.find((TechnoTypeClass const *)&type);
    if (!e || !e->theater_art) return false;
    if (!type.ArcticArtInUse) {
        // the flag is not used anywhere else, so Ares hijacks it
        type.ArcticArtInUse = true;
        char name[64];
        int theater = Scen ? (int)Scen->Theater : -1;
        if (theater >= 0 && theater < THEATER_COUNT)
            snprintf(name, sizeof name, "%s%c", (char const *)type.GraphicName, Theaters[theater].Letter[0]);
        else
            snprintf(name, sizeof name, "%s", (char const *)type.GraphicName);
        if (!ArtINI.Is_Present(name)) {
            type.ArcticArtInUse = false;
            snprintf(name, sizeof name, "%s", (char const *)type.GraphicName);
        }
        name[24] = 0;   // the image name holds 24 characters
        static int told = 0;
        if (type.ArcticArtInUse && log_cap(told, 8))
            fprintf(stderr, "ares: AlternateTheaterArt: [%s] image %s -> %s\n", type.Name(), (char const *)type.GraphicName, name);
        type.GraphicName = name;
    }
    return true;
}

// TechnoExt::ExtData::GetUnitType: the type a vehicle is drawn as while over water.
UnitTypeClass *water_image(UnitClass const *unit)
{
    if (!unit || !unit->Class) return NULL;
    TypeArt *t = types.find(unit->Class);
    if (!t || !t->water[0]) return NULL;
    UnitTypeClass *w = water_type(*t);
    if (!w || unit->IsOnBridge) return NULL;
    CellClass *cell = unit->Get_Cell_Ptr();
    if (!cell || cell->Land_Type() != LAND_WATER) return NULL;
    static int told = 0;
    if (log_cap(told, 5)) fprintf(stderr, "ares: WaterImage: [%s] drawn as [%s]\n", unit->Class->Name(), w->Name());
    return w;
}

// ---- spotlights on non-buildings (Antares Ext/Techno/Hooks.Spotlights.cpp) ------------------------------

// TechnoClass::Unlimbo (Antares TechnoClass_Put_1/2 0x6F6D0E/0x6F6F20): a HasSpotlight=yes vehicle, infantry
// or aircraft gets its spotlight (a building's comes from BuildingClass::Unlimbo, as in the game). One it
// had before goes (TechnoExt::SetSpotlight).
void spotlight_put(TechnoClass *techno)
{
    if (!techno || techno->Fetch_RTTI() == RTTI_BUILDING) return;
    TypeArt const *t = types.find(techno->TClass);
    if (!t || !t->spotlighted) return;
    Carried *c = carried.find_or_make(techno);
    if (c->light) {
        BuildingLightClass *old = c->light;
        c->light = NULL;
        carriers.remove(old);
        delete old;
    }
    BuildingLightClass *light = new BuildingLightClass(techno);
    c->light = light;
    carriers.find_or_make(light)->owner = techno;
    static int told = 0;
    if (log_cap(told, 5)) fprintf(stderr, "ares: spotlight on [%s]\n", techno->TClass->Name());
}

// ~BuildingLightClass (Antares BuildingLightClass_SDDTOR 0x4370C0): its techno no longer has it. Map work only.
void spotlight_gone(BuildingLightClass const *light)
{
    Carrier const *k = carriers.find(light);
    if (!k) return;
    Carried *c = k->owner ? carried.find(k->owner) : NULL;
    if (c && c->light == light) carried.remove(k->owner);
    carriers.remove(light);
}

// BuildingLightClass::AI's sweep (Antares BuildingLightClass_Update 0x436459): a non-building's spotlight
// points Spotlight.Distance ahead of its body (Spotlight.AttachedTo=body) or its turret, and does not sweep.
// false: a building's (the game's sweep).
bool spotlight_follow(TechnoClass const *owner, Coord &at)
{
    if (!owner || owner->Fetch_RTTI() == RTTI_BUILDING) return false;
    TypeArt const *t = types.find(owner->TClass);
    int distance = t ? t->spot_distance : SPOT_DISTANCE;
    int attach = t ? t->spot_attach : 0;
    DirType const dir = attach == 0 ? owner->PrimaryFacing.Current() : owner->SecondaryFacing.Current();
    // AresDir::ToRadians: 65535, the raw value sign-extended
    double radians = (double)((short)dir.Facing - 65535 / 4) * -(6.283185307179586 / 65535);
    at = owner->PositionCoord;
    at.X += (int)(cos(radians) * distance);
    at.Y -= (int)(sin(radians) * distance);
    static int told = 0;
    if (log_cap(told, 3)) fprintf(stderr, "ares: spotlight of [%s] follows its %s, %d leptons ahead\n", owner->TClass->Name(), attach ? "turret" : "body", distance);
    return true;
}

// BuildingLightClass::Draw_It (Antares BuildingLightClass_Draw_Spotlight 0x435CD3): Spotlight.Disable*.
unsigned spotlight_flags(TechnoClass const *owner)
{
    TypeArt const *t = owner ? types.find(owner->TClass) : NULL;
    unsigned flags = t ? t->spot_flags : 0;
    static int told = 0;
    if (flags && log_cap(told, 3)) fprintf(stderr, "ares: spotlight of [%s] drawn with flags %u\n", owner->TClass->Name(), flags);
    return flags;
}

// BuildingLightClass::Draw_It's three heights (Antares BuildingLightClass_Draw_430/400/250).
int spotlight_height(TechnoClass const *owner, int vanilla)
{
    int h = SPOT_HEIGHT;
    if (owner) {
        TypeArt const *t = types.find(owner->TClass);
        if (t) h = t->spot_height;
    }
    static int told = 0;
    if (h != SPOT_HEIGHT && vanilla == 430 && log_cap(told, 3))
        fprintf(stderr, "ares: Spotlight.StartHeight=%d on [%s]\n", h, owner->TClass->Name());
    switch (vanilla) {
    case 430: return h > 0 ? h : 0;
    case 400: return h - 30 > 400 ? h - 30 : 400;
    case 250: return h - 180 > 250 ? h - 180 : 250;
    default: return vanilla;
    }
}

// TechnoClass::Init (Antares TechnoClass_Init_1 0x6F407D): the country it was built by, for FactoryOwners.
void technoart_init(TechnoClass *techno)
{
    if (!any_factory_owners || !techno || !techno->House) return;
    RTTIType rtti = techno->Fetch_RTTI();
    if (rtti != RTTI_BUILDING && rtti != RTTI_UNIT) return;   // only these become factories
    technos.find_or_make(techno)->original = parent_country(techno->House->Class);
}

// TechnoExt::ExtData::IsOperated (#342): an Operator= type is operated while one of its passengers is a listed
// operator (Operator=_ANY_: while it has any passenger); any other type always is.
bool technoart_operated(TechnoClass const *techno)
{
    TypeArt const *t = techno ? types.find(techno->TClass) : NULL;
    if (!t || (!t->operator_count && !t->operator_any)) return true;
    FootClass *first = techno->Cargo.Attached_Object();
    if (t->operator_any) return first != NULL;
    for (ObjectClass *o = first; o; o = o->Next) {
        if (o->Fetch_RTTI() != RTTI_INFANTRY) continue;
        InfantryTypeClass const *type = ((InfantryClass *)o)->Class;
        for (int i = 0; i < t->operator_count; ++i)
            if (t->operators[i] == type) return true;
    }
    return false;
}

namespace {
// Antares TechnoClass_Update (0x6F9E50), #342: an Operator= techno switches off without its operator and on with
// one (not while over a building other than itself: war factories, repair depots and bunkers keep it as it
// is); a deactivated vehicle stops driving.
void operator_update(TechnoClass *techno, TypeArt const &t)
{
    CellClass *cell = techno->Get_Cell_Ptr();
    BuildingClass *below = cell ? cell->Cell_Building() : NULL;
    bool me = (TechnoClass *)below == techno;
    if (!below || (me && below->IsPowerOnline())) {
        bool force_on = false;
        if (techno->Is_Foot() && !below) {
            // immobile though not disabled (a hover tank whose repair depot went)
            force_on = ((FootClass *)techno)->Locomotion->Is_Powered() == techno->Deactivated;
        }
        static int told = 0;
        if (technoart_operated(techno)) {
            if (force_on || (techno->Deactivated && !techno->IsUnderEMP() && htech_powered(techno))) {
                techno->Reactivate();
                if (me) techno->House->IsRecalcNeeded = true;
                if (log_cap(told, 8)) fprintf(stderr, "ares: Operator: [%s] operated, reactivated\n", techno->TClass->Name());
            }
        } else if (!techno->Deactivated) {
            techno->Deactivate();
            if (me) techno->House->IsRecalcNeeded = true;
            if (log_cap(told, 8)) fprintf(stderr, "ares: Operator: [%s] has no operator, deactivated\n", techno->TClass->Name());
        }
    }
    if (techno->Deactivated && techno->Fetch_RTTI() == RTTI_UNIT) {
        FootClass *foot = (FootClass *)techno;
        if (foot->Locomotion->Is_Moving() && foot->NavCom && !techno->LocomotorSource) {
            foot->Assign_Destination(NULL, true);
            foot->Locomotion->Stop_Moving();
        }
    }
}
}  // namespace

// TechnoClass::AI, after the passenger turret (Antares TechnoClass_Update 0x6F9E50: #617 powered units, #305
// radar jammers, #342 operators).
void technoart_update(TechnoClass *techno)
{
    TypeArt const *t = types.find(techno->TClass);
    TechnoArt *e = technos.find(techno);

    if (t && t->powered_count) {
        if (!e) e = technos.find_or_make(techno);
        if (!e->powered_unit) {
            e->powered_unit = true;
            e->powered = true;
            e->power_scan = 0;
        }
        if (!powered_update(techno, *t, *e)) {
            static int told = 0;
            if (log_cap(told, 5)) fprintf(stderr, "ares: PoweredBy: [%s] destroyed (in the air)\n", techno->TClass->Name());
            int damage = techno->Strength;
            techno->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, false, NULL);
            return;
        }
    }

    if (t && (t->operator_count || t->operator_any)) operator_update(techno, *t);

    if (techno->Deactivated) {
        if (e && e->jammer) unjam_all(techno, *e);
    } else if (t && t->jam_radius) {
        if (!e) e = technos.find_or_make(techno);
        if (techno->TemporalTargetingMe) {
            drop_jammer(techno, *e);   // Antares TemporalClass_UpdateA: being erased disables the jammer
        } else {
            if (!e->jammer) {
                e->jammer = true;
                e->jam_registered = false;
                e->jam_scan = 0;
            }
            jam_update(techno, *t, *e);
        }
    }
}

// TechnoClass::Limbo (Antares TechnoClass_Remove 0x6F6AC9): RadarJam and PoweredUnit go.
void technoart_limbo(TechnoClass *techno)
{
    TechnoArt *e = technos.find(techno);
    if (!e) return;
    drop_jammer(techno, *e);
    e->powered_unit = false;
    e->powered = true;
    e->power_scan = 0;
}

// TechnoClass::Captured, before the owner changes (Antares TechnoClass_ChangeOwnership_RadarJammer 0x7014D5;
// BuildingClass_ChangeOwner_PrismForwardAndLeaveBomb 0x448277 for a captured radar: its jammers are dropped and
// found again at the next scan).
void technoart_captured(TechnoClass *techno)
{
    if (TechnoArt *e = technos.find(techno))
        if (e->jammer) unjam_all(techno, *e);
    jammed.remove((BuildingClass const *)techno);   // no Fetch_RTTI: this runs from ~TechnoClass, where it is pure virtual
}

// ~TechnoClass: its extension goes (a jammer unjams first).
void technoart_techno_removed(TechnoClass const *techno)
{
    if (TechnoArt *e = technos.find(techno)) {
        drop_jammer(techno, *e);
        technos.remove(techno);
    }
    jammed.remove((BuildingClass const *)techno);   // no Fetch_RTTI: this runs from ~TechnoClass, where it is pure virtual
}

// TechnoExt::TransferOriginalOwner: a vehicle deploying into a building and back keeps its original country.
void factory_owner_transfer(TechnoClass const *from, TechnoClass *to)
{
    if (!from || !to) return;
    TechnoArt *e = technos.find(from);
    if (!e || !e->original) return;
    technos.find_or_make(to)->original = e->original;
    static int told = 0;
    if (log_cap(told, 5) && to->House && e->original != parent_country(to->House->Class))
        fprintf(stderr, "ares: FactoryOwners: [%s] keeps original country %s\n", to->TClass->Name(), e->original->Name());
}

// HouseExt::CheckFactoryOwners, in HouseClass::Can_Build after the RequiredHouses / ForbiddenHouses tests.
bool factory_owners_met(HouseClass const *house, TechnoTypeClass const *type)
{
    TypeArt const *t = types.find(type);
    if (!t || (!t->owner_count && !t->forbidden_count)) return true;
#define ARES_PASSES(country) ((!t->owner_count || listed(t->owners, t->owner_count, (country))) \
                              && (!t->forbidden_count || !listed(t->forbidden, t->forbidden_count, (country))))
    // the house's gathered plans: its own (parent) country
    if (ARES_PASSES(parent_country(house->Class))) return true;
    RTTIType kind = type->Fetch_RTTI();
    static int told = 0;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass const *b = house->Buildings[i];
        if (!b || !b->Class) continue;
        TechnoArt const *e = technos.find(b);
        HouseTypeClass const *original = e && e->original ? e->original : parent_country(b->House ? b->House->Class : house->Class);
        if (!ARES_PASSES(original)) continue;
        TypeArt const *bt = types.find(b->Class);
        if (b->Class->ToBuild == kind || (bt && bt->has_all_plans)) {
            if (log_cap(told, 5))
                fprintf(stderr, "ares: FactoryOwners: [%s] buildable through [%s] of %s\n", type->Name(), b->Class->Name(), original ? original->Name() : "?");
            return true;
        }
    }
#undef ARES_PASSES
    return false;
}

// HouseClass::Recalc_Radar_Availability (Antares 0x508EBC): a jammed radar counts as off.
bool radar_jammed(BuildingClass const *building)
{
    JamSet const *set = jammed.find(building);
    return set && set->count > 0;
}

// HouseClass::Recalc_Spy_Satellite (Antares 0x508F91): a jammed or EMPed spy satellite is passed over.
bool spysat_jammed(BuildingClass const *building)
{
    return radar_jammed(building) || building->EMPLockRemaining;
}
// ---- the saved game (ares_save.cpp; Antares TechnoExt OriginalHouseType, PoweredUnit, EMPLastMission)

int technoart_save(SaveOut &out)
{
    int entries = 0;
    technos.each([&](TechnoClass const *, TechnoArt *e) { if (e->original || e->powered_unit) ++entries; });
    out.i32(entries);
    technos.each([&](TechnoClass const *techno, TechnoArt *e) {
        if (!e->original && !e->powered_unit) return;
        out.techno(techno);
        out.type(ST_COUNTRY, e->original);
        out.flag(e->powered_unit);
        out.flag(e->powered);
        out.i32((int)e->last_mission);
    });
    return entries;
}

int technoart_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        TechnoClass *techno = in.techno();
        HouseTypeClass const *original = (HouseTypeClass const *)in.type(ST_COUNTRY);
        bool powered_unit = in.flag();
        bool powered = in.flag();
        int mission = in.i32();
        if (!techno || !in.ok) continue;
        TechnoArt &e = *technos.find_or_make(techno);
        e.original = original;
        e.powered_unit = powered_unit;
        e.powered = powered;
        e.power_scan = 0;
        e.last_mission = (MissionType)mission;
        ++restored;
    }
    return restored;
}
}  // namespace ares
