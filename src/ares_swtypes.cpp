// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-type superweapon behaviour in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/SWTypes/ParaDrop.cpp, SpyPlane.cpp, Nuke.cpp, LightningStorm.cpp, Dominator.cpp,
// Protect.cpp, DropPod.cpp, Battery.cpp, UnitDelivery.cpp; Ext/SWType/Hooks.Legacy.cpp, Body.cpp
// GetLightingColor; Ext/Side/Body.cpp and Ext/HouseType/Body.cpp paradrop defaults; Ext/House/Hooks.Battery.cpp;
// Misc/Bugfixes.cpp DropPodTrailer), Copyright (c) 2008+, All Ares Contributors.
// Where Ares extends a vanilla superweapon the game's own code path runs with Ares's parameters:
//   Type=ParaDrop/AmerParaDrop: ParaDrop[.<Side>|.<Country>][.PlaneN].Aircraft/Types/Num, ParaDrop.*.Count;
//     [Side] and [Country] ParaDrop.Aircraft/Types/Num as the fallback (Ares's per-house paradrop).
//   Type=SpyPlane: SpyPlane.Type, SpyPlane.Count, SpyPlane.Mission.
//   Type=MultiMissile: Nuke.Payload, Nuke.SiloLaunch, Nuke.PsiWarning, Nuke.TakeOff (+ SW.Damage/SW.Warhead for
//     the payload); the silo fires the launched superweapon's own WeaponType (the game: always the first one's).
//   Type=LightningStorm: Lightning.* (Duration, RadarOutage, RadarOutageAffects, HitDelay, ScatterDelay,
//     ScatterCount, Separation, PrintText, IgnoreLightningRod, DebrisMin/Max, CloudHeight, BoltExplosion, Clouds,
//     Bolts, Debris, Sounds), [BuildingType] LightningRod.Modifier, SW.Deferment.
//   Type=PsychicDominator: Dominator.* (First/SecondAnim(+Height), ControlAnim, FireAtPercentage, Capture,
//     Ripple, CaptureMindControlled, CapturePermaMindControlled, CaptureImmuneToPsionics, PermanentCapture).
//   Type=ForceShield: Protect.Duration, Protect.PowerOutage, Protect.PlayFadeSoundTime.
//   Type=DropPod: DropPod.Types/Minimum/Maximum/Veterancy ([General] DropPodTypes/Minimum/Maximum), [General]
//     DropPodTrailer.
//   Type=Battery: Battery.Overpower (the listed buildings are overpowered while the battery drains),
//     Battery.KeepOnline (the listed buildings stay online through low power and without being switched on),
//     Battery.Power (power added to the house's output, or its drain when negative).
//   Type=UnitDelivery: Deliver.Owner.
//   Type=GeneticMutator: Mutate.Explosion, Mutate.IgnoreCyborg, Mutate.IgnoreNotHuman, Mutate.KillNatural (with
//     SW.Damage, SW.Warhead, SW.Range, SW.AffectsHouse/Target).
//   Light.Enabled/Ambient/Red/Green/Blue: the screen tint of the nuke flash, lightning storm and dominator.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "capmgr.h"
#include "cast.h"
#include "cell.h"
#include "combat.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ion.h"
#include "ionblast.h"
#include "lightstorm.h"
#include "map.h"
#include "mission.h"
#include "msglist.h"
#include "object.h"
#include "revent.h"
#include "scenario.h"
#include "session.h"
#include "side.h"
#include "stringtable.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "unittype.h"
#include "voc.h"
#include "warhead.h"
#include "weapon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"
#include "ares_save.h"

// The game's own, from ion.cpp / reinf.cpp / bullet.cpp (not in the headers).
extern Cell DAT_00A9F9F8;                 // the "no cell" LightningStorm::Coords and PsyDom::Coords reset to
extern int DAT_00A9FAB0;                  // the chrono screen effect's state (lit like the nuke flash)
extern int DAT_007ED3D0[];                // cells within a range in CellSpreadTable
namespace Unsorted { extern Cell CellSpreadTable[]; extern int CurrentFrame; extern int MuteSWLaunches; }
void __fastcall FUN_0053AD00(int, int, int, bool);   // tint every palette
void __fastcall FUN_0053C280(void);                  // ScenarioClass::UpdateLighting
void FUN_0053AB70(void);                             // NukeFlash fade in
int __fastcall FUN_006D2120(int);                    // pixels to leptons
int __fastcall Create_Spy_Planes(HouseClass * house, int air, int number, MissionType mission, AbstractClass * tarcom, AbstractClass * navcom);

namespace ares {
// ares_super.cpp / ares_buildsw.cpp.
bool building_has_super(BuildingClass const *building, int index);
bool building_type_has_super(BuildingTypeClass const *type, int index);
void super_activated_eva(SuperWeaponTypeClass const *type, char const *line);

namespace {
enum Kind { K_NONE, K_PARADROP, K_SPYPLANE, K_NUKE, K_STORM, K_DOMINATOR, K_PROTECT, K_DROPPOD, K_BATTERY,
    K_DELIVERY, K_GENETIC };
enum { LIST_MAX = 16, PLANES_MAX = 4, PLANE_TYPES = 8, SIDES_MAX = 16, COUNTRIES_MAX = 64 };
enum Affects { AFFECT_NONE = 0, AFFECT_OWNER = 1, AFFECT_ALLIES = 2, AFFECT_ENEMIES = 4 };
enum Owner { OWN_DEFAULT, OWN_CIVILIAN, OWN_SPECIAL, OWN_NEUTRAL, OWN_RANDOM };

struct Plane {
    AircraftTypeClass const *aircraft;
    TechnoTypeClass const *types[PLANE_TYPES];
    int type_count;
    int nums[PLANE_TYPES];
    int num_count;
    bool amer;          // still the American paradrop's default contents (Rules AmerParaDropInf/Num)
};
struct Drops { int count = -1; Plane planes[PLANES_MAX]; };   // count -1: not read yet
struct ParaData { Drops def; Drops sides[SIDES_MAX]; Drops countries[COUNTRIES_MAX]; };

struct AnimList { bool set = false; int count = 0; AnimTypeClass const *items[LIST_MAX]; };

struct SwExt {
    Kind kind = K_NONE;
    // SW.Damage / SW.Warhead (only for the payloads here: the nuke's, the storm's bolts, the dominator's blast)
    bool damage_set = false; int damage = 0;
    bool warhead_set = false; WarheadTypeClass const *warhead = nullptr;
    int deferment = -1;                     // SW.Deferment (the storm's)
    // ParaDrop
    ParaData *para = nullptr;
    // SpyPlane
    int spy_type = -1; int spy_count = 1; MissionType spy_mission = MISSION_SPYPLANE_APPROACH;
    // Nuke
    WeaponTypeClass *payload = nullptr; bool payload_set = false;
    AnimTypeClass const *takeoff = nullptr;
    bool psi_set = false; AnimTypeClass const *psi = nullptr;
    bool silo = true;
    // LightningStorm
    bool duration_set = false; int duration = 0;
    bool outage_set = false; int outage = 0;
    int outage_affects = AFFECT_ENEMIES;
    bool hit_set = false; int hit_delay = 0;
    bool scatter_set = false; int scatter_delay = 0;
    int scatter_count = 1;
    bool separation_set = false; int separation = 0;
    bool print_set = false; bool print = false;
    bool ignore_rod = false;
    int debris_min = 2, debris_max = 4;
    int cloud_height = -1;
    bool explosion_set = false; AnimTypeClass const *explosion = nullptr;
    AnimList clouds, bolts, debris;
    bool sounds_set = false; int sound_count = 0; int sounds[LIST_MAX];
    // PsychicDominator
    int first_height = 750, second_height = 0;
    bool first_set = false, second_set = false, control_set = false;
    AnimTypeClass const *first = nullptr, *second = nullptr, *control = nullptr;
    bool percent_set = false; int percent = 0;
    bool capture = true, ripple = true, capture_mc = true, capture_perma = true, capture_immune = false,
        permanent = true;
    // Protect (ForceShield)
    bool protect_duration_set = false; int protect_duration = 0;
    bool protect_outage_set = false; int protect_outage = 0;
    bool protect_fade_set = false; int protect_fade = 0;
    // DropPod
    TechnoTypeClass const *pods[LIST_MAX]; int pod_count = 0;
    bool pod_min_set = false, pod_max_set = false; int pod_min = 0, pod_max = 0;
    double pod_veterancy = 2.0;
    // Battery
    BuildingTypeClass const *overpower[LIST_MAX]; int overpower_count = 0;
    BuildingTypeClass const *keep_online[LIST_MAX]; int keep_online_count = 0;
    int battery_power = 0;
    // UnitDelivery
    Owner deliver_owner = OWN_DEFAULT;
    // GeneticMutator
    bool mutate_explosion_set = false, mutate_explosion = false;
    bool mutate_ignore_cyborg = false, mutate_ignore_not_human = false, mutate_kill_natural = true;
    // Light
    bool light = true; int ambient = -1, red = -1, green = -1, blue = -1;

