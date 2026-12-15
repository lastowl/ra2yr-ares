// SPDX-License-Identifier: BSD-4-Clause
// Ares's building keys, alternative prerequisites and some AI rules in the native Yuri's Revenge
// (ares/README.md): ported from Antares (vendor/antares/src/Ext/BuildingType/Body.cpp LoadFromINIFile,
// Ext/Building/Hooks.Firewall.cpp IsPassable hooks, Misc/TrajectoryHelper.cpp, Ext/Bullet/Hooks.cpp,
// Ext/Techno/Hooks.Firing.cpp, Ext/Building/Body.cpp ProduceCashDisplay, Ext/Techno/Body.cpp DisplayValue,
// Misc/FlyingStrings.cpp, Ext/Building/Hooks.Sell.cpp, Ext/Techno/Hooks.Dock.cpp, Ext/TechnoType/Body.cpp
// prerequisites, Ext/House/Body.cpp RequirementsMet/PrerequisitesMet/PrerequisitesListed,
// Enum/Prerequisites.cpp, Ext/House/Hooks.Queue.cpp, Ext/Rules/Body.cpp, Misc/SWTypes/ChronoSphere.cpp),
// Copyright (c) 2008+, All Ares Contributors.
//   [BuildingType]
//   IsPassable=yes          infantry and vehicles move through it (an open gate, a mine field).
//   SolidHeight=<n>         (rules, or art for Ares <= 0.9) a projectile with SubjectToBuildings=yes that
//                           passes the building lower than n cells (256 leptons each; negative: the art
//                           Height=) hits it; 0 (default): the building never stops projectiles.
//   SolidLevel=<n>          (default 1) a unit fires through an enemy building that stops its projectile
//                           only when the projectile's SolidLevel is at least this.
//   ProduceCashDisplay=yes  the money ProduceCashAmount/ProduceCashStartup pays rises as "+$n" over it.
//   UnitSell=yes|no         a unit docked on it can be sold (default: UnitRepair=).
//   DockUnloadCell=x,y      (art) the cell, from its top left, where a harvester unloads (default 3,1).
//   [TechnoType]
//   Unsellable=yes          (units and aircraft; [General] UnitsUnsellable= is the default) not sold
//                           even on a UnitSell= dock.
//   Prerequisite.Lists=n, Prerequisite.List1..n=  more prerequisite lists: owning everything of any one
//                           list (Prerequisite= is list 0) is enough.
//   Prerequisite.RequiredTheaters=LUNAR,...  buildable only in these theaters.
//   [GlobalControls] AllowParallelAIQueues=no: an AI house builds one thing per factory kind (buildings,
//                           infantry, vehicles, ships, aircraft) at a time, in one factory.
//   [SuperWeaponType] SW.PostDependent=<SW>: a ChronoSphere's player warp is that Type=ChronoWarp
//                           superweapon (else the first Type=ChronoWarp one).
// Projectile obstacles: with Ares on, TrajectoryHelper (FindFirstObstacle, FindFirstImpenetrableObstacle,
// GetObstacle) is Ares's: cliffs, walls and SubjectToBuildings buildings, the firer and its target excepted.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "_map.h"
#include "map.h"
#include "cell.h"
#include "conquer.h"
#include "scenario.h"
#include "theater.h"
#include "object.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "unit.h"
#include "unittype.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "house.h"
#include "houstype.h"
#include "factory.h"
#include "suprtype.h"
#include "weapon.h"
#include "warhead.h"
#include "trajhelp.h"
#include "dialog.h"
#include "dsurface.h"
#include "tactical.h"
#include "_tactica.h"
#include "_rect.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ext_map.h"
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum { LISTS_MAX = 8, LIST_ITEMS_MAX = 24, LOG_MAX = 6 };

struct PrereqList {
    int items[LIST_ITEMS_MAX];
    int count;
};

