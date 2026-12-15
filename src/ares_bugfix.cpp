// SPDX-License-Identifier: BSD-4-Clause
// Ares's always-on bug fixes in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Bugfixes.cpp, Ext/Side/Hooks.cpp HouseClass_Update_SlaveMinerCheck,
// Ext/TechnoType/Hooks.Harvester.cpp UnitClass_Mi_Harvest_SkipDock), Copyright (c) 2008+, All Ares
// Contributors.
//   The helpers here are what the larger of those hooks do; the one-line ones sit in the units' rows
//   (ares/fixups.json, "Antares <hook> (0x...)"). Each call site is behind ares::enabled.
//   Ported: the repair bay a unit may use (#455E4C), temporal warheads on air layers (#469467), the
//   slave miner defeat count (#4F8F54), particle fire and gas damage owners (#62CDE8, #62C2ED), a
//   teleporting infantry's stale arrival cell (#51DF27), the selling crew's engineer re-roll
//   (#44A5F0), the undeployed MCV's forced placement (#449FF8), the falling parasite (#62A2F8),
//   amphibious teleport landings (#718871), reinforcements of a house that is gone (#65D8FB,
//   #65EC4A), saturating 2D distances (#5F6515, #5F6560), and the warpable target's spawns and
//   captives (#71AF76).
#include "always.h"
#include "globals.h"
#include "rules.h"
#include "_rules.h"
#include "session.h"
#include "house.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "building.h"
#include "builtype.h"
#include "unit.h"
#include "unittype.h"
#include "infantry.h"
#include "infatype.h"
#include "partsys.h"
#include "teamtype.h"
#include "spawnmgr.h"
#include "capmgr.h"
#include "iloco.h"
#include "ilocos.h"
#include "loco.h"
#include "mzone.hh"
#include <climits>
#include <stdio.h>
#include <stdlib.h>
// LastCoords is private to the locomotor; Antares writes it directly (#51DF27).
#define private public
#include "teleport.h"
#undef private
#include "ares_hooks.h"

namespace ares {
namespace {
enum Kind {
    K_REPAIR_BAY, K_TEMPORAL, K_SLAVE_MINER, K_PARTICLE, K_TELEPORT, K_SELL_CREW, K_PUT_MCV, K_PARASITE,
    K_AMPHIBIOUS, K_TEAM_HOUSE, K_DISTANCE, K_WARP, K_COUNT
};
int logged[K_COUNT];

bool log_on(Kind kind)
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != NULL;
    return on && logged[kind]++ < 3;
}

char const *type_name(TechnoClass const *techno)
{
    TechnoTypeClass const *type = techno ? techno->Techno_Type_Class() : NULL;
    return type ? ((AbstractTypeClass const *)type)->Name() : "?";
}

TechnoClass *techno_source(ParticleSystemClass const *system)
{
    // ParticleSystemClass's source may be any object; only a techno owns the damage (shipped tests
    // the Techno flag before reaching for it).
    if (system == NULL) return NULL;
    AbstractClass *source = system->Source_Object();
    if (source == NULL || !(source->AbstractFlags & 1)) return NULL;
    return (TechnoClass *)source;
}
}  // namespace

// Antares HouseClass_FindRepairBay (0x455E4C): a bay is skipped when it cannot serve the unit (balloon
// hover, naval mismatch, airfield, helipad, or a hover pad while aircraft keep separate pads), and the
// answer to the radio query has to be a yes, not just any answer.
bool bugfix_repair_bay_ok(TechnoClass *obj, BuildingClass *bay)
{
    TechnoTypeClass const *type = obj->Techno_Type_Class();
    BuildingTypeClass const *btype = bay->Class;
    bool refused = type->BalloonHover || btype->Naval != type->Naval || btype->ToBuild == RTTI_AIRCRAFTTYPE
        || btype->IsHelipad || (btype->IsHoverPad && !Rule->IsSeparate);
    bool ok = !refused && obj->Transmit_Message(RADIO_CAN_LOAD, bay) == RADIO_ROGER;
    if (!ok && log_on(K_REPAIR_BAY)) {
        fprintf(stderr, "ares: repair bay %s refused for %s\n", ((AbstractTypeClass const *)btype)->Name(), type_name(obj));
    }
    return ok;
}