    ~SwExt() { delete para; }
};
struct RodExt { double modifier = 1.0; };

ExtMap<AbstractTypeClass, SwExt> exts;
ExtMap<AbstractTypeClass, RodExt> rods;

// The superweapon whose storm, dominator or nuke flash is running (Ares's CurrentLightningStorm, CurrentPsyDom,
// CurrentNukeType).
SuperWeaponTypeClass const *storm_type = nullptr;
SuperWeaponTypeClass const *dom_type = nullptr;
SuperWeaponTypeClass const *nuke_type = nullptr;

// Nuke bullets and the superweapon that launched them (Ares's BulletExt NukeSW); the weapon tells a reused
// bullet slot apart.
struct NukeBullet { BulletClass const *bullet; WeaponTypeClass const *weapon; SuperWeaponTypeClass const *type; };
enum { NUKES_MAX = 32 };
NukeBullet nukes[NUKES_MAX];
int nuke_next = 0;

// [General] DropPodTypes, DropPodMinimum, DropPodMaximum, DropPodTrailer.
bool rules_read = false;
TechnoTypeClass const *rule_pods[LIST_MAX]; int rule_pod_count = 0;
int rule_pod_min = 0, rule_pod_max = 0;
bool trailer_set = false; AnimTypeClass const *trailer = nullptr;

int logged = 0;
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 60; }
#define SWLOG(...) do { if (logging()) { ++logged; fprintf(stderr, __VA_ARGS__); } } while (0)

bool is_none(char const *text) { return !strcasecmp(text, "none") || !strcasecmp(text, "<none>"); }

TechnoTypeClass const *techno_named(char const *name)
{
    int i;
    if ((i = UnitTypeClass::From_Name(name)) >= 0 && i < UnitTypes.Count()) return UnitTypes[i];
    if ((i = InfantryTypeClass::From_Name(name)) >= 0 && i < InfantryTypes.Count()) return InfantryTypes[i];
    if ((i = AircraftTypeClass::From_Name(name)) >= 0 && i < AircraftTypes.Count()) return AircraftTypes[i];
    if ((i = BuildingTypeClass::From_Name(name)) >= 0 && i < BuildingTypes.Count()) return BuildingTypes[i];
    return nullptr;
}

AnimTypeClass const *anim_named(char const *name)
{
    if (is_none(name)) return nullptr;
    int i = AnimTypeClass::From_Name(name);
    return (i >= 0 && i < AnimTypes.Count()) ? AnimTypes[i] : nullptr;
}

AircraftTypeClass const *aircraft_named(char const *name)
{
    int i = AircraftTypeClass::From_Name(name);
    return (i >= 0 && i < AircraftTypes.Count()) ? AircraftTypes[i] : nullptr;
}

// A list of technos; only infantry and vehicles when paradrop (Helpers::Alex::remove_non_paradroppables).
int techno_list(char *text, TechnoTypeClass const **list, int max, bool paradrop)
{
    int count = 0;
    for (char *name = strtok(text, ", \t"); name && count < max; name = strtok(NULL, ", \t")) {
        TechnoTypeClass const *type = techno_named(name);
        if (!type) continue;
        if (paradrop) {
            RTTIType rtti = type->Fetch_RTTI();
            if (rtti != RTTI_UNITTYPE && rtti != RTTI_INFANTRYTYPE) continue;
        }
        list[count++] = type;
    }
    return count;
}

int int_list(char *text, int *list, int max)
{
    int count = 0;
    for (char *n = strtok(text, ", \t"); n && count < max; n = strtok(NULL, ", \t")) list[count++] = atoi(n);
    return count;
}

void anim_list(CCINIClass &ini, char const *section, char const *key, AnimList &list)
{
    char text[512];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return;
    list.count = 0;
    list.set = strcasecmp(text, "<default>") != 0;
    if (!list.set) return;
    for (char *name = strtok(text, ", \t"); name && list.count < LIST_MAX; name = strtok(NULL, ", \t"))
        if (AnimTypeClass const *a = anim_named(name)) list.items[list.count++] = a;
}

bool read_anim(CCINIClass &ini, char const *section, char const *key, AnimTypeClass const *&anim)
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    anim = anim_named(text);
    return true;
}

bool read_int(CCINIClass &ini, char const *section, char const *key, int &value)
{
    char text[32];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    value = ini.Get_Int(section, key, value);
    return true;
}

int affects_named(char const *text, int def)
{
    if (!strcasecmp(text, "none")) return AFFECT_NONE;
    if (!strcasecmp(text, "owner")) return AFFECT_OWNER;
    if (!strcasecmp(text, "allies")) return AFFECT_ALLIES;
    if (!strcasecmp(text, "enemies")) return AFFECT_ENEMIES;
    if (!strcasecmp(text, "team")) return AFFECT_OWNER | AFFECT_ALLIES;
    if (!strcasecmp(text, "others")) return AFFECT_ALLIES | AFFECT_ENEMIES;
    if (!strcasecmp(text, "all")) return AFFECT_OWNER | AFFECT_ALLIES | AFFECT_ENEMIES;
    return def;
}

// SWTypeExt::IsHouseAffected.
bool house_affected(HouseClass const *owner, HouseClass const *house, int affects)
{
    if (owner == house) return (affects & AFFECT_OWNER) != 0;
    if (owner && owner->Is_Ally(house)) return (affects & AFFECT_ALLIES) != 0;
    return (affects & AFFECT_ENEMIES) != 0;
}

HouseClass *house_of_type(char const *id)
{
    for (int i = 0; i < Houses.Count(); ++i) {
        HouseClass *house = Houses[i];
        if (house && house->Class && !strcasecmp(((AbstractTypeClass const *)house->Class)->Name(), id)) return house;
    }
    return NULL;
}

// ---- ParaDrop (Antares SW_ParaDrop::LoadFromINI, SendParadrop, SendPDPlane) ----

// ParseParaDrop: false when the plane names neither an aircraft nor any types (the plane is left as it was).
bool read_plane(CCINIClass &ini, char const *section, char const *base, int index, Plane &plane)
{
    char key[96], text[512];
    char suffix[16] = "";
    if (index) snprintf(suffix, sizeof suffix, ".Plane%d", index + 1);
    Plane p;
    memset(&p, 0, sizeof p);
    snprintf(key, sizeof key, "%s%s.Aircraft", base, suffix);
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0]) p.aircraft = aircraft_named(text);
    snprintf(key, sizeof key, "%s%s.Types", base, suffix);
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0])
        p.type_count = techno_list(text, p.types, PLANE_TYPES, true);
    if (!p.aircraft && !p.type_count) return false;
    snprintf(key, sizeof key, "%s%s.Num", base, suffix);
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0]) p.num_count = int_list(text, p.nums, PLANE_TYPES);
    plane = p;
    return true;
}

void read_drops(CCINIClass &ini, char const *section, char const *base, Drops &drops, int default_count)
{
    char key[96];
    int last = drops.count >= 0 ? drops.count : default_count;
    snprintf(key, sizeof key, "%s.Count", base);
    int count = ini.Get_Int(section, key, last);
    if (count < 0) count = 0;
    if (count > PLANES_MAX) count = PLANES_MAX;
    // std::vector::resize: planes past the old size start empty.
    int old = drops.count >= 0 ? drops.count : 0;
    for (int i = old; i < count; ++i) memset(&drops.planes[i], 0, sizeof drops.planes[i]);
    drops.count = count;
    for (int i = 0; i < count; ++i) read_plane(ini, section, base, i, drops.planes[i]);
}

void read_paradrop(SuperWeaponTypeClass &type, SwExt &ext, CCINIClass &ini)
{
    char const *section = type.Name();
    if (!ext.para) {
        ext.para = new ParaData();
        if (type.Type == SUPER_AMER_PARA_DROP) {
            // Initialize: the American paradrop is the same for every country, one plane of the rules' troops.
            ext.para->def.count = 1;
            memset(&ext.para->def.planes[0], 0, sizeof(Plane));
            ext.para->def.planes[0].amer = true;
        }
    }
    ParaData &p = *ext.para;
    char base[80];
    read_drops(ini, section, "ParaDrop", p.def, 1);
    for (int s = 0; s < Sides.Count() && s < SIDES_MAX; ++s) {
        snprintf(base, sizeof base, "ParaDrop.%s", Sides[s]->Name());
        read_drops(ini, section, base, p.sides[s], p.def.count);
    }
    for (int c = 0; c < HouseTypes.Count() && c < COUNTRIES_MAX; ++c) {
        AbstractTypeClass const *country = (AbstractTypeClass const *)HouseTypes[c];
        int side = HouseTypes[c]->Side;
        int side_count = (side >= 0 && side < SIDES_MAX) ? p.sides[side].count : p.def.count;
        snprintf(base, sizeof base, "ParaDrop.%s", country->Name());
        read_drops(ini, section, base, p.countries[c], side_count);
    }
}

// The contents a plane carries: types and their numbers (Ares's Iterator pair).
struct Load { TechnoTypeClass const *const *types; int const *nums; int type_count, num_count; };

bool load_ok(Load const &l) { return l.type_count > 0 && l.num_count > 0; }

// HouseTypeExt::GetParadropContent and GetParadropPlane, with SideExt's defaults; from [Country] and [Side].
struct HouseDrop {
    TechnoTypeClass const *types[PLANE_TYPES]; int type_count;
    int nums[PLANE_TYPES]; int num_count;
    AircraftTypeClass const *plane;
};

void house_paradrop(HouseClass const *house, HouseDrop &out)
{
    memset(&out, 0, sizeof out);
    if (!RuleINI || !house || !house->Class) return;
    // A key from the game mode's INI over the rules (HouseTypeClass/SideClass::Read_INI read both).
    CCINIClass *mode = mode_rules_ini();
    auto get = [&](char const *section, char const *key, char *buf, int size) -> bool {
        if (mode && mode->Get_String(section, key, "", buf, size) && buf[0]) return true;
        return RuleINI->Get_String(section, key, "", buf, size) && buf[0];
    };
    char text[512];
    char const *country = ((AbstractTypeClass const *)house->Class)->Name();
    int side = house->Class->Side;
    char const *side_name = (side >= 0 && side < Sides.Count()) ? Sides[side]->Name() : "";
    // the country's own types, else its side's ParaDrop.Types/Num (both set), else the rules' by side index
    if (get(country, "ParaDrop.Types", text, sizeof text)) {
        out.type_count = techno_list(text, out.types, PLANE_TYPES, true);
        if (get(country, "ParaDrop.Num", text, sizeof text)) out.num_count = int_list(text, out.nums, PLANE_TYPES);
    }
    if (!out.type_count && side_name[0]) {
        char t2[512];
        bool has_types = get(side_name, "ParaDrop.Types", text, sizeof text);
        bool has_num = get(side_name, "ParaDrop.Num", t2, sizeof t2);
        if (has_types && has_num) {
            out.type_count = techno_list(text, out.types, PLANE_TYPES, true);
            out.num_count = int_list(t2, out.nums, PLANE_TYPES);
        } else {
            TypeList<InfantryTypeClass const *> const *inf = &Rule->AllyParaDropInf;
            TypeList<int> const *num = &Rule->AllyParaDropNum;
            if (side == 1) { inf = &Rule->SovParaDropInf; num = &Rule->SovParaDropNum; }
            else if (side == 2) { inf = &Rule->YuriParaDropInf; num = &Rule->YuriParaDropNum; }
            for (int i = 0; i < inf->Count() && out.type_count < PLANE_TYPES; ++i) out.types[out.type_count++] = (*inf)[i];
            for (int i = 0; i < num->Count() && out.num_count < PLANE_TYPES; ++i) out.nums[out.num_count++] = (*num)[i];
        }
    }
    // the country's plane, else its side's (PDPLANE by default)
    if (get(country, "ParaDrop.Aircraft", text, sizeof text)) out.plane = aircraft_named(text);
    if (!out.plane && side_name[0]) {
        if (get(side_name, "ParaDrop.Aircraft", text, sizeof text)) out.plane = aircraft_named(text);
        else out.plane = aircraft_named("PDPLANE");
    }
    if (!out.plane) out.plane = aircraft_named("PDPLANE");
}