struct BuildExt {
    // BuildingType
    bool is_passable = false;
    int solid_height = 0;
    int solid_level = 1;
    bool cash_display = false;
    int unit_sell = -1;            // -1: UnitRepair=
    bool dock_set = false;
    int dock_x = 3, dock_y = 1;
    // TechnoType
    int unsellable = -1;           // -1: [General] UnitsUnsellable=
    int list_count = 0;            // lists 1..list_count (list 0 is the game's Prerequisite=)
    PrereqList lists[LISTS_MAX];
    PrereqList negative;   // Prerequisite.Negative
    unsigned theaters = ~0u;
    BuildExt() { memset(lists, 0, sizeof lists); memset(&negative, 0, sizeof negative); }
    bool any() const
    {
        return is_passable || solid_height || solid_level != 1 || cash_display || unit_sell >= 0 || dock_set ||
               unsellable >= 0 || list_count > 0 || theaters != ~0u || negative.count > 0;
    }
};
ExtMap<AbstractTypeClass, BuildExt> types;

struct SuperExt {
    char post_dependent[32];
};
ExtMap<AbstractTypeClass, SuperExt> supers;

// [GlobalControls] / [General]
bool parallel_ai_queues = true;
bool units_unsellable = false;

// The factory a house's AI builds each kind in (AllowParallelAIQueues=no).
enum { Q_BUILDING, Q_INFANTRY, Q_VEHICLE, Q_NAVY, Q_AIRCRAFT, Q_COUNT };
struct Queues {
    BuildingClass *factory[Q_COUNT];
    Queues() { memset(factory, 0, sizeof factory); }
};
ExtMap<HouseClass, Queues> queues;

// Flying "+$n" strings (Antares Misc/FlyingStrings).
enum { STRINGS_MAX = 64 };
struct Flying {
    Coord at;
    int remaining;
    int color;
    wchar_t text[16];
};
Flying strings[STRINGS_MAX];
int string_count = 0;

int log_count = 0;
void say(char const *format, ...)
{
    if (!getenv("RA2_NATIVE_ARES_LOG") || log_count >= 40) return;
    ++log_count;
    va_list args;
    va_start(args, format);
    fprintf(stderr, "ares: ");
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
}

BuildExt const *ext_of(AbstractTypeClass const *type) { return type ? types.find(type) : nullptr; }

// One name of a prerequisite list: POWER..PROC (-1..-6), a building, or a [GenericPrerequisites] group (-7
// and below); false when it is none of them.
bool prereq_code(CCINIClass const &ini, char const *name, int &code)
{
    static char const *const groups[] = {"POWER", "FACTORY", "BARRACKS", "RADAR", "TECH", "PROC"};
    for (int i = 0; i < 6; ++i)
        if (!strcmpi(name, groups[i])) { code = -1 - i; return true; }
    int building = BuildingTypeClass::From_Name(name);
    if (building >= 0) { code = building; return true; }
    code = generic_prereq_code(ini, name);
    return code != 0;
}

// Prereqs::Parse: the list of a key; not strtok, generic_prereq_code uses it.
void read_list(CCINIClass &ini, char const *section, char const *key, PrereqList &list)
{
    char text[512];
    if (!ini.Get_String(section, key, "", text, sizeof text)) return;
    list.count = 0;
    char *p = text;
    while (*p) {
        char *end = strchr(p, ',');
        if (end) *end = 0;
        while (*p == ' ' || *p == '\t') ++p;
        size_t n = strlen(p);
        while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\t')) p[--n] = 0;
        if (n) {
            int code = 0;
            if (!prereq_code(ini, p, code)) {
                fprintf(stderr, "ares: [%s] %s: no building or prerequisite group %s\n", section, key, p);
            } else if (list.count < LIST_ITEMS_MAX) {
                list.items[list.count++] = code;
            }
        }
        if (!end) break;
        p = end + 1;
    }
}

bool owns_any_of(HouseClass *house, TypeList<int> const &list)
{
    for (int i = 0; i < list.Count(); ++i)
        if (list[i] >= 0 && house->ABQuantity.Value(list[i]) > 0) return true;
    return false;
}

// Prereqs::HouseOwnsSpecific: an upgrade counts when one of the house's buildings it powers up has it.
bool owns_specific(HouseClass *house, int index)
{
    if (index < 0 || index >= BuildingTypes.Count()) return false;
    BuildingTypeClass const *type = BuildingTypes[index];
    if (type->PowersUpBuilding[0]) {
        int core = BuildingTypeClass::From_Name(type->PowersUpBuilding);
        if (core < 0 || house->ABQuantity.Value(core) < 1) return false;
        for (int i = 0; i < Buildings.Count(); ++i) {
            BuildingClass const *b = Buildings[i];
            if (!b || b->House != house || b->Class != BuildingTypes[core]) continue;
            for (int k = 0; k < BUILDING_UPGRADE_MAX; ++k)
                if (b->Upgrades[k] == type) return true;
        }
        return false;
    }
    return house->ABQuantity.Value(index) > 0;
}

