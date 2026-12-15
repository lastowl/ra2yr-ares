// SPDX-License-Identifier: BSD-4-Clause
// Ares's survivors of a destroyed vehicle in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/TechnoType/Body.cpp Survivors_*, Ext/Techno/Body.cpp SpawnSurvivors,
// EjectSurvivor, EjectRandomly, GetPutLocation, RecoverHijacker; Ext/Techno/Hooks.cpp
// UnitClass_ReceiveDamage 0x737F97; Ext/Techno/Hooks.Crew.cpp TechnoClass_GetCrew 0x707D20),
// Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] Survivor.Side<n>= the infantry type that crews it for a house of side n (default: the
//   side's crew). Mental Omega: TERROR for JTNK, CTECHM for MAD and MADAI.
//   [TechnoType] Survivor.PilotChance= / Survivor.RookiePilotChance= / VeteranPilotChance= /
//   ElitePilotChance= the percent chance its crew gets out (default [General] CrewEscape). Mental Omega:
//   JTNK 75/85/100, MAD and MADAI 100.
//   [TechnoType] Survivor.PassengerChance= and the Rookie/Veteran/Elite forms: the percent chance each
//   passenger gets out (default: a vehicle's passengers get out if they could stand where it was, an
//   aircraft's die; 0: all die). Mental Omega sets it on 33 vehicles.
// As Ares, with Ares on this replaces the game's crew and passenger code for every destroyed vehicle:
// the crew comes out of any Crewed vehicle (the game: only one with no passenger room), with half its
// health and the vehicle's veterancy; a hijacker comes out as well as the crew; survivors land in a
// cell around the wreck (a crew member 144 leptons out, a passenger 128), by parachute when the wreck
// is more than two levels up (the game killed the cargo of a vehicle that high); a destruction that
// ignores defences leaves nobody. Survivors guard (human players') or hunt.
//   [TechnoType] Survivor.Pilots= how many crew members can get out (default: one if Crewed=yes, else none).
// Not ported: a hijacker's mind control handed
// over, HijackerKillPilots/HijackerOneTime, the hijacker's own health and veterancy (the game's random
// health is kept), KillDriver's no-crew flag (ares_killdriver.cpp captures instead), clearing a full
// cell under a parachute, the aircraft hook (0x41668B: Mental Omega sets these keys on no aircraft and
// crews none, and Ares kills an aircraft's passengers by default as the game does).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "cell.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "map.h"
#include "scenario.h"
#include "tag.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "geometry.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { SIDES = 32 };
struct Survivors {
    char pilot[SIDES][32];             // Survivor.Side<n>= names ("" unset); looked up when used
    int pilot_chance[3] = {-1, -1, -1};      // rookie, veteran, elite; -1: CrewEscape
    int passenger_chance[3] = {-1, -1, -1};  // -1: the default
    int pilots = -1;                         // Survivor.Pilots; -1: one if Crewed, else none
    Survivors() { memset(pilot, 0, sizeof pilot); }
};
ExtMap<TechnoTypeClass, Survivors> types;
int logged = 0;

bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 24; }

// Ares's int parser (Utilities/Parser.h Parser<int>): "$hex", "hexh" or a decimal, which takes "75%" as 75.
bool read_int(CCINIClass &ini, char const *section, char const *key, int &value)
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    size_t n = strlen(text);
    unsigned u = 0;
    int i = 0;
    if (text[0] == '$') {
        if (sscanf(text, "$%x", &u) != 1) return false;
        value = (int)u;
    } else if (text[n - 1] == 'h' || text[n - 1] == 'H') {
        if (sscanf(text, "%x", &u) != 1) return false;
        value = (int)u;
    } else {
        if (sscanf(text, "%d", &i) != 1) return false;
        value = i;
    }
    return true;
}

// Ares's Promotable<int>::Read: "Survivor.<what>" for all three ranks, then each rank's own key.
bool read_promotable(CCINIClass &ini, char const *section, char const *what, int (&value)[3])
{
    static char const *const ranks[3] = {"Rookie", "Veteran", "Elite"};
    char key[64];
    bool any = false;
    int v = 0;
    snprintf(key, sizeof key, "Survivor.%s", what);
    if (read_int(ini, section, key, v)) { value[0] = value[1] = value[2] = v; any = true; }
    for (int r = 0; r < 3; ++r) {
        snprintf(key, sizeof key, "Survivor.%s%s", ranks[r], what);
        if (read_int(ini, section, key, v)) { value[r] = v; any = true; }
    }
    return any;
}

// Ares's Promotable<T>::Get: elite, veteran, else rookie.
int rank_of(TechnoClass const *techno)
{
    if (techno->Veterancy.Is_Elite()) return 2;
    if (techno->Veterancy.Is_Veteran()) return 1;
    return 0;
}