// SendPDPlane: one plane carrying all the types (vehicles too), from the house's edge.
void send_plane(HouseClass *house, CellClass *target, AircraftTypeClass const *plane_type, Load const &load)
{
    if (load.type_count != load.num_count || !load.num_count || !house || !plane_type || !target) return;
    ScenarioInit++;
    TechnoClass *plane = (TechnoClass *)plane_type->Create_One_Of(house);
    ScenarioInit--;
    if (!plane) return;
    plane->IsALoaner = true;
    int edge = house->Control.Edge;
    if (edge < 0 || edge > 3) edge = house->FUN_0050DA80();
    Cell spawn = Map.Calculated_Cell((SourceType)edge, CELL_NONE, CELL_NONE, SPEED_WINGED, true, MZONE_NORMAL);
    plane->QueueMission(MISSION_PARADROP_APPROACH, false);
    plane->Assign_Target(target);
    ScenarioInit++;
    Coord location(spawn);
    bool placed = plane->Unlimbo(location, DIR_N);
    ScenarioInit--;
    if (!placed) {
        delete plane;
        return;
    }
    int carried = 0;
    for (int i = 0; i < load.type_count; ++i) {
        TechnoTypeClass const *type = load.types[i];
        RTTIType rtti = type->Fetch_RTTI();
        if (rtti != RTTI_UNITTYPE && rtti != RTTI_INFANTRYTYPE) continue;
        for (int k = 0; k < load.nums[i]; ++k) {
            ObjectClass *passenger = type->Create_One_Of(house);
            if (!passenger) continue;
            passenger->Limbo();
            plane->Cargo.Attach((FootClass *)passenger);
            ++carried;
        }
    }
    if (plane->RTTI == RTTI_AIRCRAFT) ((AircraftClass *)plane)->Passenger = true;
    plane->Commence();
    SWLOG("ares: paradrop %s carrying %d from %s\n", plane_type->Name(), carried,
        ((AbstractTypeClass const *)house->Class)->Name());
}

void send_paradrop(SuperWeaponTypeClass const *type, SwExt const *ext, HouseClass *house, CellClass *target)
{
    HouseDrop fallback;
    house_paradrop(house, fallback);
    Drops const *drops[3] = {nullptr, nullptr, nullptr};
    if (ext && ext->para) {
        int country = house->Class ? HouseTypes.ID(house->Class) : -1;
        int side = house->Class ? house->Class->Side : -1;
        if (country >= 0 && country < COUNTRIES_MAX && ext->para->countries[country].count >= 0) drops[0] = &ext->para->countries[country];
        if (side >= 0 && side < SIDES_MAX && ext->para->sides[side].count >= 0) drops[1] = &ext->para->sides[side];
        if (ext->para->def.count >= 0) drops[2] = &ext->para->def;
    }
    int count = 1;   // no paradrop data: one plane of the house's own (Ares always has the data)
    for (int d = 0; d < 3; ++d) if (drops[d]) { count = drops[d]->count; break; }
    // the American paradrop's rules contents
    TechnoTypeClass const *amer_types[PLANE_TYPES]; int amer_nums[PLANE_TYPES];
    int amer_type_count = 0, amer_num_count = 0;
    for (int i = 0; i < Rule->AmerParaDropInf.Count() && amer_type_count < PLANE_TYPES; ++i) amer_types[amer_type_count++] = Rule->AmerParaDropInf[i];
    for (int i = 0; i < Rule->AmerParaDropNum.Count() && amer_num_count < PLANE_TYPES; ++i) amer_nums[amer_num_count++] = Rule->AmerParaDropNum[i];

    for (int i = 0; i < count; ++i) {
        Load load = {nullptr, nullptr, 0, 0};
        AircraftTypeClass const *plane = nullptr;
        // country, side, default: first this plane, then their first plane
        for (int j = 1; j >= 0; --j) {
            for (int d = 0; d < 3; ++d) {
                if (load_ok(load) && plane) break;
                int index = i * j;
                if (!drops[d] || drops[d]->count <= index) continue;
                Plane const &p = drops[d]->planes[index];
                if (!load_ok(load)) {
                    if (p.amer && amer_type_count && amer_num_count) {
                        load.types = amer_types; load.type_count = amer_type_count;
                        load.nums = amer_nums; load.num_count = amer_num_count;
                    } else if (p.type_count && p.num_count) {
                        load.types = p.types; load.type_count = p.type_count;
                        load.nums = p.nums; load.num_count = p.num_count;
                    }
                }
                if (!plane) plane = p.aircraft;
            }
        }
        if (!load_ok(load)) {
            load.types = fallback.types; load.type_count = fallback.type_count;
            load.nums = fallback.nums; load.num_count = fallback.num_count;
        }
        if (!plane) plane = fallback.plane;
        if (load_ok(load) && plane) send_plane(house, target, plane, load);
    }
    SWLOG("ares: [%s] paradrop of %d plane(s)\n", type->Name(), count);
}

// ---- Nuke ----

bool grants(BuildingClass const *b, int index)
{
    BuildingTypeClass const *c = b->Class;
    if (c->SuperWeapon == index || c->SuperWeapon2 == index || building_has_super(b, index)) return true;
    for (int k = 0; k < 3; ++k) {
        BuildingTypeClass const *u = b->Upgrades[k];
        if (u && (u->SuperWeapon == index || u->SuperWeapon2 == index || building_type_has_super(u, index))) return true;
    }
    return false;
}

void remember_nuke(BulletClass const *bullet, WeaponTypeClass const *weapon, SuperWeaponTypeClass const *type)
{
    if (!bullet) return;
    for (int i = 0; i < NUKES_MAX; ++i) {
        if (nukes[i].bullet == bullet) { nukes[i].weapon = weapon; nukes[i].type = type; return; }
    }
    NukeBullet &n = nukes[nuke_next];
    nuke_next = (nuke_next + 1) % NUKES_MAX;
    n.bullet = bullet; n.weapon = weapon; n.type = type;
}

NukeBullet *nuke_of(BulletClass const *bullet)
{
    if (!bullet) return nullptr;
    for (int i = 0; i < NUKES_MAX; ++i)
        if (nukes[i].bullet == bullet && nukes[i].weapon == bullet->WeaponType) return &nukes[i];
    return nullptr;
}

WeaponTypeClass *payload_of(SwExt const *ext)
{
    if (ext && ext->payload_set) return ext->payload;
    int i = WeaponTypeClass::From_Name("NukePayload");
    return (i >= 0 && i < Weapons.Count()) ? Weapons[i] : nullptr;
}

int payload_damage(SwExt const *ext, WeaponTypeClass const *payload)
{
    if (ext && ext->damage_set && ext->damage >= 0) return ext->damage;
    return payload ? payload->Attack : 0;
}

WarheadTypeClass const *payload_warhead(SwExt const *ext, WeaponTypeClass const *payload)
{
    if (ext && ext->warhead_set && ext->warhead) return ext->warhead;
    return payload ? payload->WarheadPtr : nullptr;
}

// ---- Lightning storm helpers ----

AnimList const *list_or(AnimList const &own, AnimList &tmp, TypeList<AnimTypeClass const *> const &rules)
{
    if (own.set) return &own;
    tmp.set = true;
    tmp.count = 0;
    for (int i = 0; i < rules.Count() && tmp.count < LIST_MAX; ++i) tmp.items[tmp.count++] = rules[i];
    return &tmp;
}

WarheadTypeClass const *storm_warhead(SwExt const *ext)
{
    return (ext && ext->warhead_set) ? ext->warhead : Rule->LightningWarhead;
}

int storm_damage(SwExt const *ext) { return (ext && ext->damage_set) ? ext->damage : Rule->LightningDamage; }

bool storm_print(SwExt const *ext) { return (ext && ext->print_set) ? ext->print : Rule->LightningPrintText; }

void message(char const *label)
{
    int scheme = PlayerPtr ? PlayerPtr->Scheme : 3;
    Session.Messages.Add_Message(NULL, 0, StringTable::LoadString(label, NULL, __FILE__, __LINE__), scheme,
        TextPrintType(0x4046), 150, false);
}
}  // namespace

// ---------------------------------------------------------------------------------------------------------
// Reading.