// Prereqs::HouseOwnsPrereq.
bool owns(HouseClass *house, int code)
{
    switch (code) {
        case -1: return owns_any_of(house, Rule->PrerequisitePower);
        case -2: return owns_any_of(house, Rule->PrerequisiteFactory);
        case -3: return owns_any_of(house, Rule->PrerequisiteBarracks);
        case -4: return owns_any_of(house, Rule->PrerequisiteRadar);
        case -5: return owns_any_of(house, Rule->PrerequisiteTech);
        case -6:
            if (owns_any_of(house, Rule->PrerequisiteProc)) return true;
            return Rule->PrerequisiteProcAlternate && house->AUQuantity.Value(Rule->PrerequisiteProcAlternate->HeapID) > 0;
        default:
            if (code < -6) return house_owns_generic(house, code);
            return owns_specific(house, code);
    }
}

bool listed_in(TypeList<BuildingTypeClass const *> const &group, DynamicVectorClass<BuildingTypeClass const *> &owned, int count)
{
    for (int k = 0; k < group.Count(); ++k)
        for (int j = 0; j < count; ++j)
            if (owned[j] == group[k]) return true;
    return false;
}

// Prereqs::ListContainsPrereq (the AI's base planning).
bool listed(int code, DynamicVectorClass<BuildingTypeClass const *> &owned, int count)
{
    switch (code) {
        case -1: return listed_in(Rule->BuildPower, owned, count);
        case -2: return listed_in(Rule->BuildWeapons, owned, count);
        case -3: return listed_in(Rule->BuildBarracks, owned, count);
        case -4: return listed_in(Rule->BuildRadar, owned, count);
        case -5: return listed_in(Rule->BuildTech, owned, count);
        case -6: return listed_in(Rule->BuildRefinery, owned, count);
        default:
            if (code < -6) return list_has_generic(code, owned, count);
            if (code >= BuildingTypes.Count()) return false;
            for (int j = 0; j < count; ++j)
                if (owned[j] == BuildingTypes[code]) return true;
            return false;
    }
}

int queue_of_factory(BuildingTypeClass const *type)
{
    switch (type->ToBuild) {
        case RTTI_BUILDINGTYPE: return Q_BUILDING;
        case RTTI_INFANTRYTYPE: return Q_INFANTRY;
        case RTTI_UNITTYPE: return type->Naval ? Q_NAVY : Q_VEHICLE;
        case RTTI_AIRCRAFTTYPE: return Q_AIRCRAFT;
        default: return -1;
    }
}

int queue_of_product(TechnoClass const *product)
{
    switch (product->Fetch_RTTI()) {
        case RTTI_BUILDING: return Q_BUILDING;
        case RTTI_INFANTRY: return Q_INFANTRY;
        case RTTI_UNIT: return product->Techno_Type_Class()->Naval ? Q_NAVY : Q_VEHICLE;
        case RTTI_AIRCRAFT: return Q_AIRCRAFT;
        default: return -1;
    }
}

// The building a holder pointer names is still that house's factory of that kind (Ares drops the pointer
// when the building goes; here it is checked against the live buildings instead).
bool holder_valid(BuildingClass const *b, HouseClass const *house, int queue)
{
    for (int i = 0; i < Buildings.Count(); ++i) {
        if (Buildings[i] != b) continue;
        return b->House == house && b->Class && queue_of_factory(b->Class) == queue;
    }
    return false;
}