// Antares BulletClass_DetonateAt_CanTemporalTarget (0x469467): a foot target in the ground, air or top
// layer may be warped, not only one on the ground.
bool bugfix_temporal_layer_ok(FootClass *foot)
{
    LayerType layer = foot->In_Which_Layer();
    bool ok = layer == LAYER_GROUND || layer == LAYER_AIR || layer == LAYER_TOP;
    if (ok && layer != LAYER_GROUND && log_on(K_TEMPORAL)) {
        fprintf(stderr, "ares: temporal warhead takes %s in layer %d\n", type_name(foot), (int)layer);
    }
    return ok;
}

// Antares TemporalClass_Fire_PrismForwardAndWarpable (0x71AF76; bugfix #874): only a target that can be
// warped loses its spawns and the units it mind controls (the prism part is ares::prism_remove).
void bugfix_temporal_warp(TechnoClass *target)
{
    if (target == NULL) return;
    bool any = target->SpawnManager != NULL || target->CaptureManager != NULL;
    if (target->SpawnManager != NULL) target->SpawnManager->KillNodes();
    if (target->CaptureManager != NULL) target->CaptureManager->FreeAll();
    if (any && log_on(K_WARP)) fprintf(stderr, "ares: warping %s frees its spawns and captives\n", type_name(target));
}

// Antares HouseClass_Update_SlaveMinerCheck (0x4F8F54): every BuildRefinery entry with slaves counts as
// a miner for the defeat check, not just the third one.
int bugfix_slave_miner_count(HouseClass *house)
{
    int n = 0;
    for (int i = 0; i < Rule->BuildRefinery.Count(); ++i) {
        BuildingTypeClass const *refinery = Rule->BuildRefinery[i];
        if (refinery != NULL && refinery->SlavesNumber > 0) n += house->ABQuantity.Value(refinery->HeapID);
    }
    if (n > 0 && log_on(K_SLAVE_MINER)) {
        fprintf(stderr, "ares: house %d keeps %d slave miner refineries for the defeat check\n", (int)house->HeapID, n);
    }
    return n;
}

// Antares ParticleClass_Update_Fire (0x62CDE8) and ParticleClass_Update_Gas (0x62C2ED): the damage of a
// fire or gas particle is the system's source techno's, credited to its house.
void bugfix_particle_owner(ParticleSystemClass const *system, TechnoClass *&source, HouseClass *&house)
{
    TechnoClass *techno = techno_source(system);
    if (techno == NULL) return;
    source = techno;
    house = techno->House;
    if (log_on(K_PARTICLE)) fprintf(stderr, "ares: particle damage credited to %s\n", type_name(techno));
}

// Antares InfantryClass_Remove_Teleport (0x51DF27; issues 896173, 1433804): a teleporter leaving the map
// forgets its last arrival cell, so the cell it really occupies is the one unmarked later.
void bugfix_infantry_limbo_teleport(InfantryClass *infantry)
{
    if (!infantry->Class->Teleporter || infantry->Locomotion == NULL) return;
    IPersistPtr persist(infantry->Locomotion);
    if (persist == NULL) return;
    CLSID clsid;
    if (FAILED(persist->GetClassID(&clsid)) || clsid != CLSID_TeleportLocomotion) return;
    TeleportLocomotionClass *tele = (TeleportLocomotionClass *)(ILocomotion *)infantry->Locomotion.GetInterfacePtr();
    tele->LastCoords = COORD_NONE;
    if (log_on(K_TELEPORT)) fprintf(stderr, "ares: teleporter %s forgets its last arrival cell\n", type_name(infantry));
}