// SuperWeaponTypeClass::Read_INI's end (each type's LoadFromINI, and the shared keys this group uses).
void swtypes_read_super(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[512];
    SwExt &ext = *exts.find_or_make(&type);
    Kind kind = K_NONE;
    switch (type.Type) {
    case SUPER_PARA_DROP: case SUPER_AMER_PARA_DROP: kind = K_PARADROP; break;
    case SUPER_SPY_PLANE: kind = K_SPYPLANE; break;
    case SUPER_MULTI_MISSILE: kind = K_NUKE; break;
    case SUPER_LIGHTNING_STORM: kind = K_STORM; break;
    case SUPER_PSYCHIC_DOMINATOR: kind = K_DOMINATOR; break;
    case SUPER_FORCE_SHIELD: kind = K_PROTECT; break;
    case SUPER_GENETIC_CONVERTER: kind = K_GENETIC; break;
    default:
        if (ini.Get_String(section, "Type", "", text, sizeof text) && text[0]) {
            if (!strcasecmp(text, "DropPod")) kind = K_DROPPOD;
            else if (!strcasecmp(text, "Battery")) kind = K_BATTERY;
            else if (!strcasecmp(text, "UnitDelivery")) kind = K_DELIVERY;
        } else {
            kind = ext.kind;
        }
        break;
    }
    ext.kind = kind;

    // shared keys the payloads use
    if (ini.Get_String(section, "SW.Damage", "", text, sizeof text) && text[0]) {
        ext.damage_set = true;
        ext.damage = ini.Get_Int(section, "SW.Damage", 0);
    }
    if (ini.Get_String(section, "SW.Warhead", "", text, sizeof text) && text[0]) {
        ext.warhead_set = true;
        ext.warhead = is_none(text) ? nullptr : WarheadTypeClass::Find_Or_Make(text);
    }
    ext.deferment = ini.Get_Int(section, "SW.Deferment", ext.deferment);

    // Light.*
    ext.light = ini.Get_Bool(section, "Light.Enabled", ext.light);
    ext.ambient = ini.Get_Int(section, "Light.Ambient", ext.ambient);
    ext.red = ini.Get_Int(section, "Light.Red", ext.red);
    ext.green = ini.Get_Int(section, "Light.Green", ext.green);
    ext.blue = ini.Get_Int(section, "Light.Blue", ext.blue);

    switch (kind) {
    case K_PARADROP:
        read_paradrop(type, ext, ini);
        break;
    case K_SPYPLANE:
        ext.spy_count = ini.Get_Int(section, "SpyPlane.Count", ext.spy_count);
        if (ini.Get_String(section, "SpyPlane.Type", "", text, sizeof text) && text[0]) {
            int i = AircraftTypeClass::From_Name(text);
            if (i >= 0 && i < AircraftTypes.Count()) ext.spy_type = i;
        }
        if (ini.Get_String(section, "SpyPlane.Mission", "", text, sizeof text) && text[0]) {
            MissionType m = MissionClass::Mission_From_Name(text);
            if (m != MISSION_NONE) ext.spy_mission = m;
        }
        break;
    case K_NUKE:
        if (ini.Get_String(section, "Nuke.Payload", "", text, sizeof text) && text[0]) {
            ext.payload_set = true;
            ext.payload = is_none(text) ? nullptr : WeaponTypeClass::Find_Or_Make(text);
        }
        read_anim(ini, section, "Nuke.TakeOff", ext.takeoff);
        if (read_anim(ini, section, "Nuke.PsiWarning", ext.psi)) ext.psi_set = true;
        ext.silo = ini.Get_Bool(section, "Nuke.SiloLaunch", ext.silo);
        break;
    case K_STORM:
        ext.duration_set |= read_int(ini, section, "Lightning.Duration", ext.duration);
        ext.outage_set |= read_int(ini, section, "Lightning.RadarOutage", ext.outage);
        ext.hit_set |= read_int(ini, section, "Lightning.HitDelay", ext.hit_delay);
        ext.scatter_set |= read_int(ini, section, "Lightning.ScatterDelay", ext.scatter_delay);
        ext.scatter_count = ini.Get_Int(section, "Lightning.ScatterCount", ext.scatter_count);
        ext.separation_set |= read_int(ini, section, "Lightning.Separation", ext.separation);
        if (ini.Get_String(section, "Lightning.PrintText", "", text, sizeof text) && text[0]) {
            ext.print_set = true;
            ext.print = ini.Get_Bool(section, "Lightning.PrintText", false);
        }
        ext.ignore_rod = ini.Get_Bool(section, "Lightning.IgnoreLightningRod", ext.ignore_rod);
        ext.debris_min = ini.Get_Int(section, "Lightning.DebrisMin", ext.debris_min);
        ext.debris_max = ini.Get_Int(section, "Lightning.DebrisMax", ext.debris_max);
        ext.cloud_height = ini.Get_Int(section, "Lightning.CloudHeight", ext.cloud_height);
        if (read_anim(ini, section, "Lightning.BoltExplosion", ext.explosion)) ext.explosion_set = true;
        if (ini.Get_String(section, "Lightning.RadarOutageAffects", "", text, sizeof text) && text[0])
            ext.outage_affects = affects_named(text, ext.outage_affects);
        anim_list(ini, section, "Lightning.Clouds", ext.clouds);
        anim_list(ini, section, "Lightning.Bolts", ext.bolts);
        anim_list(ini, section, "Lightning.Debris", ext.debris);
        if (ini.Get_String(section, "Lightning.Sounds", "", text, sizeof text) && text[0]) {
            ext.sound_count = 0;
            ext.sounds_set = strcasecmp(text, "<default>") != 0;
            if (ext.sounds_set)
                for (char *name = strtok(text, ", \t"); name && ext.sound_count < LIST_MAX; name = strtok(NULL, ", \t")) {
                    if (is_none(name)) continue;
                    int voc = VocClass::FindIndex(name);
                    if (voc >= 0) ext.sounds[ext.sound_count++] = voc;
                }
        }
        break;
    case K_DOMINATOR:
        ext.first_height = ini.Get_Int(section, "Dominator.FirstAnimHeight", ext.first_height);
        ext.second_height = ini.Get_Int(section, "Dominator.SecondAnimHeight", ext.second_height);
        ext.first_set |= read_anim(ini, section, "Dominator.FirstAnim", ext.first);
        ext.second_set |= read_anim(ini, section, "Dominator.SecondAnim", ext.second);
        ext.control_set |= read_anim(ini, section, "Dominator.ControlAnim", ext.control);
        ext.percent_set |= read_int(ini, section, "Dominator.FireAtPercentage", ext.percent);
        ext.capture = ini.Get_Bool(section, "Dominator.Capture", ext.capture);
        ext.ripple = ini.Get_Bool(section, "Dominator.Ripple", ext.ripple);
        ext.capture_mc = ini.Get_Bool(section, "Dominator.CaptureMindControlled", ext.capture_mc);
        ext.capture_perma = ini.Get_Bool(section, "Dominator.CapturePermaMindControlled", ext.capture_perma);
        ext.capture_immune = ini.Get_Bool(section, "Dominator.CaptureImmuneToPsionics", ext.capture_immune);
        ext.permanent = ini.Get_Bool(section, "Dominator.PermanentCapture", ext.permanent);
        break;
    case K_PROTECT:
        ext.protect_duration_set |= read_int(ini, section, "Protect.Duration", ext.protect_duration);
        ext.protect_outage_set |= read_int(ini, section, "Protect.PowerOutage", ext.protect_outage);
        ext.protect_fade_set |= read_int(ini, section, "Protect.PlayFadeSoundTime", ext.protect_fade);
        break;
    case K_DROPPOD:
        ext.pod_min_set |= read_int(ini, section, "DropPod.Minimum", ext.pod_min);
        ext.pod_max_set |= read_int(ini, section, "DropPod.Maximum", ext.pod_max);
        ext.pod_veterancy = ini.Get_Float(section, "DropPod.Veterancy", ext.pod_veterancy);
        if (ini.Get_String(section, "DropPod.Types", "", text, sizeof text) && text[0])
            ext.pod_count = techno_list(text, ext.pods, LIST_MAX, false);
        break;
    case K_BATTERY:
        // SW_Battery::LoadFromINI: no target, a charge drain.
        type.Action = ACTION_NONE;
        type.UseChargeDrain = true;
        if (ini.Get_String(section, "Battery.Overpower", "", text, sizeof text) && text[0]) {
            ext.overpower_count = 0;
            for (char *name = strtok(text, ", \t"); name && ext.overpower_count < LIST_MAX; name = strtok(NULL, ", \t")) {
                int i = BuildingTypeClass::From_Name(name);
                if (i >= 0 && i < BuildingTypes.Count()) ext.overpower[ext.overpower_count++] = BuildingTypes[i];
            }
        }
        if (ini.Get_String(section, "Battery.KeepOnline", "", text, sizeof text) && text[0]) {
            ext.keep_online_count = 0;
            for (char *name = strtok(text, ", \t"); name && ext.keep_online_count < LIST_MAX; name = strtok(NULL, ", \t")) {
                int i = BuildingTypeClass::From_Name(name);
                if (i >= 0 && i < BuildingTypes.Count()) ext.keep_online[ext.keep_online_count++] = BuildingTypes[i];
            }
        }
        ext.battery_power = ini.Get_Int(section, "Battery.Power", ext.battery_power);
        SWLOG("ares: [%s] battery power %d, keeps %d online, overpowers %d\n", section, ext.battery_power,
            ext.keep_online_count, ext.overpower_count);
        break;
    case K_GENETIC:
        if (ini.Get_String(section, "Mutate.Explosion", "", text, sizeof text) && text[0]) {
            ext.mutate_explosion_set = true;
            ext.mutate_explosion = ini.Get_Bool(section, "Mutate.Explosion", false);
        }
        ext.mutate_ignore_cyborg = ini.Get_Bool(section, "Mutate.IgnoreCyborg", ext.mutate_ignore_cyborg);
        ext.mutate_ignore_not_human = ini.Get_Bool(section, "Mutate.IgnoreNotHuman", ext.mutate_ignore_not_human);
        ext.mutate_kill_natural = ini.Get_Bool(section, "Mutate.KillNatural", ext.mutate_kill_natural);
        break;
    case K_DELIVERY:
        if (ini.Get_String(section, "Deliver.Owner", "", text, sizeof text) && text[0]) {
            if (!strcasecmp(text, "civilian")) ext.deliver_owner = OWN_CIVILIAN;
            else if (!strcasecmp(text, "special")) ext.deliver_owner = OWN_SPECIAL;
            else if (!strcasecmp(text, "neutral")) ext.deliver_owner = OWN_NEUTRAL;
            else if (!strcasecmp(text, "random")) ext.deliver_owner = OWN_RANDOM;
            else ext.deliver_owner = OWN_DEFAULT;   // default, invoker, killer, victim: the firer
        }
        break;
    default:
        break;
    }
}

