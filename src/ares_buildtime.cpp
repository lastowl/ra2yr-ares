// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-type build time in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/TechnoType/Hooks.BuildTime.cpp TechnoClass_GetBuildTime 0x6F47A0,
// TechnoTypeClass_GetBuildSpeed 0x711EE0, HouseClass_GetCostMult 0x50BEB0,
// SelectClass_ProcessInput_BuildTime 0x6AB8BB), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] BuildTime.MultipleFactory=: the factor each factory past the first takes off the
//   type's build time, over [General] MultipleFactory= (Mental Omega: 0.85 there, 0.9, 0.95 or 1.0 on
//   112 types). BuildTime.Speed= (over [General] BuildSpeed=) and BuildTime.Cost= (over Cost=): the
//   type's base time. BuildTime.LowPowerPenalty= / .MinLowPower= / .MaxLowPower= (over the rules'
//   LowPowerPenaltyModifier= / MinLowPowerProductionSpeed= / MaxLowPowerProductionSpeed=). A wall with
//   BuildTime.Speed= set is not slowed by WallBuildSpeedCoefficient=, in the build time and in the
//   sidebar's money estimate. FactoryPlant.Multiplier=: how much of the factory plants' cost bonus the
//   type gets (1: all of it, 0: none).
#include "always.h"
#include "ccini.h"
#include "techtype.h"
#include "techno.h"
#include "house.h"
#include "_rules.h"
#include "rules.h"
#include "builtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct BuildTime {
    bool multiple_set = false, speed_set = false, cost_set = false, penalty_set = false, min_set = false, max_set = false;
    float multiple = 0.0f;
    double speed = 0.0, penalty = 0.0, min_low = 0.0, max_low = 0.0;
    int cost = 0;
    double plant = 1.0;
};
ExtMap<TechnoTypeClass, BuildTime> types;

bool read_double(CCINIClass &ini, char const *section, char const *key, bool &set, double &value)
{
    char text[32];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    set = true;
    value = atof(text);
    return true;
}
}  // namespace

void build_time_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    static char const *const keys[] = {"BuildTime.MultipleFactory", "BuildTime.Speed", "BuildTime.Cost",
        "BuildTime.LowPowerPenalty", "BuildTime.MinLowPower", "BuildTime.MaxLowPower", "FactoryPlant.Multiplier"};
    bool any = false;
    for (char const *k : keys) any = any || ini.Is_Present(s, k);
    if (!any) return;
    BuildTime &b = *types.find_or_make(&type);
    double v = 0;
    bool set = false;
    if (read_double(ini, s, "BuildTime.MultipleFactory", set, v)) { b.multiple_set = true; b.multiple = (float)v; }
    read_double(ini, s, "BuildTime.Speed", b.speed_set, b.speed);
    if (read_double(ini, s, "BuildTime.Cost", set, v)) { b.cost_set = true; b.cost = (int)v; }
    read_double(ini, s, "BuildTime.LowPowerPenalty", b.penalty_set, b.penalty);
    read_double(ini, s, "BuildTime.MinLowPower", b.min_set, b.min_low);
    read_double(ini, s, "BuildTime.MaxLowPower", b.max_set, b.max_low);
    read_double(ini, s, "FactoryPlant.Multiplier", set, b.plant);
}

void build_time_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// TechnoClass::Time_To_Build: the factor per factory past the first for the type (fallback: the rules').
float build_multiple_factory(TechnoTypeClass const *type, float fallback)
{
    BuildTime const *b = type ? types.find(type) : NULL;
    float m = b && b->multiple_set ? b->multiple : fallback;
    static int told = 0;
    if (b && b->multiple_set && getenv("RA2_NATIVE_ARES_LOG") && told < 12) {
        ++told;
        fprintf(stderr, "ares: build time %s: %.2f per extra factory\n", type ? type->Name() : "?", m);
    }
    return m;
}

// TechnoTypeClass::Time_To_Build (Antares TechnoTypeClass_GetBuildSpeed): BuildTime.Speed and .Cost.
int build_speed(TechnoTypeClass const *type)
{
    BuildTime const *b = types.find(type);
    double cost = b && b->cost_set ? b->cost : type->Cost;
    double speed = b && b->speed_set ? b->speed : Rule->BuildSpeedBias;
    return (int)(speed * cost / 1000.0 * 900.0);
}

// True if the type is a wall slowed by WallBuildSpeedCoefficient (one with BuildTime.Speed= is not).
bool build_wall_slowed(TechnoTypeClass const *type)
{
    if (!type || type->Fetch_RTTI() != RTTI_BUILDINGTYPE || !((BuildingTypeClass const *)type)->IsWall) return false;
    BuildTime const *b = types.find(type);
    return !(b && b->speed_set);
}

// TechnoClass::Time_To_Build, whole (Antares TechnoClass_GetBuildTime).
int build_time(TechnoClass const *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    HouseClass const *house = techno->House;
    BuildTime const *b = types.find(type);
    int speed = (int)(house->FUN_0050C0A0(type) * type->Time_To_Build());
    int cost = (int)(type->BuildTimeMultiplier * (float)speed);
    double power = house->Power_Fraction();
    double penalty = b && b->penalty_set ? b->penalty : Rule->LowPowerPenaltyModifier;
    double min_low = b && b->min_set ? b->min_low : Rule->MinLowPowerProductionSpeed;
    double max_low = b && b->max_set ? b->max_low : Rule->MaxLowPowerProductionSpeed;
    double rate = 1.0 - penalty * (1.0 - power);
    if (min_low > rate) rate = min_low;
    if (power < 1.0 && rate > max_low) rate = max_low;
    if (rate < 0.01) rate = 0.01;
    int time = (int)(cost / rate);
    double multiple = build_multiple_factory(type, Rule->MultipleFactory);
    if (multiple > 0.0) {
        RTTIType rtti = type->Fetch_RTTI();
        bool naval = rtti == RTTI_UNITTYPE && type->Naval;
        for (int i = house->FUN_00500910(rtti, naval) - 1; i > 0; --i) time = (int)(time * multiple);
    }
    if (build_wall_slowed(type)) return (int)(time * Rule->WallBuildSpeedCoefficient);
    return time;
}

// HouseClass::FUN_0050BEB0, the factory plants' cost factor (Antares HouseClass_GetCostMult):
// FactoryPlant.Multiplier scales the bonus.
float build_cost_mult(TechnoTypeClass const *type, float mult)
{
    BuildTime const *b = type ? types.find(type) : NULL;
    if (!b) return mult;
    return (float)(1.0 - (1.0 - mult) * b->plant);
}
}  // namespace ares