InfantryTypeClass const *infantry_named(char const *name)
{
    for (int i = 0; i < InfantryTypes.Count(); ++i) {
        InfantryTypeClass const *t = InfantryTypes[i];
        if (t && !strcasecmp(t->Name(), name)) return t;
    }
    return NULL;
}

// Antares TechnoExt::EjectSurvivor after GetPutLocation: a random cell around `from`, `distance` leptons
// out; on the ground there, or by parachute if `from` is over two levels above it. false: not placed
// (the caller kills it).
bool eject(FootClass *survivor, Coord const &from, int distance, bool select)
{
    static int const spread[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    int dir = Scen->RandomNumber(0, 7);
    Coord at = from;
    at.X += spread[dir][0] * distance;
    at.Y += spread[dir][1] * distance;
    if (!Map.In_Radar(at)) return false;
    Coord spot = Map[at].Closest_Free_Spot(at, false, false, false);
    if (spot == COORD_NONE) return false;
    spot.Z = from.Z;
    if (!Map.In_Radar(spot)) return false;
    CellClass &cell = Map[spot];

    survivor->IsOnBridge = cell.IsUnderBridge;
    int floor = cell.Center_Coord().Z + (cell.IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
    bool chuted = spot.Z - floor > 2 * LEVEL_LEPTON_H;
    if (chuted) {
        survivor->Limbo();
        ScenarioInit++;
        bool placed = survivor->Paradrop(spot);
        ScenarioInit--;
        if (!placed) return false;
    } else {
        spot.Z = floor;
        Dir256 facing = (Dir256)(Scen->RandomNumber(0, 7) << 5);
        ScenarioInit++;
        bool placed = survivor->Unlimbo(spot, facing);
        ScenarioInit--;
        if (!placed) return false;
    }
    survivor->Transporter = NULL;
    if (!chuted) {
        survivor->Scatter(COORD_NONE, true, false);
        survivor->QueueMission(survivor->House && survivor->House->FUN_0050B730() ? MISSION_GUARD : MISSION_HUNT, false);
    }
    survivor->ShouldEnterOccupiable = false;
    survivor->ShouldGarrisonStructure = false;
    if (select) survivor->Select();
    return true;
}
}  // namespace

void survivor_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    int pilot[3] = {-1, -1, -1}, passenger[3] = {-1, -1, -1};
    bool has_pilot = read_promotable(ini, section, "PilotChance", pilot);
    bool has_passenger = read_promotable(ini, section, "PassengerChance", passenger);
    int pilots = -1;
    bool has_pilots = read_int(ini, section, "Survivor.Pilots", pilots);
    char names[SIDES][32];
    bool has_side = false;
    char key[32];
    int sides = Sides.Count() < SIDES ? Sides.Count() : SIDES;
    for (int i = 0; i < sides; ++i) {
        names[i][0] = '\0';
        snprintf(key, sizeof key, "Survivor.Side%d", i);
        if (ini.Get_String(section, key, "", names[i], sizeof names[i]) > 0) has_side = true;
    }
    if (!has_pilot && !has_passenger && !has_side && !has_pilots) return;
    Survivors &s = *types.find_or_make(&type);
    if (has_pilots) s.pilots = pilots;
    for (int r = 0; r < 3; ++r) {
        if (pilot[r] != -1) s.pilot_chance[r] = pilot[r];
        if (passenger[r] != -1) s.passenger_chance[r] = passenger[r];
    }
    for (int i = 0; i < sides; ++i) {
        if (!names[i][0]) continue;
        // Ares: an unknown name is a parse error and leaves the side's crew; "none" is blank.
        if (!strcasecmp(names[i], "none") || !strcasecmp(names[i], "<none>")) { s.pilot[i][0] = '\0'; continue; }
        if (!infantry_named(names[i])) {
            if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: [%s] %s=%s is not an infantry type\n", section, "Survivor.Side", names[i]);
            continue;
        }
        snprintf(s.pilot[i], sizeof s.pilot[i], "%s", names[i]);
    }
}

// TechnoClass::How_Many_Survivors (Antares TechnoClass_GetCrewCount 0x6F3950): Survivor.Pilots, else one
// for a Crewed type.
int survivor_crew_count(TechnoClass const *techno)
{
    TechnoTypeClass const *type = techno ? techno->Techno_Type_Class() : NULL;
    if (!type) return 0;
    Survivors const *s = types.find(type);
    if (s && s->pilots >= 0) {
        if (log_on()) { ++logged; fprintf(stderr, "ares: survivor %s has %d pilots\n", type->Name(), s->pilots); }
        return s->pilots;
    }
    return type->IsCrew ? 1 : 0;
}

