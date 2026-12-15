// SPDX-License-Identifier: BSD-4-Clause
// Ares's smaller techno fixes in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.cpp: UnitClass_MarkOccupationBits 0x7441B6,
// UnitClass_UnmarkOccupationBits 0x744216, UnitClass_GetUIName_Space 0x746C55,
// TechnoClass_ReceiveDamage_OpenTopped 0x702A38, TechnoClass_PointerGotInvalid_SpawnCloakOwner 0x707B19,
// AircraftClass_Put_SpawnHigh 0x414338, SpawnManagerClass_Update_Buildings 0x6B72F9,
// SpawnManagerClass_CountDockedSpawns 0x6B7D50, SpawnManagerClass_Update_SpawnHigh 0x6B783B,
// AirstrikeClass_PointerGotInvalid_AirstrikeAbortSound 0x41D5AE, TechnoClass_DrawExtras_PowerOff 0x6F526C
// (the wrench part), UnitClass_CrushCell_CrushDamage 0x7418AA, TechnoTypeClass_GetPipMax_MindControl
// 0x7162B0), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType]
//   CrushDamage=<n>, CrushDamage.Rookie/.Veteran/.Elite=<n>   a unit crushing this object takes n damage
//                             (the victim's rank picks the value). Default 0.
//   CrushDamage.Warhead=<warhead>   the warhead of that damage. Default [CombatDamage] C4Warhead.
//   VoiceAirstrikeAbort=<sound>     played when the designator of an airstrike is lost (the designator's
//                             type, else the plane's, else [AudioVisual] AirstrikeAbortSound).
//   [General] EnemyWrench=yes|no    enemies see the repair wrench on a building that is not cloaked.
// Always on (no key): a unit remembers which occupation bit (bridge or ground) it set and clears that one
// too; a gunner's name and the IFV's are joined by a space only when both are there; a building retaliates
// on the open-topped transport rather than on the passenger that fired; a spawner's spawns are not
// dropped when the spawner only cloaks; spawned aircraft appear where they are launched (high); spawn
// missiles of a building skip the moving-owner test (which assumed a vehicle); dead spawns about to be
// rebuilt count as docked; spawns return to the cell under an airborne spawner; the mind control pip count
// comes from the first mind control weapon (primary, else secondary), not blindly from the primary.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "rules.h"
#include "_rules.h"
#include "abstract.h"
#include "aircraft.h"
#include "airctype.h"
#include "airstrike.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"
#include "warhead.h"
#include "weapon.h"
#include "msanim.h"
#include "ext_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

extern HouseClass *DAT_00AC1198;   // the observer's house (Antares HouseClass::Observer)

namespace ares {
namespace {

struct TypeExt {
    int crush[3] = {0, 0, 0};                    // CrushDamage per rank: rookie, veteran, elite
    bool crush_warhead_set = false;              // CrushDamage.Warhead given (none: no damage)
    WarheadTypeClass const *crush_warhead = nullptr;
    int abort_voice = -2;                        // VoiceAirstrikeAbort; -2 unset, -1 none
};
ExtMap<TechnoTypeClass, TypeExt> types;

struct Occupation {
    bool alt;                                    // Antares TechnoExt::AltOccupation: the bridge bit was set
};
ExtMap<TechnoClass, Occupation> occupation;

bool enemy_wrench = true;                        // [General] EnemyWrench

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

bool blank(char const *name) { return !stricmp(name, "none") || !stricmp(name, "<none>"); }

bool read_int(CCINIClass &ini, char const *s, char const *key, int &value)
{
    char buffer[32];
    if (!text(ini, s, key, buffer, sizeof buffer)) return false;
    value = ini.Get_Int(s, key, value);
    return true;
}

TypeExt const *ext(TechnoTypeClass const *type) { return type ? types.find(type) : nullptr; }

// Antares CDTimerClass StartTime / TimeLeft: the raw fields, not the remaining time.
struct TimerPeek : CDTimerClass<FrameTimerClass> {
    static int started(CDTimerClass<FrameTimerClass> const &t) { return static_cast<TimerPeek const &>(t).BasicTimerClass<FrameTimerClass>::Started; }
    static int delay(CDTimerClass<FrameTimerClass> const &t) { return static_cast<TimerPeek const &>(t).DelayTime; }
};

}  // namespace

void htmiscb_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    TypeExt e;
    bool any = false;
    char buffer[64];

