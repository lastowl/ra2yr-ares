// SPDX-License-Identifier: BSD-4-Clause
// Ares's hunter seeker flight in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.HunterSeeker.cpp; Ext/Rules/Body.cpp HunterSeeker* keys),
// Copyright (c) 2008+, All Ares Contributors. The target pick (0x4CFE80) and the superweapon are
// ares_hunter.cpp's; this is how a HunterSeeker=yes unit flies to its target and blows up.
//   [General] HunterSeekerDetonateProximity= (leptons, 0): closer than this to its target (flat distance)
//   the seeker hits the target with its primary weapon's damage and warhead, takes the same itself, lights
//   the C4 flash and damages the area. HunterSeekerDescendProximity= (0): closer than this it sinks from its
//   flight level towards the target's height. HunterSeekerAscentSpeed= / HunterSeekerEmergeSpeed= (0):
//   leptons a frame it climbs in flight / while taking off. HunterSeekerDescentSpeed= (0): leptons a frame
//   it sinks. Mental Omega: 150, 700, 80, 6, 6 for its [SUNB] seeker.
//   A seeker drops a target that left the playfield, is iron curtained or warping out, and picks another
//   the same frame; one without a target never lands but goes on looking; one flying off the map still
//   hurts its target; while it chases, its destination and facing follow the target each frame.
// Not ported (Mental Omega sets none): the per-type [TechnoType] HunterSeeker* overrides; the target's
// tunnel position (Ares reads the seeker's own TubeIndex there, which a flying seeker never has).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "_map.h"
#include "map.h"
#include "cell.h"
#include "cast.h"
#include "combat.h"
#include "foot.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "weapon.h"
#include "geometry.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct HunterRules { int detonate = 0, descend = 0, ascent = 0, descent = 0, emerge = 0; };
HunterRules rules;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

bool is_seeker(FootClass const *foot)
{
    return foot && foot->Techno_Type_Class() && foot->Techno_Type_Class()->IsHunterSeeker;
}

// The pin's DirStruct::radians() (Antares Utilities/DirMath.h AresDir::ToRadians: 65535, sign-extended).
double dir_radians(DirType const &dir) { return (double)((short)dir.Facing - 65535 / 4) * -(6.283185307179586 / 65535); }

// AresDir::FromRadians.
DirType dir_from_radians(double rad)
{
    int value = (int)(rad * (65535 / 6.283185307179586));
    return DirType((int)(short)(65535 / 4 - value));
}

// Antares: the target found, the seeker climbs back to its flight level and attacks (shared by 0x4CCB84 and
// 0x4CE85A).
void acquire_and_go(FootClass *seeker, bool &landing, int &flight_level)
{
    if (seeker->TarCom) return;
    hunter_acquire(seeker);   // FlyLocomotionClass::Acquire_Hunter_Seeker_Target with Ares on
    if (!seeker->TarCom) return;
    landing = false;
    flight_level = seeker->Techno_Type_Class()->GetFlightLevel();
    ((RadioClass *)seeker)->Transmit_Message(RADIO_OVER_OUT);   // SendToFirstLink(NotifyUnlink)
    seeker->QueueMission(MISSION_ATTACK, false);
    seeker->Commence();
}

void hit(TechnoClass *target, FootClass *seeker, TechnoClass *source)
{
    WeaponTypeClass const *weapon = seeker->Get_Class_Weapon_Data(0)->Weapon;
    if (!weapon || !weapon->WarheadPtr) return;
    int damage = weapon->Attack;
    target->Take_Damage(damage, 0, weapon->WarheadPtr, source, true, true, NULL);
}
}  // namespace

// RulesClass's [General] (Antares RulesExt::LoadBeforeTypeData).
void hunterfly_read_rules(CCINIClass &ini)
{
    rules.detonate = ini.Get_Int("General", "HunterSeekerDetonateProximity", rules.detonate);
    rules.descend = ini.Get_Int("General", "HunterSeekerDescendProximity", rules.descend);
    rules.ascent = ini.Get_Int("General", "HunterSeekerAscentSpeed", rules.ascent);
    rules.descent = ini.Get_Int("General", "HunterSeekerDescentSpeed", rules.descent);
    rules.emerge = ini.Get_Int("General", "HunterSeekerEmergeSpeed", rules.emerge);
    static int told = 0;
    if (logging() && told++ < 2)
        fprintf(stderr, "ares: hunter seeker detonate %d descend %d ascent %d descent %d emerge %d\n", rules.detonate,
                rules.descend, rules.ascent, rules.descent, rules.emerge);
}

// FlyLocomotionClass::Process (Antares FlyLocomotionClass_ILocomotion_Process_HunterSeeker 0x4CCB84).
void hunter_fly_process(FootClass *seeker, bool &landing, int &flight_level)
{
    if (!is_seeker(seeker)) return;
    if (TechnoClass *target = As_Techno(seeker->TarCom)) {
        if (!target->IsInPlayfield || target->IsIronCurtained() || target->IsBeingWarpedOut()) seeker->Assign_Target(NULL);
    }
    acquire_and_go(seeker, landing, flight_level);
}

