// SPDX-License-Identifier: BSD-4-Clause
// Ares's techno odds and ends, part A, in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.cpp: AircraftClass_Paradrop_Units 0x415CA6,
// AircraftClass_Paradrop_Carryall 0x415DF6, FootClass_ImbueLocomotor 0x7101CF, FootClass_Update_MoveSound
// 0x4DAA68, TechnoClass_SelectFiringVoice 0x7090A8, AircraftClass_Mi_Unload_Blocked 0x415544,
// FootClass_PointerGotInvalid_OccupierVehicleThief 0x4D9A83, and the KillDriver checks 0x471C96, 0x53C450,
// 0x73758A, 0x41946B, 0x6F6A58, 0x7087EB, 0x7091D6, 0x6F3283; Ext/TechnoType/Body.cpp VoiceIFVRepair),
// Copyright (c) 2008+, All Ares Contributors.
//   Paradropped vehicles land on the centre of the cell under the plane (not beside its path, where the
//     game checks and looks for a free spot first), and leave the plane's hold for good (no Transporter).
//   [TechnoType] VoiceIFVRepair=<sound>: the voice when ordered to attack with a repair weapon (negative
//     Damage). Unset: [AudioVisual] VoiceIFVRepair= for the type called FV only (the game's rule).
//     An elite unit without its elite attack voice uses the rookie one.
//   A unit being carried by a magnetic (IsLocomotor) weapon stops its move sound, and does not start it.
//   A landed transport aircraft whose passenger cannot get out keeps it (the game loses the passenger).
//   A VehicleThief keeps chasing a vehicle that goes out of sight (as an Occupier does a building).
//   A unit whose driver a KillDriver warhead killed (now owned by a passive house): takes no passengers,
//     shows no passenger pips, does not retaliate, acquire targets or scatter, and cannot be mind
//     controlled (CaptureManager and the Psychic Dominator). The flag lives with the trigger code's
//     techno state (ares_trigger.cpp, htmisca_driver_killed / htmisca_set_driver_killed).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "abstract.h"
#include "object.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "aircraft.h"
#include "airctype.h"
#include "unit.h"
#include "unittype.h"
#include "weapon.h"
#include "voc.h"
#include "_rand.h"
#include "ext_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct VoiceExt { int repair = -1; };
ExtMap<AbstractTypeClass, VoiceExt> voices;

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
}  // namespace

// ---- [TechnoType] VoiceIFVRepair (Antares TechnoTypeExt VoiceRepair).
void htmisca_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[32];
    if (!ini.Get_String(section, "VoiceIFVRepair", "", text, sizeof text) || !text[0]) return;
    int voice = (int)ini.Get_VocType(section, "VoiceIFVRepair", VOC_NONE);
    if (voice < 0) { voices.remove(&type); return; }
    voices.find_or_make(&type)->repair = voice;
}

void htmisca_type_removed(AbstractTypeClass const *type) { voices.remove(type); }

// TechnoClass::Response_Attack (Antares TechnoClass_SelectFiringVoice 0x7090A8): the voice to queue, or -1.
int htmisca_attack_voice(TechnoClass *techno, AbstractClass *target)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    int which = techno->What_Weapon_Should_I_Use(target);
    WeaponDataStruct const *data = techno->Get_Class_Weapon_Data(which);
    WeaponTypeClass const *weapon = data ? data->Weapon : NULL;
    int voice = -1;

    // repair
    if (weapon && weapon->Attack < 0) {
        VoiceExt const *e = voices.find(type);
        if (e) voice = e->repair;
        if (voice < 0 && !strcasecmp(type->Name(), "FV")) voice = Rule->VoiceIFVRepair;
        static int told = 0;
        if (e && voice >= 0) say(told, 5, "VoiceIFVRepair: %s says voice %d", type->Name(), voice);
    }

    // the elite voice falls back to the rookie one
    if (voice < 0) {
        if (which) {
            if (techno->Veterancy.Is_Elite()) voice = type->VoiceSecondaryEliteWeaponAttack;
            if (voice < 0) voice = type->VoiceSecondaryWeaponAttack;
        } else {
            if (techno->Veterancy.Is_Elite()) voice = type->VoicePrimaryEliteWeaponAttack;
            if (voice < 0) voice = type->VoicePrimaryWeaponAttack;
        }
    }

    // generic attack voice (the game's local random numbers: Antares draws from the game's synced ones)
    if (voice < 0 && type->VoiceAttack.Count()) voice = type->VoiceAttack.Pick(NonCriticalRandomNumber());
    return voice;
}

// ---- AircraftClass::Paradrop_Cargo (Antares 0x415CA6): a vehicle drops to the centre of the plane's cell.
bool htmisca_paradrop_unit(AircraftClass const *plane, FootClass const *passenger, Coord &drop)
{
    if (!plane || !passenger || passenger->Fetch_RTTI() != RTTI_UNIT) return false;
    Coord at = plane->Center_Coord();
    drop.X = (at.X & ~0xFF) + 0x80;
    drop.Y = (at.Y & ~0xFF) + 0x80;
    drop.Z = at.Z - 1;
    static int told = 0;
    say(told, 5, "paradrop: %s drops from %s at the cell centre (%d,%d,%d)", passenger->Techno_Type_Class()->Name(),
        plane->Techno_Type_Class()->Name(), drop.X, drop.Y, drop.Z);
    return true;
}

// Antares AircraftClass_Paradrop_Carryall 0x415DF6 (#1232): the dropped unit is out of the plane.
void htmisca_paradropped(FootClass *passenger)
{
    if (!passenger) return;
    passenger->Transporter = NULL;
    passenger->IsInTransport = false;
}

// ---- move sounds of a unit a magnetic weapon carries (Antares 0x7101CF, 0x4DAA68).
void htmisca_imbue_locomotor(FootClass *target)
{
    // EndLooping, not Stop: the loop is allowed to finish and fade
    if (target) target->MoveSoundAudioController.EndLooping();
}

// FootClass::AI, about to start the move sound: true (and the sound ended) while something carries the unit.
bool htmisca_move_sound_lifted(FootClass *foot)
{
    if (!foot || !foot->LocomotorSource) return false;
    foot->MoveSoundAudioController.EndLooping();
    static int told = 0;
    say(told, 5, "move sound: %s is carried, no move sound", foot->Techno_Type_Class()->Name());
    return true;
}

// ---- AircraftClass::Do_MISSION_UNLOAD (Antares AircraftClass_Mi_Unload_Blocked 0x415544): the passenger
// could not get out; it stays aboard and the plane idles.
void htmisca_unload_blocked(AircraftClass *plane, FootClass *unit)
{
    if (!plane || !unit) return;
    plane->Cargo.Attach(unit);
    plane->Enter_Idle_Mode(false, true);
    static int told = 0;
    say(told, 5, "unload: %s stays in %s (no room to get out)", unit->Techno_Type_Class()->Name(),
        plane->Techno_Type_Class()->Name());
}

// Antares AircraftClass_Mi_Unload_Blocked: an unloaded passenger has no transporter any more.
void htmisca_unloaded(FootClass *unit)
{
    if (unit) unit->Transporter = NULL;
}
}  // namespace ares