    // Promotable<int> "CrushDamage.%s": the plain key sets all three, then the ranks.
    int all = 0;
    if (read_int(ini, s, "CrushDamage", all)) {
        e.crush[0] = e.crush[1] = e.crush[2] = all;
        any = true;
    }
    any |= read_int(ini, s, "CrushDamage.Rookie", e.crush[0]);
    any |= read_int(ini, s, "CrushDamage.Veteran", e.crush[1]);
    any |= read_int(ini, s, "CrushDamage.Elite", e.crush[2]);
    if (text(ini, s, "CrushDamage.Warhead", buffer, sizeof buffer)) {
        e.crush_warhead_set = true;
        e.crush_warhead = blank(buffer) ? nullptr : WarheadTypeClass::Find_Or_Make(buffer);
        any = true;
    }
    if (text(ini, s, "VoiceAirstrikeAbort", buffer, sizeof buffer)) {
        if (blank(buffer)) {
            e.abort_voice = -1;
            any = true;
        } else {
            int found = VocClass::FindIndex(buffer);
            if (found >= 0) {
                e.abort_voice = found;
                any = true;
            }
        }
    }

    if (any) *types.find_or_make(&type) = e;
    else types.remove(&type);
}

void htmiscb_type_removed(AbstractTypeClass const *type)
{
    types.remove((TechnoTypeClass const *)type);
}

void htmiscb_read_rules(CCINIClass &ini)
{
    enemy_wrench = ini.Get_Bool("General", "EnemyWrench", true);
}

void htmiscb_techno_removed(TechnoClass const *techno)
{
    occupation.remove(techno);
}

void htmiscb_after_load()
{
    // the remembered occupation bits are not in the save: the game's own rule clears from now on.
    occupation.clear();
}

// ---- UnitClass_MarkOccupationBits / UnmarkOccupationBits (0x7441B6 / 0x744216).
void htmiscb_occupy_marked(UnitClass const *unit, bool alt)
{
    occupation.find_or_make(unit)->alt = alt;
}

// The bit Set_Occupy_Bit last set (1 the bridge's, 0 the ground's), forgotten; -1 if none is known.
int htmiscb_occupy_take(UnitClass const *unit)
{
    Occupation *o = occupation.find(unit);
    if (!o) return -1;
    int alt = o->alt ? 1 : 0;
    occupation.remove(unit);
    return alt;
}

// ---- UnitClass_GetUIName_Space (0x746C55): "<gunner> <unit>", the space only when both have a name.
wchar_t const *htmiscb_gunner_name(wchar_t *out, int size, wchar_t const *gunner, wchar_t const *name)
{
    int n = 0;
    auto put = [&](wchar_t const *s) {
        for (; s && *s && n < size - 1; ++s) out[n++] = *s;
    };
    put(gunner);
    if (name && *name && gunner && *gunner && n < size - 1) out[n++] = L' ';
    put(name);
    out[n] = 0;
    return out;
}

// ---- TechnoClass_ReceiveDamage_OpenTopped (0x702A38): retaliate as if the transport had fired.
TechnoClass *htmiscb_retaliator(TechnoClass *source)
{
    if (source && source->InOpenToppedTransport && source->Transporter) {
        static int told = 0;
        say(told, 5, "OpenTopped: retaliating against the transport %s, not its passenger %s",
            source->Transporter->Techno_Type_Class()->Name(), source->Techno_Type_Class()->Name());
        return source->Transporter;
    }
    return source;
}

// ---- SpawnManagerClass_Update_Buildings (0x6B72F9): a building's spawn missiles skip the moving test.
bool htmiscb_spawn_owner_is_building(TechnoClass const *owner)
{
    return owner && owner->Fetch_RTTI() == RTTI_BUILDING;
}

// ---- SpawnManagerClass_CountDockedSpawns (0x6B7D50): a dead spawn whose rebuild timer was started with
// no delay counts as docked (Antares: Status == Dead && SpawnTimer.StartTime >= 0 && !SpawnTimer.TimeLeft).
bool htmiscb_dead_spawn_docked(CDTimerClass<FrameTimerClass> const &timer)
{
    return TimerPeek::started(timer) >= 0 && !TimerPeek::delay(timer);
}