// SuperClass::Place, the genetic mutator's damage (Antares SW_GeneticMutator::Activate): Mutate.Explosion
// (default [General] MutateExplosion) hits the target with SW.Warhead (else MutateExplosionWarhead) for
// SW.Damage (10000); otherwise each infantry in SW.Range (default the 3x3 cells around the target) that
// SW.AffectsHouse/SW.AffectsTarget take, and that Mutate.IgnoreCyborg / Mutate.IgnoreNotHuman do not skip,
// takes its full strength in SW.Warhead (else MutateWarhead) damage, or C4Warhead when Natural=yes and
// Mutate.KillNatural=yes (dies, no mutant). false: not handled (the game's own code runs).
bool swtypes_mutate(SuperClass *super, Cell const &cell, Coord const &coord)
{
    SuperWeaponTypeClass const *type = super ? super->Class : nullptr;
    SwExt const *ext = type ? exts.find(type) : nullptr;
    if (!ext || ext->kind != K_GENETIC) return false;
    HouseClass *house = super->House;
    bool explosion = ext->mutate_explosion_set ? ext->mutate_explosion : Rule->MutateExplosion;
    WarheadTypeClass const *warhead = (ext->warhead_set && ext->warhead) ? ext->warhead
        : (explosion ? Rule->MutateExplosionWarhead : Rule->MutateWarhead);
    int damage = ext->damage_set ? ext->damage : 10000;
    if (explosion) {
        SWLOG("ares: [%s] mutate explosion %d %s at %d,%d\n", type->Name(), damage, warhead ? warhead->Name() : "-", cell.X, cell.Y);
        Explosion_Damage(coord, damage, NULL, warhead, false, house);
        return true;
    }
    float width = 3.0f;
    int height = 3;
    if (!super_range(type, width, height)) { width = 3.0f; height = 3; }
    enum { MOST = 512 };
    InfantryClass *items[MOST];
    int count = 0;
    // for_each_in_rect_or_range: a width x height rectangle centred on the target, or (height <= 0) the cells
    // within `width` cells of it
    int const range = (int)width;
    int const w = height > 0 ? (int)width : 2 * range + 1, h = height > 0 ? height : 2 * range + 1;
    Cell const topleft(cell.X - w / 2, cell.Y - h / 2);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            Cell const at(topleft.X + x, topleft.Y + y);
            if (!Map.In_Radar(at)) continue;
            if (height <= 0) {
                int dx = at.X - cell.X, dy = at.Y - cell.Y;
                if ((double)(dx * dx + dy * dy) > (double)width * width) continue;
            }
            CellClass &c = Map[at];
            for (int pass = 0; pass < 2; ++pass) {
                for (ObjectClass *o = pass ? c.BridgeOccupierPtr : c.OccupierPtr; o; o = o->Next) {
                    if (o->Fetch_RTTI() != RTTI_INFANTRY || count >= MOST) continue;
                    bool seen = false;
                    for (int i = 0; i < count; ++i) if (items[i] == o) seen = true;
                    if (!seen) items[count++] = (InfantryClass *)o;
                }
            }
        }
    }
    int hit = 0;
    for (int i = 0; i < count; ++i) {
        InfantryClass *inf = items[i];
        if (!inf->IsActive || inf->IsInLimbo || inf->Strength <= 0) continue;
        if (!super_techno_affected(type, house, inf)) continue;
        InfantryTypeClass const *itype = inf->Class;
        if (itype->IsCyborg && ext->mutate_ignore_cyborg) continue;
        if (itype->NotHuman && ext->mutate_ignore_not_human) continue;
        bool kill = itype->Natural && ext->mutate_kill_natural;
        int strength = itype->MaxStrength;
        inf->Take_Damage(strength, 0, kill ? Rule->C4Warhead : warhead, NULL, true, false, house);
        ++hit;
        SWLOG("ares: [%s] mutates %s%s\n", type->Name(), itype->Name(), kill ? " (killed: Natural)" : "");
    }
    SWLOG("ares: [%s] mutator hit %d of %d infantry\n", type->Name(), hit, count);
    return true;
}

void swtypes_super_removed(AbstractTypeClass const *type)
{
    if (type == (AbstractTypeClass const *)storm_type) storm_type = nullptr;
    if (type == (AbstractTypeClass const *)dom_type) dom_type = nullptr;
    if (type == (AbstractTypeClass const *)nuke_type) nuke_type = nullptr;
    for (int i = 0; i < NUKES_MAX; ++i) if ((AbstractTypeClass const *)nukes[i].type == type) nukes[i].bullet = nullptr;
    exts.remove(type);
}

// TechnoTypeClass::Read_INI (buildings): LightningRod.Modifier.
void swtypes_read_techno(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char text[32];
    if (!ini.Get_String(type.Name(), "LightningRod.Modifier", "", text, sizeof text) || !text[0]) return;
    RodExt &r = *rods.find_or_make(&type);
    r.modifier = ini.Get_Float(type.Name(), "LightningRod.Modifier", r.modifier);
}

void swtypes_techno_removed(AbstractTypeClass const *type) { rods.remove(type); }

// [General]: DropPodTypes, DropPodMinimum, DropPodMaximum, DropPodTrailer (Antares RulesExt).
// Read from RuleINI when first needed (as ares_country.cpp does); swtypes_clear() reads them again.
void swtypes_read_rules(CCINIClass &ini)
{
    char text[512];
    rules_read = true;
    rule_pod_count = 0; rule_pod_min = rule_pod_max = 0; trailer_set = false; trailer = nullptr;
    if (ini.Get_String("General", "DropPodTypes", "", text, sizeof text) && text[0])
        rule_pod_count = techno_list(text, rule_pods, LIST_MAX, false);
    rule_pod_min = ini.Get_Int("General", "DropPodMinimum", rule_pod_min);
    rule_pod_max = ini.Get_Int("General", "DropPodMaximum", rule_pod_max);
    if (ini.Get_String("General", "DropPodTrailer", "", text, sizeof text) && text[0]) {
        trailer_set = true;
        trailer = anim_named(text);
    }
}

// A new game or a loaded one: no storm, dominator or nuke of a superweapon carries over (swtypes_load puts
// back what a save has).
void swtypes_clear()
{
    storm_type = dom_type = nuke_type = nullptr;
    rules_read = false;
    memset(nukes, 0, sizeof nukes);
    nuke_next = 0;
}

// ---- the saved game (ares_save.cpp; Ares's CurrentLightningStorm, CurrentPsyDom, CurrentNukeType and the
// bullets' NukeSW)

int swtypes_save(SaveOut &out)
{
    out.type(ST_SUPER, storm_type);
    out.type(ST_SUPER, dom_type);
    out.type(ST_SUPER, nuke_type);
    int count = 0;
    for (int i = 0; i < NUKES_MAX; ++i) {
        NukeBullet const &n = nukes[i];
        if (n.bullet && n.type && Bullets.ID((BulletClass *)n.bullet) >= 0 && n.bullet->WeaponType == n.weapon) ++count;
    }
    out.i32(count);
    for (int i = 0; i < NUKES_MAX; ++i) {
        NukeBullet const &n = nukes[i];
        if (!(n.bullet && n.type && Bullets.ID((BulletClass *)n.bullet) >= 0 && n.bullet->WeaponType == n.weapon)) continue;
        out.bullet(n.bullet);
        out.type(ST_WEAPON, n.weapon);
        out.type(ST_SUPER, n.type);
    }
    return count;
}

int swtypes_load(SaveIn &in)
{
    storm_type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
    dom_type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
    nuke_type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
    int restored = (storm_type != nullptr) + (dom_type != nullptr) + (nuke_type != nullptr);
    int count = in.i32();
    for (int i = 0; i < count && in.ok; ++i) {
        BulletClass *bullet = in.bullet();
        WeaponTypeClass const *weapon = (WeaponTypeClass const *)in.type(ST_WEAPON);
        SuperWeaponTypeClass const *type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
        if (!bullet || !type || !in.ok || bullet->WeaponType != weapon) continue;
        remember_nuke(bullet, weapon, type);
        ++restored;
        SWLOG("ares: [%s] nuke bullet %s in flight again\n", type->Name(), bullet->Class->Name());
    }
    return restored;
}

// ---------------------------------------------------------------------------------------------------------
// Launches (SuperClass::Launch's cases).

// SUPER_PARA_DROP / SUPER_AMER_PARA_DROP (Antares SW_ParaDrop::Activate).
bool swtypes_paradrop(SuperClass &super, Cell const &cell)
{
    SwExt const *ext = exts.find(super.Class);
    CellClass *target = &Map[cell];
    if (!target || target == &InvalidCell) return true;
    if (target->Is_Tile_Water()) {
        Cell nearby = Map.Nearby_Location(cell, SPEED_FOOT, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, false, true);
        if (nearby != CELL_NONE) {
            CellClass *other = &Map[nearby];
            if (other && other != &InvalidCell && !other->Is_Tile_Water()) target = other;
        }
    }
    send_paradrop(super.Class, ext, super.House, target);
    return true;
}

// SUPER_SPY_PLANE (Antares SW_SpyPlane::Activate): all planes at once.
bool swtypes_spyplane(SuperClass &super, Cell const &cell)
{
    SwExt const *ext = exts.find(super.Class);
    int plane = ext && ext->spy_type >= 0 ? ext->spy_type : AircraftTypeClass::From_Name("SPYP");
    int count = ext ? ext->spy_count : 1;
    MissionType mission = ext ? ext->spy_mission : MISSION_SPYPLANE_APPROACH;
    if (plane >= 0 && count > 0) Create_Spy_Planes(super.House, plane, count, mission, &Map[cell], NULL);
    SWLOG("ares: [%s] %d spy plane(s) %s, mission %d\n", super.Class->Name(), count,
        plane >= 0 ? AircraftTypes[plane]->Name() : "?", (int)mission);
    return true;
}