// AresTrajectoryHelper::IsBuildingHit.
bool building_hit(AbstractClass const *source, AbstractClass const *target, Coord const &at, HouseClass const *owner)
{
    BuildingClass *b = Map[at].Cell_Building();
    if (!b) return false;
    // the firer's and the target's own building are never in the way
    if ((AbstractClass const *)b == source || (AbstractClass const *)b == target) return false;
    // [CombatDamage] AlliedSolidTransparency= is not ported (Ares's default: no; Mental Omega does not set it)
    if (b->Class->IsGate && b->Is_Gate_Open()) return false;
    BuildExt const *e = ext_of(b->Class);
    int height = e ? e->solid_height : 0;
    if (!height) return false;
    if (height < 0) height = b->Class->ZHeight;
    return at.Z <= Map.Get_Height_GL(at) + height * 256;
}
}  // namespace

// TechnoTypeClass::Read_INI's end (Antares BuildingTypeExt/TechnoTypeExt LoadFromINIFile). A key not in this
// INI keeps what an earlier one gave.
void buildings_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    BuildExt const *had = types.find(&type);
    BuildExt e = had ? *had : BuildExt();
    char text[256];

    if (type.Fetch_RTTI() == RTTI_BUILDINGTYPE) {
        BuildingTypeClass const &b = (BuildingTypeClass const &)type;
        e.is_passable = ini.Get_Bool(section, "IsPassable", e.is_passable);
        char const *art = b.Graphic_Name();
        if (art && art[0]) {
            // kept for Ares <= 0.9: the art INI, then the rules
            e.solid_height = ArtINI.Get_Int(art, "SolidHeight", e.solid_height);
            if (ArtINI.Get_String(art, "DockUnloadCell", "", text, sizeof text) && text[0]) {
                int x = 0, y = 0;
                if (sscanf(text, "%d,%d", &x, &y) == 2) {
                    e.dock_set = true;
                    e.dock_x = x;
                    e.dock_y = y;
                }
            }
        }
        e.solid_height = ini.Get_Int(section, "SolidHeight", e.solid_height);
        e.solid_level = ini.Get_Int(section, "SolidLevel", e.solid_level);
        e.cash_display = ini.Get_Bool(section, "ProduceCashDisplay", e.cash_display);
        if (ini.Is_Present(section, "UnitSell")) e.unit_sell = ini.Get_Bool(section, "UnitSell", false) ? 1 : 0;
    } else if (ini.Is_Present(section, "Unsellable")) {
        e.unsellable = ini.Get_Bool(section, "Unsellable", false) ? 1 : 0;
    }

    // Prerequisite.Lists: the count of lists past list 0 (Ares: at least the ones it has)
    int lists = ini.Get_Int(section, "Prerequisite.Lists", e.list_count);
    if (lists < 0) lists = 0;
    if (lists > LISTS_MAX) {
        fprintf(stderr, "ares: [%s] Prerequisite.Lists=%d: only %d kept\n", section, lists, LISTS_MAX);
        lists = LISTS_MAX;
    }
    for (int i = e.list_count; i < lists; ++i) e.lists[i].count = 0;
    e.list_count = lists;
    for (int i = 1; i <= e.list_count; ++i) {
        char key[32];
        snprintf(key, sizeof key, "Prerequisite.List%d", i);
        read_list(ini, section, key, e.lists[i - 1]);
    }

    if (ini.Is_Present(section, "Prerequisite.Negative")) read_list(ini, section, "Prerequisite.Negative", e.negative);

    if (ini.Get_String(section, "Prerequisite.RequiredTheaters", "", text, sizeof text)) {
        e.theaters = 0;
        for (char *p = text; p && *p;) {
            char *end = strchr(p, ',');
            if (end) *end = 0;
            while (*p == ' ') ++p;
            size_t n = strlen(p);
            while (n > 0 && p[n - 1] == ' ') p[--n] = 0;
            if (n) {
                TheaterType t = Theater_From_Name(p);
                if (t != THEATER_NONE) e.theaters |= 1u << t;
                else fprintf(stderr, "ares: [%s] Prerequisite.RequiredTheaters: no theater %s\n", section, p);
            }
            p = end ? end + 1 : nullptr;
        }
    }

    if (e.any()) {
        *types.find_or_make(&type) = e;
        if (e.list_count) say("[%s] %d prerequisite lists", section, e.list_count + 1);
        if (e.theaters != ~0u) say("[%s] Prerequisite.RequiredTheaters", section);
    } else {
        types.remove(&type);
    }
}

void buildings_type_removed(AbstractTypeClass const *type) { types.remove(type); supers.remove(type); }