void survivor_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// TechnoClass::Crew_Type, not a technician: the type's Survivor.Side<n> for the house's side, else the
// game's pick (the side's crew).
InfantryTypeClass const *survivor_pilot(TechnoClass const *techno, InfantryTypeClass const *fallback)
{
    if (!techno || !techno->House) return fallback;
    Survivors const *s = types.find(techno->Techno_Type_Class());
    int side = (int)techno->House->ActLike;
    if (!s || side < 0 || side >= SIDES || !s->pilot[side][0]) return fallback;
    InfantryTypeClass const *pilot = infantry_named(s->pilot[side]);
    return pilot ? pilot : fallback;
}

// UnitClass::Take_Damage, the vehicle destroyed (Antares TechnoExt::SpawnSurvivors): its hijacker, crew and
// passengers get out or die. Replaces the game's code from the cargo kill to the crew.
void unit_survivors(UnitClass *unit, TechnoClass *killer, bool select, bool ignore_defenses)
{
    if (!unit) return;
    TechnoTypeClass const *type = unit->Techno_Type_Class();
    Survivors const *s = type ? types.find(type) : NULL;
    Coord const location = unit->PositionCoord;
    int rank = rank_of(unit);

    if (!ignore_defenses) {
        // The hijacker (the game's EnteredByInfType), with the game's random health.
        if (unit->EnteredByInfType != -1) {
            int which = (int)unit->EnteredByInfType;
            unit->EnteredByInfType = (InfantryType)-1;
            if (which >= 0 && which < InfantryTypes.Count() && unit->House && !unit->House->IsDefeated) {
                InfantryClass *hijacker = new InfantryClass(InfantryTypes[which], unit->House);
                hijacker->Strength = Scen->RandomNumber(5, hijacker->Class->MaxStrength / 2);
                if (!eject(hijacker, location, 144, select)) {
                    // never placed: deleted at once, as the game and Ares (GameDelete) do
                    hijacker->RegisterDestruction(killer);
                    delete hijacker;
                }
            }
        }

        int chance = s ? s->pilot_chance[rank] : -1;
        if (chance < 0) chance = (int)(Rule->CrewEscape * 100);
        if (type->IsCrew && chance > 0) {
            int crew = survivor_crew_count(unit);  // Survivor.Pilots
            for (int i = 0; i < crew; ++i) {
                InfantryTypeClass const *pilot_type = unit->Crew_Type();
                if (!pilot_type) continue;
                if (Scen->RandomNumber(1, 100) > chance) continue;
                InfantryClass *pilot = new InfantryClass(pilot_type, unit->House);
                pilot->Strength = pilot->Class->MaxStrength / 2;  // Ares: Health /= 2 of a new one
                if (pilot->Strength < 1) pilot->Strength = 1;
                pilot->Veterancy = unit->Veterancy;
                bool out = eject(pilot, location, 144, select);
                if (!out) {
                    pilot->RegisterDestruction(killer);
                    delete pilot;
                } else if (unit->Tag != NULL && unit->Tag->Is_To_Inherit()) {
                    pilot->Attach_Tag(unit->Tag);
                }
                if (s && log_on()) {
                    ++logged;
                    fprintf(stderr, "ares: survivor %s's crew %s %s (%d%%)\n", type->Name(), pilot_type->Name(), out ? "got out" : "died", chance);
                }
            }
        }
    }

    int passenger_chance = s ? s->passenger_chance[rank] : -1;
    while (unit->Cargo.Is_Something_Attached()) {
        FootClass *passenger = unit->RemoveFirstPassenger();
        if (!passenger) break;
        bool out = false;
        if (!ignore_defenses) {
            bool try_it = false;
            if (passenger_chance > 0) {
                try_it = Scen->RandomNumber(1, 100) <= passenger_chance;
            } else if (passenger_chance == -1) {
                MoveType mt = passenger->Can_Enter_Cell(&Map[unit->Get_Coord()]);
                try_it = (mt == MOVE_OK || mt == MOVE_MOVING_BLOCK);
            }
            out = try_it && eject(passenger, location, 128, select);
        }
        if (s && log_on()) {
            ++logged;
            fprintf(stderr, "ares: survivor %s's passenger %s %s (%d%%)\n", type->Name(),
                passenger->Techno_Type_Class() ? passenger->Techno_Type_Class()->Name() : "?", out ? "got out" : "died", passenger_chance);
        }
        if (!out) {
            passenger->RegisterDestruction(killer);
            passenger->Delete_Me();
        }
    }
}
}  // namespace ares