// SUPER_MULTI_MISSILE (Antares SW_NuclearMissile::Activate): from a silo granting this superweapon, else (or
// with Nuke.SiloLaunch=no) the payload falls straight onto the target. True: Ares handled it.
bool swtypes_nuke_launch(SuperClass &super, Cell const &cell)
{
    SwExt const *ext = exts.find(super.Class);
    int index = SuperWeaponTypes.ID(super.Class);
    bool silo = ext ? ext->silo : true;
    BuildingClass *site = nullptr;
    if ((!super.IsPresent || !super.IsOneTime) && silo) {
        for (int i = 0; i < Buildings.Count() && !site; ++i) {
            BuildingClass *b = Buildings[i];
            if (!b || b->House != super.House || !b->IsActive || b->IsInLimbo || b->Strength <= 0) continue;
            if (!b->Class->IsNukeSilo || !b->IsPowerOnline()) continue;
            if (grants(b, index)) site = b;
        }
    }
    Coord target = Map[cell].Center_Coord();
    if (Map[cell].IsUnderBridge) target.Z += BRIDGE_LEPTON_HEIGHT;
    bool fired = false;
    if (site) {
        site->LastSuperWeaponIndex = index;     // the silo fires this superweapon's WeaponType
        site->QueueMission(MISSION_MISSILE, false);
        site->Commence();
        super.House->NukeDest = cell;
        fired = true;
        SWLOG("ares: [%s] launched from silo %s\n", super.Class->Name(), site->Class->Name());
    } else if (WeaponTypeClass *payload = payload_of(ext)) {
        if (BulletTypeClass const *btype = payload->Bullet) {
            CellClass *cellptr = &Map[cell];
            BulletClass *bullet = Create_Bullet(btype, cellptr, NULL, payload_damage(ext, payload),
                payload_warhead(ext, payload), payload->MaxSpeed, payload->IsBright);
            if (bullet) {
                bullet->Set_Weapon_Type(payload);
                AnimTypeClass const *psi = ext && ext->psi_set ? ext->psi : anim_named("PSIWARN");
                if (psi) HouseClass::PsiWarn(super.House, cellptr, bullet, psi->Name());
                remember_nuke(bullet, payload, super.Class);
                Coord high = target;
                high.Z += 20000;
                TVelocity3D<double> velocity(Dir256(DIR_N), Dir256(DIR_N), -100.0);
                bullet->Unlimbo(high, velocity);
                fired = true;
                SWLOG("ares: [%s] payload %s dropped at %d,%d\n", super.Class->Name(), payload->Name(), cell.X, cell.Y);
            }
        }
    }
    if (fired) VocClass::PlayIndexAtPos(Rule->DigSound, target, 0);
    return true;
}

// Do_MISSION_MISSILE: the silo's psychic warning (Nuke.PsiWarning; NULL: none).
char const *swtypes_nuke_psiwarn(int index)
{
    if (index < 0 || index >= SuperWeaponTypes.Count()) return "PSIWARN";
    SwExt const *ext = exts.find(SuperWeaponTypes[index]);
    if (!ext || !ext->psi_set) return "PSIWARN";
    return ext->psi ? ext->psi->Name() : NULL;
}

// Do_MISSION_MISSILE: the missile took off; its take-off animation (Nuke.TakeOff) and remember the superweapon.
AnimTypeClass const *swtypes_nuke_takeoff(BuildingClass const *silo, BulletClass const *bullet)
{
    int index = silo->LastSuperWeaponIndex;
    if (index < 0 || index >= SuperWeaponTypes.Count()) return Rule->NukeTakeOff;
    SuperWeaponTypeClass const *type = SuperWeaponTypes[index];
    if (bullet) remember_nuke(bullet, bullet->WeaponType, type);
    SwExt const *ext = exts.find(type);
    return ext && ext->takeoff ? ext->takeoff : Rule->NukeTakeOff;
}

// BulletClass::NukeMaker (Antares BulletClass_NukeMaker): the superweapon's payload (NULL: the game's).
WeaponTypeClass *swtypes_nuke_payload(BulletClass const *carrier, int &damage, WarheadTypeClass const *&warhead)
{
    NukeBullet *n = nuke_of(carrier);
    if (!n) return NULL;
    SwExt const *ext = exts.find(n->type);
    WeaponTypeClass *payload = payload_of(ext);
    if (!payload) return NULL;
    damage = payload_damage(ext, payload);
    warhead = payload_warhead(ext, payload);
    SWLOG("ares: [%s] NukeMaker payload %s (%d)\n", n->type->Name(), payload->Name(), damage);
    return payload;
}

// The downward missile carries the superweapon on (BulletClass_NukeMaker_PropagateSW).
void swtypes_nuke_propagate(BulletClass const *carrier, BulletClass const *payload)
{
    NukeBullet *n = nuke_of(carrier);
    if (n && payload) remember_nuke(payload, payload->WeaponType, n->type);
}

// The NUKE warhead's flash (BulletClass_Update_NukeBall): none when the superweapon has Light.Enabled=no, its
// Light.* colours otherwise.
void swtypes_nuke_flash(BulletClass const *bullet)
{
    NukeBullet *n = nuke_of(bullet);
    nuke_type = n ? n->type : nullptr;
    SwExt const *ext = nuke_type ? exts.find(nuke_type) : nullptr;
    if (ext && !ext->light) return;
    FUN_0053AB70();
    if (ext) FUN_0053C280();
}

// SUPER_LIGHTNING_STORM (Antares SW_LightningStorm::Activate).
bool swtypes_storm_launch(SuperClass &super, Cell const &cell)
{
    SwExt const *ext = exts.find(super.Class);
    storm_type = super.Class;
    int duration = ext && ext->duration_set ? ext->duration : Rule->LightningStormDuration;
    int deferment = ext && ext->deferment >= 0 ? ext->deferment : Rule->LightningDeferment;
    SWLOG("ares: [%s] lightning storm at %d,%d for %d after %d\n", super.Class->Name(), cell.X, cell.Y, duration, deferment);
    IonStormClass::Ion_Storm_Begin(duration, deferment, cell, super.House);
    return true;
}

// IonStormClass::Ion_Storm_Begin rewritten (Antares LightningStorm_Start); false: no superweapon's storm.
bool swtypes_storm_begin(int duration, int deferment, Cell cell, HouseClass *owner)
{
    if (!storm_type) return false;
    SwExt const *ext = exts.find(storm_type);
    if (cell == DAT_00A9F9F8) {
        while (!Map.In_Radar(cell)) {
            cell.X = (short)Scen->RandomNumber(0, Map.MapRect.Width);
            cell.Y = (short)Scen->RandomNumber(0, Map.MapRect.Height);
        }
    }
    LightningStorm::Coords = cell;
    LightningStorm::Owner = owner;
    if (LightningStorm::Active) return true;
    if (deferment) {
        if (!LightningStorm::Deferment || LightningStorm::Deferment >= deferment) LightningStorm::Deferment = deferment;
        LightningStorm::Duration = duration;
        return true;
    }
    LightningStorm::Duration = duration;
    LightningStorm::StartTime = Unsorted::CurrentFrame;
    LightningStorm::Active = true;
    int outage = ext && ext->outage_set ? ext->outage : Rule->LightningStormDuration;
    int affects = ext ? ext->outage_affects : AFFECT_ENEMIES;
    if (outage > 0) {
        for (int i = 0; i < Houses.Count(); ++i) {
            HouseClass *house = Houses[i];
            if (house && !house->IsDefeated && house_affected(owner, house, affects)) house->Create_Radar_Outage(outage);
        }
    }
    if (PlayerPtr) PlayerPtr->RecalcRadar = true;
    FUN_0053C280();
    if (storm_print(ext)) message("TXT_LIGHTNING_STORM");
    if (Rule->StormSound != -1) VocClass::PlayGlobal(Rule->StormSound, 1.0f, 0x2000);
    RadarEventClass::Create(RADAREVENT_SUPERWEAPON_ACTIVATED, cell);
    Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
    return true;
}

// IonStormClass::AI after its clouds' book keeping (Antares LightningStorm_Update); false: the game's.
bool swtypes_storm_update()
{
    if (!storm_type) return false;
    SwExt const *ext = exts.find(storm_type);
    int frame = Unsorted::CurrentFrame;
    if (!LightningStorm::Active || LightningStorm::TimeToEnd) {
        if (LightningStorm::Deferment > 0) {
            --LightningStorm::Deferment;
            if (LightningStorm::Deferment) {
                if (LightningStorm::Deferment % 225 == 0 && storm_print(ext)) message("TXT_LIGHTNING_STORM_APPROACHING");
            } else {
                IonStormClass::Ion_Storm_Begin(LightningStorm::Duration, 0, LightningStorm::Coords, LightningStorm::Owner);
            }
        }
        return true;
    }
    int duration = LightningStorm::Duration;
    if (duration != -1 && duration + LightningStorm::StartTime < frame) {
        LightningStorm::TimeToEnd = true;
        return true;
    }
    Cell const coords = LightningStorm::Coords;
    int hit = ext && ext->hit_set ? ext->hit_delay : Rule->LightningHitDelay;
    if (hit > 0 && frame % hit == 0) IonStormClass::Lightning_Bolt(coords);
    int scatter = ext && ext->scatter_set ? ext->scatter_delay : Rule->LightningScatterDelay;
    if (scatter > 0 && frame % scatter == 0 && Map.In_Radar(coords)) {
        int width = Rule->LightningCellSpread;    // SW.Range is not read here: the rules' square spread
        int separation = ext && ext->separation_set ? ext->separation : Rule->LightningSeparation;
        int tries = ext ? ext->scatter_count : 1;
        for (int k = tries; k > 0 && width > 0; --k) {
            Cell c = coords;
            c.X += (short)Scen->RandomNumber(-width / 2, width / 2);
            c.Y += (short)Scen->RandomNumber(-width / 2, width / 2);
            if (!Map.In_Radar(c)) continue;
            bool found = false;
            if (!(ext && ext->ignore_rod)) {
                // a lightning rod draws the bolt (naively: on the cell, or the nearest one in it)
                CellClass &cell = Map[c];
                BuildingClass *b = cell.Cell_Building();
                if (b && b->Class->IsLightningRod) {
                    found = true;
                } else if (TechnoClass *t = cell.Cell_Techno(Point2D(0, 0), false, b)) {
                    if (t->Fetch_RTTI() == RTTI_BUILDING && ((BuildingClass *)t)->Class->IsLightningRod) {
                        c = t->Center_Coord().As_Cell();
                        found = true;
                    }
                }
            }
            if (!found && separation > 0) {
                bool blocked = false;
                for (int i = 0; i < LightningStorm::CloudsPresent.Count() && !blocked; ++i) {
                    Cell cc = LightningStorm::CloudsPresent[i]->Center_Coord().As_Cell();
                    int dx = cc.X - c.X; if (dx < 0) dx = -dx;
                    int dy = cc.Y - c.Y; if (dy < 0) dy = -dy;
                    if (dx + dy < separation) blocked = true;
                }
                if (blocked) continue;
            }
            IonStormClass::Lightning_Bolt(c);
            break;
        }
    }
    return true;
}