// FlyLocomotionClass::Process_Landing (Antares FlyLocomotionClass_UpdateLanding 0x4CE85A): a seeker never
// lands; the caller returns false.
void hunter_fly_landing(FootClass *seeker, bool &landing, int &flight_level)
{
    acquire_and_go(seeker, landing, flight_level);
}

// FlyLocomotionClass::Movement_AI (Antares FlyLocomotionClass_sub_4CD600_HunterSeeker_UpdateTarget 0x4CD9C8):
// the destination is the target's position (not under the ground), the facings point at it.
void hunter_fly_update_target(FootClass *seeker, Coord &destination)
{
    if (!is_seeker(seeker) || !seeker->TarCom) return;
    Coord at = seeker->TarCom->Center_Coord();
    int floor = Map.Get_Height_GL(at);
    if (at.Z < floor) at.Z = floor;
    destination = at;
    Coord from = seeker->Center_Coord();
    DirType dir = dir_from_radians(atan2((double)(from.Y - at.Y), (double)(at.X - from.X)));
    seeker->PrimaryFacing.Set(dir);
    seeker->SecondaryFacing.Set(dir);
}

// Movement_AI's climb (Antares FlyLocomotionClass_sub_4CD600_HunterSeeker_Ascent 0x4CDE64): the most a
// seeker climbs in a frame.
int hunter_ascent_speed(bool taking_off) { return taking_off ? rules.emerge : rules.ascent; }

// Movement_AI's descent (Antares 0x4CDF54).
int hunter_descent_speed() { return rules.descent; }

// FlyLocomotionClass::Nearing_Target (Antares FlyLocomotionClass_sub_4CEFB0_HunterSeeker 0x4CF3D0):
// 0 the game goes on, 1 the flight level is set (skip the game's), 2 the seeker blew up (return 0).
int hunter_fly_nearing(FootClass *seeker, Coord const &destination, int &flight_level, int speed)
{
    if (!is_seeker(seeker)) return 0;
    AbstractClass *target = seeker->TarCom;
    if (!target) return 0;
    TechnoTypeClass const *type = seeker->Techno_Type_Class();

    Coord here = seeker->Center_Coord();
    double dx = here.X - destination.X, dy = here.Y - destination.Y;
    int dist = (int)sqrt(dx * dx + dy * dy);

    if (dist >= rules.detonate) {
        if (dist < rules.descend) {
            // sink towards the target's height, more the closer it is
            int z = target->Center_Coord().Z;
            int floor = Map.Get_Height_GL(here);
            int height = floor + type->GetFlightLevel();
            double ratio = dist / (double)rules.descend;
            double lerp = z * (1.0 - ratio) + height * ratio;
            int level = (int)lerp - floor;
            if (level < 10) level = 10;
            flight_level = level;
            return 1;
        }
        // project the next steps at the current speed and facing: higher ground ahead pulls it back up
        if (speed > 0) {
            double value = dir_radians(seeker->PrimaryFacing.Current());
            double c = cos(value), s = sin(value);
            int max_height = 0, current_height = 0;
            Coord step = seeker->Center_Coord();
            for (int i = 0; i < 11; ++i) {
                CellClass &cell = Map[step];
                int z = cell.Center_Coord().Z + (cell.IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
                if (z > max_height) max_height = z;
                if (!i) current_height = z;
                step.X += (int)(c * speed);
                step.Y -= (int)(s * speed);
                if (!Map.In_Radar(step)) break;   // MapClass::In_Map_Coord 0x568350
            }
            if (max_height > current_height) {
                flight_level = type->GetFlightLevel();
                return 1;
            }
        }
        return 0;
    }

    // close enough
    TechnoClass *victim = As_Techno(target);
    if (!victim) return 0;
    WeaponTypeClass const *weapon = seeker->Get_Class_Weapon_Data(0)->Weapon;
    if (!weapon || !weapon->WarheadPtr) return 0;
    static int told = 0;
    if (logging() && told < 10) {
        ++told;
        fprintf(stderr, "ares: hunter seeker %s detonates on %s (%d leptons away)\n", type->Name(),
                victim->Techno_Type_Class()->Name(), dist);
    }
    hit(victim, seeker, seeker);
    hit(seeker, seeker, NULL);
    Coord at = seeker->Center_Coord();
    Combat_Lighting(at, weapon->Attack, Rule->C4Warhead);
    MapClass::DamageArea(at, weapon->Attack, seeker, weapon->WarheadPtr, true, NULL);
    return 2;
}

// FootClass::Per_Cell_Process (Antares FootClass_UpdatePosition_HunterSeeker 0x4D8D95): a seeker leaving
// the map for good still hurts its target.
void hunter_off_map(FootClass *seeker)
{
    if (!is_seeker(seeker)) return;
    if (TechnoClass *target = As_Techno(seeker->TarCom)) hit(target, seeker, seeker);
}
}  // namespace ares
