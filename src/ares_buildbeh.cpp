// SPDX-License-Identifier: BSD-4-Clause
// Ares's building behaviour keys and some AI rules in the native Yuri's Revenge (ares/README.md): ported
// from Antares (vendor/antares/src/Ext/BuildingType/Body.cpp LoadFromINIFile and UpdateBuildupFrames,
// Ext/BuildingType/Hooks.cpp, Ext/Building/Hooks.cpp, Hooks.Gates.cpp, Hooks.Sell.cpp, Body.cpp
// IsBaseNormal, Ext/House/Hooks.BasePlan.cpp, Ext/Infantry/Hooks.cpp, Ext/Team/Hooks.cpp, Misc/Crates.cpp,
// Ext/Rules/Body.cpp), Copyright (c) 2008+, All Ares Contributors.
//   [BuildingType]
//   SlamSound=<sound>          played when the player places it ([AudioVisual] BuildingSlam=).
//   GateUpSound=, GateDownSound=  the gate's sounds ([AudioVisual] GateUp=, GateDown=).
//   MassSelectable=yes|no      whether a band box selects it (default: undeployable buildings only).
//   EngineerRepairable=yes|no  whether an engineer may repair it (default: Repairable=).
//   AIBaseNormal=yes|no        whether the AI's base area counts it (default: no for a deployed harvester
//                              base like the Slave Miner, no for walls and the like, else yes).
//   AIInnerBase=yes|no         the AI places it in the inner base like a cloak generator (default:
//                              CloakGenerator=).
//   AIBuildCounts=h,n,e        how many the AI's base plan holds, per difficulty (hard, normal, easy),
//   AIExtraCounts=h,n,e        plus up to this many more at random.
//   SellTime=<minutes>         how long selling takes (default: BuildupTime=, then [General] BuildupTime=).
//   [General] TeamRetaliate=yes: an AI team that is hit turns on the attacker (Ares #895225).
//             AIFriendlyDistance=<cells>: how far from its own base a team gathers (default AISafeDistance=),
//             plus the script action's argument.
//             RandomCrateMoney=<n>: a money crate gives up to n more than its amount (the game: 900).
//             RepairStopOnInsufficientFunds=no: a player's repair pauses when money runs out instead of
//             being switched off.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "ccrand.h"
#include "scenario.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "building.h"
#include "builtype.h"
#include "overtype.h"
#include "house.h"
#include "houstype.h"
#include "team.h"
#include "shapeset.h"
#include "voc.h"
#include "ext_map.h"
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct BuildExt {
    signed char mass_selectable = -1, engineer_repairable = -1, ai_inner_base = -1, ai_base_normal = -1;
    char slam[32] = "", gate_up[32] = "", gate_down[32] = "";
    int build_counts[3] = {0, 0, 0}, extra_counts[3] = {0, 0, 0};
    int build_count_n = 0, extra_count_n = 0;
    double sell_time = -1, buildup_time = -1;
};
ExtMap<BuildingTypeClass, BuildExt> types;

struct Rules {
    bool team_retaliate = false;
    int friendly_distance = INT_MIN;
    int crate_money = 900;
    bool repair_stop = true;
} rules;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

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

bool text(CCINIClass &ini, char const *section, char const *key, char *out, int size)
{
    return ini.Get_String(section, key, "", out, size) && out[0];
}

void read_tri(CCINIClass &ini, char const *s, char const *key, signed char &value)
{
    char buffer[32];
    if (text(ini, s, key, buffer, sizeof buffer)) value = ini.Get_Bool(s, key, value > 0) ? 1 : 0;
}

void read_name(CCINIClass &ini, char const *s, char const *key, char *out, int size)
{
    char buffer[64];
    if (text(ini, s, key, buffer, sizeof buffer)) {
        strncpy(out, buffer, size - 1);
        out[size - 1] = 0;
    }
}