// IonStormClass::Lightning_Bolt (Antares LightningStorm_Strike): the cloud.
bool swtypes_storm_cloud(Cell const &cell)
{
    if (!storm_type) return false;
    SwExt *ext = exts.find(storm_type);
    CellClass &cellptr = Map[cell];
    Coord coord = cellptr.Center_Coord();
    if (cellptr.IsUnderBridge) coord.Z += BRIDGE_LEPTON_HEIGHT;
    AnimList tmp;
    AnimList const *clouds = list_or(ext ? ext->clouds : tmp, tmp, Rule->WeatherConClouds);
    if (!clouds->count) return true;
    AnimTypeClass const *type = clouds->items[Scen->RandomNumber(0, clouds->count - 1)];
    int height = ext ? ext->cloud_height : -1;
    if (height < 0) {
        AnimList tmp2;
        AnimList const *bolts = list_or(ext ? ext->bolts : tmp2, tmp2, Rule->WeatherConBolts);
        if (bolts->count && bolts->items[0]->Get_Image_Data()) {
            int half = ((short const *)bolts->items[0]->Get_Image_Data())[2] / 2;
            height = FUN_006D2120(half);
            if (ext) ext->cloud_height = height;
        } else {
            height = 0;
        }
    }
    coord.Z += height;
    AnimClass *anim = new AnimClass(type, coord, 0, 1, ShapeFlags_Type(0x600), 0, false);
    if (anim) {
        LightningStorm::CloudsManifesting.Add(anim);
        LightningStorm::CloudsPresent.Add(anim);
    }
    return true;
}

// FUN_0053A300, the bolt striking (Antares LightningStorm_Strike2).
bool swtypes_storm_strike(Coord const &at)
{
    if (!storm_type) return false;
    SwExt const *ext = exts.find(storm_type);
    CellClass &cellptr = Map[at];
    Coord coord = cellptr.Center_Coord();
    if (cellptr.IsUnderBridge) coord.Z += BRIDGE_LEPTON_HEIGHT;
    if (coord == COORD_NONE) return true;
    AnimList tmp;
    AnimList const *bolts = list_or(ext ? ext->bolts : tmp, tmp, Rule->WeatherConBolts);
    if (bolts->count) {
        AnimClass *bolt = new AnimClass(bolts->items[Scen->RandomNumber(0, bolts->count - 1)], coord, 0, 1,
            ShapeFlags_Type(0x600), 0, false);
        if (bolt) LightningStorm::BoltsPresent.Add(bolt);
    }
    if (ext && ext->sounds_set) {
        if (ext->sound_count) VocClass::PlayAt(ext->sounds[Scen->RandomNumber(0, ext->sound_count - 1)], coord, NULL);
    } else if (Rule->LightningSounds.Count() > 0) {
        VocClass::PlayAt(Rule->LightningSounds[Scen->RandomNumber(0, Rule->LightningSounds.Count() - 1)], coord, NULL);
    }
    bool debris = false;
    BuildingClass *building = cellptr.Cell_Building();
    TechnoClass *object = cellptr.Cell_Techno(Point2D(0, 0), false, NULL);
    bool infantry = object && object->Fetch_RTTI() == RTTI_INFANTRY;
    if (!building && !object) {
        switch (cellptr.Land_Type()) {
        case LAND_ROAD: case LAND_ROCK: case LAND_WALL: case LAND_WEEDS: debris = true; break;
        default: break;
        }
    }
    int damage = storm_damage(ext);
    if (!(ext && ext->ignore_rod) && object && object->Fetch_RTTI() == RTTI_BUILDING) {
        BuildingTypeClass const *btype = ((BuildingClass *)object)->Class;
        if (btype->IsLightningRod) {
            RodExt const *rod = rods.find(btype);
            int d = (int)(damage * (rod ? rod->modifier : 1.0));
            damage = d > 0 ? d : 0;
        }
    }
    if (damage) {
        WarheadTypeClass const *warhead = storm_warhead(ext);
        if (warhead) {
            Combat_Lighting(coord, damage, warhead, false, 0);
            Explosion_Damage(coord, damage, NULL, warhead, true, LightningStorm::Owner);
            AnimTypeClass const *anim = ext && ext->explosion_set ? ext->explosion : Rule->WeatherConBoltExplosion;
            if (!anim) anim = Combat_Anim(damage, warhead, cellptr.Land_Type(), coord);
            if (anim) new AnimClass(anim, coord);
        }
    }
    if (object != cellptr.Cell_Techno(Point2D(0, 0), false, NULL)) debris = true;
    AnimList tmp2;
    AnimList const *pieces = list_or(ext ? ext->debris : tmp2, tmp2, Rule->MetallicDebris);
    if (pieces->count && !infantry && debris) {
        int lo = ext ? ext->debris_min : 2, hi = ext ? ext->debris_max : 4;
        int count = hi > lo ? Scen->RandomNumber(lo, hi) : lo;
        for (int i = 0; i < count; ++i) new AnimClass(pieces->items[Scen->RandomNumber(0, pieces->count - 1)], coord);
    }
    return true;
}

// FUN_0053A0B0: the storm is over.
void swtypes_storm_end() { storm_type = nullptr; }

// SUPER_PSYCHIC_DOMINATOR (Antares SW_PsychicDominator::Activate, the state machine's first step): the first
// animation at Dominator.FirstAnimHeight. False: the game's (no animation to wait on).
bool swtypes_dominator_launch(SuperClass &super, Cell const &cell)
{
    SwExt const *ext = exts.find(super.Class);
    AnimTypeClass const *first = ext && ext->first_set ? ext->first : Rule->DominatorFirstAnim;
    if (!first) return false;
    dom_type = super.Class;
    PsyDom::Coords = cell;
    PsyDom::Owner = super.House;
    Coord coord = Map[cell].Center_Coord();
    coord.Z += ext ? ext->first_height : 750;
    PsyDom::Anim = new AnimClass(first, coord, 0, 1, ShapeFlags_Type(0x600), 0, false);
    PsyDom::Status = 1;
    Scen->AmbientChangeTimer = 1;
    FUN_0053C280();
    SWLOG("ares: [%s] dominator at %d,%d (%s)\n", super.Class->Name(), cell.X, cell.Y, first->Name());
    return true;
}

// The dominator's update: when its first animation fires (Dominator.FireAtPercentage).
int swtypes_dominator_percentage(int rules)
{
    SwExt const *ext = dom_type ? exts.find(dom_type) : nullptr;
    return ext && ext->percent_set ? ext->percent : rules;
}

// FUN_0053B080, PsyDom::Fire rewritten (Antares PsyDom_Fire); false: the game's.
bool swtypes_dominator_fire()
{
    if (!dom_type) return false;
    SwExt const *ext = exts.find(dom_type);
    HouseClass *firer = PsyDom::Owner;
    Cell cell = PsyDom::Coords;
    Coord coord = Map[cell].Center_Coord();
    if (!ext || ext->ripple) {
        IonBlastClass *blast = new IonBlastClass(coord);
        if (blast) blast->DisableIonBeam = 1;
    }
    AnimTypeClass const *second = ext && ext->second_set ? ext->second : Rule->DominatorSecondAnim;
    if (!second) second = Rule->DominatorSecondAnim;   // the update waits on this animation
    PsyDom::Anim = nullptr;
    if (second) {
        Coord at = coord;
        at.Z += ext ? ext->second_height : 0;
        PsyDom::Anim = new AnimClass(second, at, 0, 1, ShapeFlags_Type(0x600), 0, false);
    }
    int damage = ext && ext->damage_set ? ext->damage : Rule->DominatorDamage;
    WarheadTypeClass const *warhead = ext && ext->warhead_set ? ext->warhead : Rule->DominatorWarhead;
    if (damage > 0 && warhead) Explosion_Damage(coord, damage, NULL, warhead, true, firer);
    int captured = 0;
    if (!ext || ext->capture) {
        DynamicVectorClass<TechnoClass *> minions;
        int range = Rule->DominatorCaptureRange;    // SW.Range is not read here
        int count = DAT_007ED3D0[range < 10 ? (range < 0 ? 0 : range) : 10];
        for (int n = 0; n < count; ++n) {
            Cell c = Unsorted::CellSpreadTable[n] + cell;
            if (!Map.In_Radar(c)) continue;
            for (ObjectClass *o = Map[c].Cell_Occupier(); o; o = o->Next) {
                TechnoClass *techno = As_Techno(o);
                if (!techno) continue;
                RTTIType rtti = techno->Fetch_RTTI();
                if (rtti != RTTI_INFANTRY && rtti != RTTI_UNIT) continue;   // SW.AffectsTarget: infantry, units
                TechnoTypeClass const *ttype = techno->Techno_Type_Class();
                if (techno->IsIronCurtained() || ttype->BalloonHover || techno->In_Air()) continue;
                if (techno->MindControlledBy && !(ext ? ext->capture_mc : true)) continue;
                if (techno->MindControlledByAUnit && !techno->MindControlledBy && !(ext ? ext->capture_perma : true)) continue;
                if (ttype->ImmuneToPsionics && !(ext ? ext->capture_immune : false)) continue;
                if (techno->MindControlledBy) techno->MindControlledBy->CaptureManager->FreeUnit(techno);
                techno->Captured(firer, true);
                techno->MindControlledByAUnit = ext ? ext->permanent : true;
                if (techno->MindControlRingAnim) {
                    techno->MindControlRingAnim->Delete_Me();
                    techno->MindControlRingAnim = NULL;
                }
                AnimTypeClass const *ring = ext && ext->control_set ? ext->control : Rule->PermaControlledAnimationType;
                if (ring) {
                    Coord at = techno->Center_Coord();
                    at.Z += ttype->MindControlRingOffset;
                    AnimClass *anim = new AnimClass(ring, at, 0, 1, ShapeFlags_Type(0x600), 0, false);
                    techno->MindControlRingAnim = anim;
                    if (anim) anim->Attach_To(techno);
                }
                minions.Add(techno);
                ++captured;
            }
        }
        if (firer && !firer->FUN_0050B730()) {
            for (int i = minions.Count() - 1; i >= 0; --i) minions[i]->QueueMission(MISSION_HUNT, false);
        }
    }
    SWLOG("ares: [%s] dominator fired at %d,%d, %d captured\n", dom_type->Name(), cell.X, cell.Y, captured);
    return true;
}

// The dominator's light has faded: over.
void swtypes_dominator_end() { dom_type = nullptr; }