// ---- SpawnManagerClass_Update_SpawnHigh (0x6B783B): spawns return to the cell under an airborne spawner.
AbstractClass *htmiscb_spawn_return_to(TechnoClass *owner)
{
    if (owner->HeightAGL > 0) return (AbstractClass *)owner->Get_Cell_Ptr();
    return owner;
}

// ---- AirstrikeClass_PointerGotInvalid_AirstrikeAbortSound (0x41D5AE).
int htmiscb_airstrike_abort_sound(AirstrikeClass const *strike)
{
    int index = Rule->AirstrikeAbortSound;
    if (strike->FirstObject) {
        TypeExt const *e = ext(strike->FirstObject->Techno_Type_Class());
        if (e && e->abort_voice != -2) index = e->abort_voice;
    }
    if (strike->Owner) {
        TypeExt const *e = ext(strike->Owner->Techno_Type_Class());
        if (e && e->abort_voice != -2) index = e->abort_voice;
    }
    if (index != Rule->AirstrikeAbortSound) {
        static int told = 0;
        say(told, 5, "VoiceAirstrikeAbort: airstrike aborted, sound %d", index);
    }
    return index;
}

// ---- TechnoClass_DrawExtras_PowerOff (0x6F526C), the repair wrench: allies and observers see it; enemies
// only on an uncloaked building and with [General] EnemyWrench=yes; never while it is chronoshifted away.
// (The power-off marker of that hook needs Ares's TogglePower, which this port does not have; Mental
// Omega sets TogglePowerAllowed=no.)
bool htmiscb_show_wrench(TechnoClass const *building)
{
    if (building->IsBeingWarpedOut() || building->WarpingOut) return false;
    if (PlayerPtr && (PlayerPtr->Is_Ally(building->House) || PlayerPtr == DAT_00AC1198)) return true;
    bool show = building->Cloak == UNCLOAKED && enemy_wrench;
    if (!show) {
        static int told = 0;
        say(told, 5, "EnemyWrench: repair wrench on %s hidden from the enemy", building->Techno_Type_Class()->Name());
    }
    return show;
}

// The wrench's frame: all of its frames over `speed` game frames (the game's 6 * (f % s) / (s - 1)
// reached frame 6 of a six-frame shape).
int htmiscb_wrench_frame(int speed)
{
    SHPStruct const *shape = (SHPStruct const *)BuildingTypeClass::WrenchShapes;
    int count = shape ? shape->Get_Count() : 6;
    return count * (Frame % speed) / speed;
}

// ---- UnitClass_CrushCell_CrushDamage (0x7418AA): the crusher takes the victim's CrushDamage.
void htmiscb_crush_damage(UnitClass *crusher, ObjectClass *victim)
{
    if (!victim || !(victim->AbstractFlags & 1)) return;   // a techno
    TechnoClass *techno = (TechnoClass *)victim;
    TypeExt const *e = ext(techno->Techno_Type_Class());
    if (!e) return;
    WarheadTypeClass const *warhead = e->crush_warhead_set ? e->crush_warhead : Rule->C4Warhead;
    int rank = techno->Veterancy.Is_Elite() ? 2 : techno->Veterancy.Is_Veteran() ? 1 : 0;
    int damage = e->crush[rank];
    if (warhead && damage) {
        static int told = 0;
        say(told, 10, "CrushDamage: %s takes %d crushing %s", crusher->Techno_Type_Class()->Name(), damage,
            techno->Techno_Type_Class()->Name());
        crusher->Take_Damage(damage, 0, warhead, NULL, false, false, NULL);
    }
}

// ---- TechnoTypeClass_GetPipMax_MindControl (0x7162B0): PipScale=MindControl counts the first mind
// control weapon's Damage (primary, else secondary); 0 if neither controls minds.
int htmiscb_mind_pips(TechnoTypeClass const *type)
{
    auto mind = [](WeaponTypeClass const *w) {
        return (w && w->WarheadPtr && w->WarheadPtr->MindControl) ? w->Attack : 0;
    };
    int count = mind(type->Weapons[0].Weapon);
    if (count <= 0) count = mind(type->Weapons[1].Weapon);
    return count;
}

}  // namespace ares