// SuperWeaponTypeClass::Read_INI's end: SW.PostDependent.
void buildings_read_super(SuperWeaponTypeClass const &type, CCINIClass &ini)
{
    char text[64];
    if (!ini.Get_String(type.Name(), "SW.PostDependent", "", text, sizeof text)) return;
    SuperExt &e = *supers.find_or_make(&type);
    strncpy(e.post_dependent, text, sizeof e.post_dependent - 1);
    e.post_dependent[sizeof e.post_dependent - 1] = 0;
}

// The rules' [GlobalControls] and [General] (RulesClass::Objects, and again after a load): also the start of a
// game, when the AI queue holders and the flying strings of the last one are dropped.
void buildings_read_rules(CCINIClass &ini)
{
    // a key the INI does not have keeps its value (RulesClass::Objects also reads the map's INI)
    parallel_ai_queues = ini.Get_Bool("GlobalControls", "AllowParallelAIQueues", parallel_ai_queues);
    units_unsellable = ini.Get_Bool("General", "UnitsUnsellable", units_unsellable);
    buildings_clear();
    if (!parallel_ai_queues) say("[GlobalControls] AllowParallelAIQueues=no");
}

void buildings_clear()
{
    queues.clear();
    string_count = 0;
}

// The saved game's AllowParallelAIQueues=no holders (ares_save.cpp; Antares HouseExt Factory_*); the flying
// strings are only shown a moment and are not kept.
int buildings_save(SaveOut &out)
{
    int entries = 0;
    queues.each([&](HouseClass const *, Queues *) { ++entries; });
    out.i32(entries);
    queues.each([&](HouseClass const *house, Queues *q) {
        out.house(house);
        for (int i = 0; i < Q_COUNT; ++i)
            out.techno(q->factory[i] && holder_valid(q->factory[i], house, i) ? q->factory[i] : NULL);
    });
    return entries;
}

int buildings_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int n = 0; n < entries && in.ok; ++n) {
        HouseClass *house = in.house();
        BuildingClass *factory[Q_COUNT];
        for (int i = 0; i < Q_COUNT; ++i) {
            TechnoClass *techno = in.techno();
            factory[i] = techno && techno->Fetch_RTTI() == RTTI_BUILDING ? (BuildingClass *)techno : NULL;
        }
        if (!house || !in.ok) continue;
        Queues &q = *queues.find_or_make(house);
        for (int i = 0; i < Q_COUNT; ++i) q.factory[i] = factory[i];
        ++restored;
    }
    return restored;
}

// ---- IsPassable (Antares hooks 0x51BD4C InfantryClass::AI, 0x51C4C8 InfantryClass::Can_Enter_Cell,
// 0x73F7B0 UnitClass::Can_Enter_Cell): the building is no obstacle.
bool building_is_passable(BuildingClass const *building)
{
    if (!building || !building->Class) return false;
    BuildExt const *e = ext_of(building->Class);
    if (!e || !e->is_passable) return false;
    static int logged = 0;
    if (logged < LOG_MAX) { ++logged; say("[%s] IsPassable: walked through", building->Class->Name()); }
    return true;
}

// ---- Projectile obstacles (Antares Misc/TrajectoryHelper.cpp).
bool buildings_subject_to_buildings(BulletTypeClass const *type) { return type && bullet_subject_to_buildings(type); }

CellClass *buildings_get_obstacle(CellClass const *source_cell, CellClass const *target_cell, AbstractClass const *source,
                                  AbstractClass const *target, CellClass const *bullet_cell, Coord const &at,
                                  BulletTypeClass const *type, HouseClass const *owner)
{
    CellClass *cur = &Map[at];
    bool hit = (type->SubjectToCliffs && TrajectoryHelper::IsCliffHit(source_cell, bullet_cell, cur)) ||
               (type->SubjectToWalls && TrajectoryHelper::IsWallHit(source_cell, cur, target_cell, owner));
    if (!hit && bullet_subject_to_buildings(type) && building_hit(source, target, at, owner)) {
        hit = true;
        static int logged = 0;
        BuildingClass *b = cur->Cell_Building();
        if (logged < LOG_MAX && b) { ++logged; say("[%s] SolidHeight: stopped a %s projectile", b->Class->Name(), type->Name()); }
    }
    return hit ? cur : nullptr;
}