void read_list(CCINIClass &ini, char const *s, char const *key, int *out, int &count)
{
    char buffer[64];
    if (!text(ini, s, key, buffer, sizeof buffer)) return;
    count = 0;
    for (char *token = strtok(buffer, ","); token && count < 3; token = strtok(NULL, ",")) out[count++] = atoi(token);
}

void read_double(CCINIClass &ini, char const *s, char const *key, double &value)
{
    char buffer[32];
    if (text(ini, s, key, buffer, sizeof buffer)) value = atof(buffer);
}

bool sound_index(char const *name, int &index)
{
    if (!name[0]) return false;
    if (!stricmp(name, "none") || !stricmp(name, "<none>")) { index = -1; return true; }
    int found = VocClass::FindIndex(name);
    if (found < 0) return false;
    index = found;
    return true;
}

BuildExt const *ext(BuildingTypeClass const *type) { return type ? types.find(type) : NULL; }
}  // namespace

void buildbeh_read_type(TechnoTypeClass const &techno, CCINIClass &ini)
{
    if (techno.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    static char const *const keys[] = {"MassSelectable", "EngineerRepairable", "AIInnerBase", "AIBaseNormal",
        "SlamSound", "GateUpSound", "GateDownSound", "AIBuildCounts", "AIExtraCounts", "SellTime",
        "BuildupTime"};
    BuildingTypeClass const &type = (BuildingTypeClass const &)techno;
    char const *s = type.Name();
    char buffer[64];
    bool any = false;
    for (char const *key : keys)
        if (text(ini, s, key, buffer, sizeof buffer)) { any = true; break; }
    if (!any) return;
    BuildExt &e = *types.find_or_make(&type);
    read_tri(ini, s, "MassSelectable", e.mass_selectable);
    read_tri(ini, s, "EngineerRepairable", e.engineer_repairable);
    read_tri(ini, s, "AIInnerBase", e.ai_inner_base);
    read_tri(ini, s, "AIBaseNormal", e.ai_base_normal);
    read_name(ini, s, "SlamSound", e.slam, sizeof e.slam);
    read_name(ini, s, "GateUpSound", e.gate_up, sizeof e.gate_up);
    read_name(ini, s, "GateDownSound", e.gate_down, sizeof e.gate_down);
    read_list(ini, s, "AIBuildCounts", e.build_counts, e.build_count_n);
    read_list(ini, s, "AIExtraCounts", e.extra_counts, e.extra_count_n);
    read_double(ini, s, "SellTime", e.sell_time);
    read_double(ini, s, "BuildupTime", e.buildup_time);
}

void buildbeh_type_removed(AbstractTypeClass const *type) { types.remove((BuildingTypeClass const *)type); }

void buildbeh_read_rules(CCINIClass &ini)
{
    char buffer[32];
    if (text(ini, "General", "TeamRetaliate", buffer, sizeof buffer))
        rules.team_retaliate = ini.Get_Bool("General", "TeamRetaliate", rules.team_retaliate);
    if (text(ini, "General", "AIFriendlyDistance", buffer, sizeof buffer))
        rules.friendly_distance = ini.Get_Int("General", "AIFriendlyDistance", 0);
    rules.crate_money = ini.Get_Int("General", "RandomCrateMoney", rules.crate_money);
    rules.repair_stop = ini.Get_Bool("General", "RepairStopOnInsufficientFunds", rules.repair_stop);
    buildings_read_rules(ini);
}

// ---- MassSelectable (Antares 0x459C03).
bool mass_selectable(BuildingTypeClass const *type)
{
    BuildExt const *e = ext(type);
    if (e && e->mass_selectable >= 0) return e->mass_selectable != 0;
    return type->IsVehicle();
}

// ---- EngineerRepairable (Antares 0x51E4ED, 0x51FA82, 0x519FAF).
bool engineer_repairable(BuildingTypeClass const *type)
{
    BuildExt const *e = ext(type);
    if (e && e->engineer_repairable >= 0) {
        static int told = 0;
        if (!e->engineer_repairable) say(told, 10, "EngineerRepairable: %s cannot be repaired by an engineer", type->Name());
        return e->engineer_repairable != 0;
    }
    return type->IsRepairable;
}

// ---- SlamSound (Antares HouseClass_UnitFromFactory_BuildingSlam, 0x4FB2FD).
int slam_sound(TechnoClass const *building, int fallback)
{
    if (!building || building->Fetch_RTTI() != RTTI_BUILDING) return fallback;
    BuildExt const *e = ext(((BuildingClass const *)building)->Class);
    int sound = fallback;
    if (e && sound_index(e->slam, sound)) {
        static int told = 0;
        say(told, 10, "SlamSound: %s placed with sound %s (%d)", building->Techno_Type_Class()->Name(), e->slam, sound);
    }
    return sound;
}

// ---- GateUpSound / GateDownSound (Antares 0x44E550, 0x44E61E).
int gate_sound(BuildingClass const *building, bool up, int fallback)
{
    BuildExt const *e = ext(building->Class);
    int sound = fallback;
    if (e) sound_index(up ? e->gate_up : e->gate_down, sound);
    return sound;
}

// ---- walls and gates without the hardcoded overlays (Antares Hooks.Gates.cpp, #709) ----------------------
// Any overlay type with Wall=yes is a wall: a wall tower or gate placed on the owner's wall sells it
// (0x440709), the wall connects to it (0x480534).
bool overlay_is_wall(int overlay)
{
    return overlay >= 0 && overlay < OverlayTypes.Count() && OverlayTypes[overlay] && OverlayTypes[overlay]->IsWall;
}

// 0x47C8AB: a Gate=yes building may be placed on any wall, a wall type's building on its fully built wall (the
// owner's, checked by the caller); the hardcoded wall towers and gates stay as the game has them.
bool gate_on_wall(int overlay, int data, BuildingTypeClass const *what)
{
    if (!what) return false;
    if (overlay_is_wall(overlay) && what->IsGate) return true;
    return what->ToOverlay && what->ToOverlay->HeapID == overlay && data >= 0x10;
}

// ---- AIBaseNormal (Antares BuildingExt::ExtData::IsBaseNormal; 0x440C08, 0x445A72, 0x456370).
bool ai_base_normal(BuildingClass const *building)
{
    if (skips_base_normal(building)) return false;   // Deliver.BaseNormal=no (ares_small.cpp)
    BuildingTypeClass const *type = building->Class;
    BuildExt const *e = ext(type);
    if (e && e->ai_base_normal >= 0) {
        static int told = 0;
        say(told, 10, "AIBaseNormal: %s %s the AI's base area", type->Name(), e->ai_base_normal ? "counts in" : "stays out of");
        return e->ai_base_normal != 0;
    }
    if (type->UndeploysInto != NULL && type->ResourceGatherer) return false;
    return !building->IsStrange();
}

// ---- AIInnerBase (Antares HouseClass_FindPlaceToBuild_Evaluate, 0x506306).
bool ai_inner_base(BuildingTypeClass const *type)
{
    BuildExt const *e = ext(type);
    if (e && e->ai_inner_base >= 0) {
        static int told = 0;
        say(told, 10, "AIInnerBase: %s placed %s", type->Name(), e->ai_inner_base ? "in the inner base" : "normally");
        return e->ai_inner_base != 0;
    }
    return type->IsCloakGenerator;
}

// ---- AIBuildCounts / AIExtraCounts (Antares HouseClass_GenerateAIBuildList_CountExtra, 0x505C95): the
// plan's later buildings (not the construction yard at 0) more than once, each copy at a random later place.
void ai_build_counts(HouseClass *house, DynamicVectorClass<BuildingTypeClass const *> &list)
{
    int difficulty = (int)house->Difficulty;
    for (int i = 1; i < list.Count(); ++i) {
        BuildingTypeClass const *item = list[i];
        if ((intptr_t)item <= 0 && (intptr_t)item >= -4) continue;   // a placeholder, no type
        bool seen = false;
        for (int j = 0; j < i && !seen; ++j) seen = list[j] == item;
        if (seen) continue;
        BuildExt const *e = ext(item);
        if (!e || difficulty < 0 || difficulty >= e->build_count_n) continue;
        int count = e->build_counts[difficulty] > 1 ? e->build_counts[difficulty] : 1;
        if (difficulty < e->extra_count_n)
            count += Random_Pick(0, e->extra_counts[difficulty] > 0 ? e->extra_counts[difficulty] : 0);
        for (int j = 1; j < count; ++j) {
            int at = Random_Pick(i + 1, list.Count());
            list.Add(item);
            for (int k = list.Count() - 1; k > at; --k) list[k] = list[k - 1];
            list[at] = item;
        }
        static int told = 0;
        if (count > 1) say(told, 20, "AIBuildCounts: %s plans %d %s", house->Class->Name(), count, item->Name());
    }
}

// ---- SellTime (Antares BuildingTypeExt::UpdateBuildupFrames SellFrames, BuildingClass_QueueImageAnim_Sell
// 0x447A63): the frame delay of a building being sold.
int sell_rate(BuildingClass const *building, int rate)
{
    if (building->CurrentMission != MISSION_DECONSTRUCTION) return rate;
    BuildingTypeClass const *type = building->Class;
    BuildExt const *e = ext(type);
    if (!e || (e->sell_time < 0 && e->buildup_time < 0) || !type->BuildupData) return rate;
    int frames = type->IsGate ? type->GateStages + 1 : ((ShapeSet const *)type->BuildupData)->Get_Count() / 2;
    double buildup = e->buildup_time >= 0 ? e->buildup_time : Rule->BuildupTime;
    double sell = e->sell_time >= 0 ? e->sell_time : buildup;
    int delay = frames > 0 ? (int)(sell / frames * 900.0) : 1;
    static int told = 0;
    say(told, 10, "SellTime: %s sells at %d frames a step (%d)", type->Name(), delay, rate);
    return delay;
}

// ---- TeamRetaliate (Antares TeamClass_AttackedBy_Retaliate, 0x6EB432).
void team_retaliate(TeamClass *team, TechnoClass *attacker)
{
    if (!rules.team_retaliate || !attacker) return;
    AbstractClass *target = team->Target;
    TechnoClass *focus = (target && (target->AbstractFlags & 1)) ? (TechnoClass *)target : NULL;
    if (focus && focus->PrimaryWeapon && !(team->Zone && focus->IsCloseEnoughToAttackCoords(team->Zone->Center_Coord())))
        return;
    if (attacker->Fetch_RTTI() == RTTI_AIRCRAFT) return;
    if (team->House->Is_Ally((ObjectClass const *)attacker)) return;
    if (attacker->Is_Foot() && (attacker->IsInLimbo || attacker->Techno_Type_Class()->ConsideredAircraft)) return;
    team->Target = attacker;
    static int told = 0;
    say(told, 10, "TeamRetaliate: a team of %s turns on %s", team->House->Class->Name(), attacker->Techno_Type_Class()->Name());
}

// ---- AIFriendlyDistance (Antares TeamClass_GatherAtFriendlyBase_Distance, 0x6EFB69).
int ai_friendly_distance(int argument)
{
    int distance = rules.friendly_distance != INT_MIN ? rules.friendly_distance : Rule->AISafeDistance;
    static int told = 0;
    say(told, 5, "AIFriendlyDistance: a team gathers %d cells from its base", distance + argument);
    return distance + argument;
}

// ---- RandomCrateMoney (Antares CellClass_CrateBeingCollected_MoneyRandom, 0x48248D).
int random_crate_money()
{
    return rules.crate_money;
}

// ---- RepairStopOnInsufficientFunds (Antares BuildingClass_UpdateRepair_Funds, 0x4509B4): true when
// the repair goes on (paused) though the money ran out.
bool repair_continues(HouseClass const *house)
{
    return house->FUN_0050B730() && !rules.repair_stop;
}
}  // namespace ares