// SUPER_FORCE_SHIELD: Protect.Duration, Protect.PlayFadeSoundTime, Protect.PowerOutage (Antares SW_Protect).
int swtypes_protect_duration(SuperWeaponTypeClass const *type)
{
    SwExt const *ext = exts.find(type);
    return ext && ext->protect_duration_set ? ext->protect_duration : Rule->ForceShieldDuration;
}

int swtypes_protect_fade(SuperWeaponTypeClass const *type)
{
    SwExt const *ext = exts.find(type);
    int fade = ext && ext->protect_fade_set ? ext->protect_fade : Rule->ForceShieldPlayFadeSoundTime;
    return swtypes_protect_duration(type) - fade;
}

int swtypes_protect_outage(SuperWeaponTypeClass const *type)
{
    SwExt const *ext = exts.find(type);
    return ext && ext->protect_outage_set ? ext->protect_outage : Rule->ForceShieldBlackoutDuration;
}

// The Ares types without a vanilla code path, from ares_super.cpp's effect(): true when handled here.
//   DropPod (Antares SW_DropPod::Activate); Battery (its effect is the drain state, see below).
bool swtypes_effect(SuperWeaponTypeClass const *type, HouseClass *house, Cell const &cell)
{
    if (firestorm_effect(type, house)) return true;
    SwExt const *ext = exts.find(type);
    if (!ext) return false;
    if (ext->kind == K_BATTERY) {
        SWLOG("ares: [%s] battery on for %s\n", type->Name(), ((AbstractTypeClass const *)house->Class)->Name());
        house->RecalcPower = true;
        return true;
    }
    if (ext->kind != K_DROPPOD) return false;
    if (!rules_read && RuleINI) swtypes_read_rules(*RuleINI);
    TechnoTypeClass const *const *types = ext->pod_count ? ext->pods : rule_pods;
    int type_count = ext->pod_count ? ext->pod_count : rule_pod_count;
    int lo = ext->pod_min_set ? ext->pod_min : rule_pod_min;
    int hi = ext->pod_max_set ? ext->pod_max : rule_pod_max;
    double veterancy = ext->pod_veterancy < Rule->VeteranCap ? ext->pod_veterancy : Rule->VeteranCap;
    if (!type_count) {
        SWLOG("ares: [%s] drop pod has no types\n", type->Name());
        return true;
    }
    int count = Scen->RandomNumber(lo, hi);
    Cell at = cell;
    int placed = 0;
    for (int i = 3 * count; i && count > 0; --i) {
        TechnoTypeClass const *t = types[Scen->RandomNumber(0, type_count - 1)];
        if (t->Fetch_RTTI() == RTTI_BUILDINGTYPE) break;
        FootClass *foot = (FootClass *)t->Create_One_Of(house);
        if (!foot) continue;
        if (veterancy > foot->Veterancy.Experience) foot->Veterancy.Experience = (float)veterancy;
        Cell spot = Map.Nearby_Location(at, SPEED_WHEEL, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, false, false);
        CellClass *spotptr = &Map[spot];
        Coord coord = spotptr->Center_Coord();
        // TechnoExt::CreateWithDroppod
        if (spot != CELL_NONE && foot->Can_Enter_Cell(spotptr, FACING_NONE, -1, NULL, false) == MOVE_OK) {
            foot->Link_DropPod();
            Coord ground = coord;
            ground.Z = 0;
            foot->PositionCoord = ground;
            foot->Assign_Destination(spotptr, true);
            foot->Locomotion->Move_To(coord);
            if (!foot->IsInLimbo) {
                foot->QueueMission(MISSION_GUARD, false);
                foot->Commence();
                ++placed;
                if (!--count) break;
            }
        }
        // the next one next to this one
        int rnd = Scen->RandomNumber(0, 7);
        for (int j = 0; j < 8; ++j) {
            CellClass const &n = spotptr->Adjacent_Cell(FacingType((j + rnd) & 7));
            if (foot->Can_Enter_Cell(&n, FACING_NONE, -1, NULL, true) == MOVE_OK) {
                at = n.CellID;
                break;
            }
        }
        if (foot->IsInLimbo) delete foot;
    }
    SWLOG("ares: [%s] drop pods: %d landed at %d,%d\n", type->Name(), placed, cell.X, cell.Y);
    return true;
}

// BuildingClass::AI after its overpowerers (Antares BuildingClass_Update_Battery): a building in an active
// battery's Battery.Overpower is overpowered. A battery is active while its charge drains.
bool swtypes_battery_overpowered(BuildingClass const *building)
{
    HouseClass const *house = building->House;
    if (!house) return false;
    for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
        SuperClass const *super = house->SuperWeapon[i];
        if (!super || !super->IsPresent || super->ChargeDrainState != SuperClass::FIRESTORM_ON) continue;
        SwExt const *ext = exts.find(super->Class);
        if (!ext || ext->kind != K_BATTERY) continue;
        for (int k = 0; k < ext->overpower_count; ++k) if (ext->overpower[k] == building->Class) return true;
    }
    return false;
}

// The house's active batteries (Antares HouseExt BatteriesActive): each drains its charge.
template <typename F> static void each_active_battery(HouseClass const *house, F f)
{
    if (!house) return;
    for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
        SuperClass const *super = house->SuperWeapon[i];
        if (!super || !super->IsPresent || super->ChargeDrainState != SuperClass::FIRESTORM_ON) continue;
        SwExt const *ext = exts.find(super->Class);
        if (ext && ext->kind == K_BATTERY) f(*ext);
    }
}

// BuildingClass::IsPowerOnline (Antares BuildingClass_IsPowerOnline_KeepOnline 0x4555D5): a building in an
// active battery's Battery.KeepOnline needs no overpowerers to stay online when switched off or low on power.
bool swtypes_battery_keeps_online(BuildingClass const *building)
{
    bool kept = false;
    each_active_battery(building->House, [&](SwExt const &ext) {
        for (int k = 0; k < ext.keep_online_count; ++k) if (ext.keep_online[k] == building->Class) kept = true;
    });
    return kept;
}

// HouseClass::Recalc_Power_Drain (Antares HouseClass_UpdatePower_Auxiliary 0x508C7F): the active batteries'
// Battery.Power is where the house's output (or, negative, its drain) starts.
int swtypes_battery_power(HouseClass const *house)
{
    int power = 0;
    each_active_battery(house, [&](SwExt const &ext) { power += ext.battery_power; });
    return power;
}

// A battery switched off (ares_firestorm.cpp's deactivation sites): the house's power is counted again.
void swtypes_battery_off(SuperClass &super)
{
    SwExt const *ext = super.Class ? exts.find(super.Class) : nullptr;
    if (!ext || ext->kind != K_BATTERY || !super.House) return;
    super.House->RecalcPower = true;
    SWLOG("ares: [%s] battery off for %s\n", super.Class->Name(), ((AbstractTypeClass const *)super.House->Class)->Name());
}

// UnitDelivery's owner (Deliver.Owner; HouseExt::GetHouseKind without random).
HouseClass *swtypes_deliver_owner(SuperWeaponTypeClass const *type, HouseClass *house)
{
    SwExt const *ext = exts.find(type);
    if (!ext) return house;
    HouseClass *owner = house;
    switch (ext->deliver_owner) {
    case OWN_CIVILIAN: {
        owner = nullptr;
        for (int i = 0; i < Houses.Count() && !owner; ++i) {
            HouseClass *h = Houses[i];
            int side = h && h->Class ? h->Class->Side : -1;
            if (side >= 0 && side < Sides.Count() && !strcasecmp(Sides[side]->Name(), "Civilian")) owner = h;
        }
        break;
    }
    case OWN_SPECIAL: owner = house_of_type("Special"); break;
    case OWN_NEUTRAL: owner = house_of_type("Neutral"); break;
    default: break;
    }
    return owner ? owner : house;
}

// DropPodLocomotionClass::Process: the trailer every 6 frames, weapon or not (Antares #DropPodTrailer).
void swtypes_droppod_trailer(Coord const &coord)
{
    if (Unsorted::CurrentFrame % 6) return;
    if (!rules_read && RuleINI) swtypes_read_rules(*RuleINI);
    AnimTypeClass const *anim = trailer_set ? trailer : anim_named("SMOKEY");
    if (anim) new AnimClass(anim, coord);
}

// ScenarioClass::UpdateLighting rewritten (Antares ScenarioClass_UpdateLighting, SWTypeExt::GetLightingColor):
// the running superweapon's Light.* over the scenario's nuke, ion and dominator lighting.
bool swtypes_light_update()
{
    int ambient, red, green, blue;
    bool has = true;
    SuperWeaponTypeClass const *type = nullptr;
    if (NukeFlash::Status == 1 || DAT_00A9FAB0 != 0) {
        ambient = Scen->NukeAmbient;
        red = Scen->NukeLighting.RedTint; green = Scen->NukeLighting.GreenTint; blue = Scen->NukeLighting.BlueTint;
        type = nuke_type;
    } else if (LightningStorm::Active) {
        ambient = Scen->IonAmbientLight;
        red = Scen->IonLighting.RedTint; green = Scen->IonLighting.GreenTint; blue = Scen->IonLighting.BlueTint;
        type = storm_type;
    } else if (PsyDom::Status != 0 && PsyDom::Status != 5) {
        ambient = Scen->DominatorAmbient;
        red = Scen->DominatorLighting.RedTint; green = Scen->DominatorLighting.GreenTint; blue = Scen->DominatorLighting.BlueTint;
        type = dom_type;
    } else {
        ambient = Scen->AmbientLight;
        red = green = blue = -1;
        has = false;
    }
    red *= 10; green *= 10; blue *= 10;
    if (SwExt const *ext = type ? exts.find(type) : nullptr) {
        if (ext->light) {
            if (ext->ambient >= 0) ambient = ext->ambient;
            if (ext->red >= 0) red = ext->red * 10;
            if (ext->green >= 0) green = ext->green * 10;
            if (ext->blue >= 0) blue = ext->blue * 10;
            has = true;
        } else {
            has = false;
        }
    }
    if (has) {
        Scen->DesiredAmbientLight = ambient;
        FUN_0053AD00(red, green, blue, true);
    } else {
        Scen->DesiredAmbientLight = Scen->AmbientLight;
        FUN_0053AD00(-1, -1, -1, false);
    }
    return true;
}
}  // namespace ares