CellClass *buildings_find_first_obstacle(Coord const &from, Coord const &to, AbstractClass const *source,
                                         AbstractClass const *target, BulletTypeClass const *type, HouseClass const *owner)
{
    if (!type || !(type->SubjectToCliffs || type->SubjectToWalls || bullet_subject_to_buildings(type))) return nullptr;
    Cell tcell = to.As_Cell();
    Cell scell = from.As_Cell();
    CellClass *target_cell = &Map[tcell];
    CellClass *source_cell = &Map[scell];
    int dx = abs(scell.X - tcell.X);
    int dy = abs(scell.Y - tcell.Y);
    int steps = dx > dy ? dx : dy;
    Coord step(0, 0, 0);
    if (steps) {
        double f = 1.0 / steps;
        step = Coord((int)((to.X - from.X) * f), (int)((to.Y - from.Y) * f), (int)((to.Z - from.Z) * f));
    }
    Coord cur = from;
    CellClass *cur_cell = source_cell;
    for (int i = 0; i < steps; ++i) {
        if (CellClass *cell = buildings_get_obstacle(source_cell, target_cell, source, target, cur_cell, cur, type, owner))
            return cell;
        cur_cell = &Map[cur];
        cur = Coord(cur.X + step.X, cur.Y + step.Y, cur.Z + step.Z);
    }
    return nullptr;
}

CellClass *buildings_find_first_impenetrable(Coord const &from, Coord const &to, AbstractClass const *source,
                                             AbstractClass const *target, WeaponTypeClass const *weapon, HouseClass const *owner)
{
    if (!weapon || !weapon->Bullet) return nullptr;
    BulletTypeClass const *bullet = weapon->Bullet;
    CellClass *cell = buildings_find_first_obstacle(from, to, source, target, bullet, owner);
    if (!cell) return nullptr;
    if (cell->Has_Wall_Or_Gate()) {
        if (weapon->WarheadPtr && weapon->WarheadPtr->IsWallDestroyer) return nullptr;
    } else if (BuildingClass *b = cell->Cell_Building()) {
        // only enemy buildings are fired through, and only by a projectile at least as solid
        if (owner && !owner->Is_Ally((ObjectClass const *)b)) {
            BuildExt const *e = ext_of(b->Class);
            if (bullet_solid_level(bullet) >= (e ? e->solid_level : 1)) return nullptr;
        }
    }
    return cell;
}

// ---- ProduceCashDisplay (Antares BuildingExt::ProduceCashDisplay, TechnoExt::DisplayValue, FlyingStrings).
// Produce_Cash and the capture's startup money: "+$n" (green) or "-$n" (red) over the building. Ares sums the
// money of a frame and shows it at most every [AudioVisual] DisplayCreditsDelay= (0.02 minutes); the payouts
// here are ProduceCashDelay= apart (100 frames in Mental Omega), so it is shown at once.
void buildings_cash_display(BuildingClass const *building, int amount)
{
    if (!amount || !building || !building->Class) return;
    BuildExt const *e = ext_of(building->Class);
    if (!e || !e->cash_display) return;
    Coord at = building->Center_Coord();
    if (Map.Is_Shrouded(at)) return;
    if (building->Visual_Character(false, PlayerPtr) == VISUAL_HIDDEN) return;
    at.Z += 104 * building->Class->ZHeight;
    if (string_count >= STRINGS_MAX) return;
    Flying &f = strings[string_count++];
    f.at = at;
    f.remaining = 5 + 70;
    f.color = amount > 0 ? DSurface::Build_Hicolor_Pixel(0, 255, 0) : DSurface::Build_Hicolor_Pixel(255, 0, 0);
    char text[16];
    snprintf(text, sizeof text, "%c$%d", amount > 0 ? '+' : '-', abs(amount));
    int i = 0;
    for (; text[i] && i < 15; ++i) f.text[i] = (wchar_t)(unsigned char)text[i];
    f.text[i] = 0;
    static int logged = 0;
    if (logged < LOG_MAX) { ++logged; say("[%s] ProduceCashDisplay: %s", building->Class->Name(), text); }
}