// Antares BuildingClass_Mi_Selling_EngineerFreeze (0x44A5F0; #1156943, #1156937): once an engineer has
// come out, re-roll the crew up to nine times and give up rather than loop forever; a null crew is fine.
InfantryTypeClass const *bugfix_sell_crew(BuildingClass *building, InfantryTypeClass const *crew, bool &engineer)
{
    if (engineer && crew != NULL && crew->IsEngineer) {
        for (int i = 9; i >= 0; --i) {
            crew = i == 0 ? NULL : building->Crew_Type();
            if (crew == NULL || !crew->IsEngineer) break;
        }
        if (crew == NULL && log_on(K_SELL_CREW)) {
            fprintf(stderr, "ares: sold %s skips a second engineer\n", type_name(building));
        }
    }
    if (crew != NULL && crew->IsEngineer) engineer = true;
    return crew;
}

// Antares BuildingClass_Mi_Selling_PutMcv (0x449FF8): the undeployed unit is put down with the scenario
// override, as its creation was, and the game goes on as if that worked (3.0p1 ignores the result).
bool bugfix_put_mcv(UnitClass *unit, Coord const &place, int facing)
{
    ++ScenarioInit;
    bool put = unit->Unlimbo(place, (Dir256)facing);
    --ScenarioInit;
    if (!put && log_on(K_PUT_MCV)) fprintf(stderr, "ares: undeployed %s could not be placed\n", type_name(unit));
    return true;
}

// Antares ParasiteClass_PointerGotInvalid (0x62A2F8; #746): a land parasite whose host dies in the air
// does not appear at the cell centre below; it falls from where it is and explodes like a bomb.
void bugfix_parasite_eject(FootClass *owner, Coord &coord)
{
    if (owner == NULL) return;
    bool allowed = false;
    if (owner->Fetch_RTTI() == RTTI_UNIT) {
        allowed = !((UnitClass *)owner)->Class->Naval;
    } else if (owner->Fetch_RTTI() == RTTI_INFANTRY) {
        allowed = true;
    }
    if (allowed && owner->Get_Height() > 200) {
        coord = owner->Position;
        owner->IsFalling = owner->IsABomb = true;
        if (log_on(K_PARASITE)) fprintf(stderr, "ares: parasite %s falls from its dead host\n", type_name(owner));
    }
}

// Antares TeleportLocomotionClass_UnfreezeObject_SinkOrSwim (0x718871; bug 897): amphibious and
// water-beach units warped onto water float like powered hover units instead of sinking.
bool bugfix_teleport_amphibious(TechnoTypeClass const *type)
{
    switch (type->MZone) {
        case MZONE_AMPHIBIOUS:
        case MZONE_AMPHIBIOUS_CRUSHER:
        case MZONE_AMPHIBIOUS_DESTROYER:
        case MZONE_WATER_BEACH:
            if (log_on(K_AMPHIBIOUS)) fprintf(stderr, "ares: teleported %s swims\n", ((AbstractTypeClass const *)type)->Name());
            return true;
        default:
            return false;
    }
}

// Antares TeamTypeClass_ValidateHouse (0x65D8FB, 0x65EC4A; #1260): no reinforcements for a house that
// does not exist, or a Player@X house already defeated in a multiplayer game.
bool bugfix_team_house_ok(TeamTypeClass const *teamtype)
{
    HouseClass *house = teamtype->Get_House();
    bool ok = house != NULL && (teamtype->House != NULL || Session.Type == GAME_NORMAL || !house->IsDefeated);
    if (!ok && log_on(K_TEAM_HOUSE)) {
        fprintf(stderr, "ares: team %s has no house to reinforce\n", ((AbstractTypeClass const *)teamtype)->Name());
    }
    return ok;
}

// Antares AbstractClass_Distance2DSquared_1/_2 (0x5F6515, 0x5F6560): dx*dx + dy*dy saturates instead of
// wrapping, so far away things are equally far rather than looking closest of all.
int bugfix_distance_sq(int dx, int dy)
{
    long long distance = (long long)dx * dx + (long long)dy * dy;
    if (distance >= INT_MAX) {
        if (log_on(K_DISTANCE)) fprintf(stderr, "ares: 2D distance saturates (%d, %d)\n", dx, dy);
        return INT_MAX;
    }
    return (int)distance;
}
}  // namespace ares