// Tactical::Render, the foreground pass (Antares TacticalClass_Draw_FlyingStrings 0x6D4684): each string
// stays six frames, then rises a pixel a frame.
void buildings_draw_strings()
{
    if (!string_count || !TacticalMap) return;
    for (int i = 0; i < string_count; ++i) {
        Flying &f = strings[i];
        Point2D pixel;
        if (TacticalMap->Coord_To_Pixel(f.at, pixel)) {
            if (f.remaining < 70) pixel.Y += f.remaining - 70;
            pixel.Y += TacticalRect.Y;
            Simple_Text_Print_Wide(f.text, DSurface::Temp, &TacticalRect, &pixel, (unsigned)f.color, 0,
                                   TextPrintType(TPF_CENTER), 1);
        }
    }
    int kept = 0;
    for (int i = 0; i < string_count; ++i)
        if (--strings[i].remaining >= 0) strings[kept++] = strings[i];
    string_count = kept;
}

// ---- UnitSell (Antares FootClass_CanBeSold_SellUnit 0x4D9EBD): FootClass::Can_Demolish's dock test.
bool buildings_unit_sellable(FootClass const *unit, BuildingClass const *dock)
{
    if (!unit || !dock || !dock->Class) return false;
    BuildExt const *d = ext_of(dock->Class);
    bool sell = d && d->unit_sell >= 0 ? d->unit_sell != 0 : dock->Class->IsCanUnitRepair;
    if (!sell) return false;
    BuildExt const *u = ext_of(unit->Techno_Type_Class());
    bool unsellable = u && u->unsellable >= 0 ? u->unsellable != 0 : units_unsellable;
    return !unsellable;
}

// ---- DockUnloadCell (Antares Ext/Techno/Hooks.Dock.cpp).
// BuildingClass::Receive_Message (0x43CA80): where the harvester is sent to unload, from the building's cell.
Cell buildings_dock_unload_offset(BuildingClass const *building)
{
    BuildExt const *e = building ? ext_of(building->Class) : nullptr;
    if (e && e->dock_set) return Cell(e->dock_x, e->dock_y);
    return Cell(3, 1);
}

// UnitClass::Do_MISSION_UNLOAD (0x73E013, 0x73E17F, 0x73E2BF) and Assign_Destination (0x741BDB): the refinery
// the unit is docked to when it stands on its unload cell (the game: the building west of the unit).
BuildingClass *buildings_dock_unload_building(UnitClass const *unit)
{
    if (!unit || !unit->HasAnyLink()) return nullptr;
    TechnoClass *link = unit->FUN_0065AD40(0);
    if (!link || link->Fetch_RTTI() != RTTI_BUILDING) return nullptr;
    BuildingClass *building = (BuildingClass *)link;
    Cell offset = buildings_dock_unload_offset(building);
    Cell dock = building->Get_Cell();
    Cell cell = unit->Get_Cell();
    if (cell.X != dock.X + offset.X || cell.Y != dock.Y + offset.Y) return nullptr;
    return building;
}

// ---- Prerequisites (Antares HouseExt::RequirementsMet, PrerequisitesMet, PrerequisitesListed).
// HouseClass::Can_Build, first of all: Prerequisite.RequiredTheaters.
bool buildings_theater_allowed(TechnoTypeClass const *type)
{
    BuildExt const *e = ext_of(type);
    if (!e || e->theaters == ~0u || !Scen) return true;
    int theater = Scen->Theater;
    bool ok = theater >= 0 && theater < 32 && (e->theaters & (1u << theater));
    static int logged = 0;
    if (!ok && logged < LOG_MAX) { ++logged; say("[%s] Prerequisite.RequiredTheaters: not in this theater", type->Name()); }
    return ok;
}

// HouseClass::Can_Build (Antares RequirementsMet): forbidden while the house owns any of Prerequisite.Negative.
bool buildings_negative_met(HouseClass const *house, TechnoTypeClass const *type)
{
    BuildExt const *e = ext_of(type);
    if (!e || !e->negative.count || !house) return true;
    for (int i = 0; i < e->negative.count; ++i)
        if (owns((HouseClass *)house, e->negative.items[i])) return false;
    return true;
}

// HouseClass::Can_Build, a human house, before the game's Prerequisite= list: one of Prerequisite.List1..n
// that the house owns all of is enough.
bool buildings_prereq_lists_met(HouseClass const *house, TechnoTypeClass const *type)
{
    BuildExt const *e = ext_of(type);
    if (!e || !e->list_count || !house) return false;
    for (int l = 0; l < e->list_count; ++l) {
        PrereqList const &list = e->lists[l];
        bool all = true;
        for (int i = 0; i < list.count && all; ++i)
            if (!owns((HouseClass *)house, list.items[i])) all = false;
        if (all) {
            static int logged = 0;
            if (logged < LOG_MAX) { ++logged; say("[%s] Prerequisite.List%d met", type->Name(), l + 1); }
            return true;
        }
    }
    return false;
}

// HouseClass::AI_Has_Prerequisites (the AI's base plan): one of the extra lists is among the buildings.
bool buildings_prereq_lists_listed(TechnoTypeClass const *type, DynamicVectorClass<BuildingTypeClass const *> &owned, int count)
{
    BuildExt const *e = ext_of(type);
    if (!e || !e->list_count) return false;
    for (int l = 0; l < e->list_count; ++l) {
        PrereqList const &list = e->lists[l];
        bool all = true;
        for (int i = 0; i < list.count && all; ++i)
            if (!listed(list.items[i], owned, count)) all = false;
        if (all) return true;
    }
    return false;
}

// ---- AllowParallelAIQueues=no (Antares Ext/House/Hooks.Queue.cpp).
// BuildingClass::Factory_AI (0x4502F4), an AI house's factory about to produce: false when another factory of
// the house builds that kind.
bool buildings_queue_allows(BuildingClass *factory)
{
    if (parallel_ai_queues || !factory || !factory->House || !factory->Class) return true;
    int q = queue_of_factory(factory->Class);
    if (q < 0) return true;
    Queues &h = *queues.find_or_make(factory->House);
    BuildingClass *&holder = h.factory[q];
    if (holder && holder != factory && !holder_valid(holder, factory->House, q)) holder = nullptr;
    if (!holder) {
        holder = factory;
        static int logged = 0;
        if (logged < LOG_MAX) { ++logged; say("AllowParallelAIQueues=no: %s builds for %s", factory->Class->Name(), factory->House->Class ? factory->House->Class->Name() : "?"); }
        return true;
    }
    return holder == factory;
}

// A product left its factory (BuildingClass::Exit_Object, Antares 0x444119/0x444131/0x44531F/0x443CCA) or its
// production was abandoned (FactoryClass::Abandon, 0x4CA07A): any factory of the house may take that kind.
void buildings_queue_released(HouseClass const *house, TechnoClass const *product)
{
    if (!house || !product) return;
    Queues *h = queues.find(house);
    if (!h) return;
    int q = queue_of_product(product);
    if (q >= 0) h->factory[q] = nullptr;
}

// ---- SW.PostDependent (Antares SW_ChronoSphere::Activate): SuperClass::Launch of a ChronoSphere for the
// player: the superweapon the player then targets.
int buildings_chrono_warp(SuperWeaponTypeClass const *sphere)
{
    int warp = -1;
    SuperExt const *e = sphere ? supers.find(sphere) : nullptr;
    if (e && e->post_dependent[0]) {
        for (int i = 0; i < SuperWeaponTypes.Count(); ++i)
            if (SuperWeaponTypes[i] && !strcmpi(SuperWeaponTypes[i]->Name(), e->post_dependent)) { warp = i; break; }
        if (warp >= 0 && SuperWeaponTypes[warp]->Type != SUPER_CHRONO_WARP) warp = -1;
    }
    if (warp < 0) {
        for (int i = 0; i < SuperWeaponTypes.Count(); ++i)
            if (SuperWeaponTypes[i] && SuperWeaponTypes[i]->Type == SUPER_CHRONO_WARP) { warp = i; break; }
    } else {
        static int logged = 0;
        if (logged < LOG_MAX) { ++logged; say("[%s] SW.PostDependent: %s", sphere->Name(), SuperWeaponTypes[warp]->Name()); }
    }
    if (warp < 0) fprintf(stderr, "ares: there is no superweapon with Type=ChronoWarp\n");
    return warp;
}

}  // namespace ares
