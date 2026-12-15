// SPDX-License-Identifier: BSD-4-Clause
// Ares's unit behaviour keys in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/TechnoType/Body.cpp LoadFromINIFile, Ext/TechnoType/Hooks.cpp GroupAs,
// Ext/TechnoType/Hooks.UIName.cpp, Ext/House/Hooks.KeepAlive.cpp, Ext/House/Hooks.cpp
// HouseClass_Update_HasBeenDefeated, Ext/House/Body.cpp KeepThisAlive, Ext/Techno/Hooks.cpp,
// Hooks.Ammo.cpp, Hooks.Cloak.cpp, Hooks.Turrets.cpp, Hooks.Gap.cpp, Hooks.Insignia.cpp,
// Hooks.Veterancy.cpp, Ext/Infantry/Hooks.cpp, Misc/Locomotors.cpp), Copyright (c) 2008+, All Ares
// Contributors.
//   [TechnoType]
//   KeepAlive=yes|no          whether the object keeps its house in the game. Default: buildings that
//                             score (not Insignificant, not DontScore) do, units do not. A house with
//                             none left loses once it also has no unit, infantry or aircraft on the map
//                             (Ares's rewrite of the defeat check; Short Game: no BaseUnit either).
//   GroupAs=<id>              select-by-type (double click, T key) treats the type as <id>.
//   TurretROT=<n>             the turret turns at n, not at ROT (units, aircraft, a carryall's drop).
//   DecloakSound=<sound>      played on uncloaking ([AudioVisual] DecloakSound=, then CloakSound=).
//   NoManualFire=yes          the player cannot order it to attack (object or cell).
//   ReloadAmount=<n>, EmptyReloadAmount=<n>  rounds reloaded per reload (clamped to 0..Ammo).
//   NoAmmoWeapon=<i>, NoAmmoAmount=<n>       weapon used once Ammo <= n.
//   CanPassiveAquire.Guard=no / .Cloak=no    a player's unit on guard does not pick its own targets
//                             (.Cloak: only while cloakable).
//   CivilianEnemy=yes         auto-targeted like an enemy even when civilian/insignificant.
//   OmniCrusher.Aggressive=no an OmniCrusher does not drive at its target to crush it.
//   AirRate=<n>               in the air its voxel animation steps every n frames.
//   CrashSpin=no              no spinning when crashing.
//   NoSelfGuardArea=yes       a healer clicking itself gets no guard-area order.
//   EnemyUIName=<csf>         the name enemies see on the building (not if they spied it).
//   FakeOf=<type>             the selection's worth counts the faked type's cost.
//   IsCow=, IsDesolator=      the cow idle animation / the desolator deploy fire (default: ID COW/DESO).
//   RadialIndicatorRadius=<n> the radial indicator's radius (buildings, and now units too).
//   FallRate.Parachute/NoParachute/ParachuteMax/NoParachuteMax  falling speed per frame and its limit.
//   Promote.VeteranFlash=<n>  flash frames on becoming a veteran ([General] VeteranFlashTimer=).
//   Insignia.ShowEnemy=       enemies see the rank insignia ([General] EnemyInsignia=).
//   [General] TypeSelectUseDeploy=, VeteranFlashTimer=, EnemyInsignia=; [AudioVisual] DecloakSound=.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "session.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "unit.h"
#include "unittype.h"
#include "infantry.h"
#include "infatype.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "stringtable.h"
#include "voc.h"
#include "weapon.h"
#include "ext_map.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

extern HouseClass *DAT_00AC1198;   // the observer's house (Antares HouseClass::Observer)

namespace ares {
namespace {
enum { UNSET = INT_MIN };

struct TypeExt {
    char group[32] = "";
    char decloak[32] = "";
    char enemy_ui_name[32] = "";
    char fake_of[32] = "";
    signed char keep_alive = -1, is_cow = -1, is_deso = -1, show_enemy = -1;
    bool no_manual_fire = false, guard_acquire = true, cloak_acquire = true, civilian_enemy = false;
    bool omni_aggressive = true, crash_spin = true, no_self_guard = false;
    int turret_rot = UNSET;
    int reload_amount = 1, empty_reload = UNSET, no_ammo_weapon = -1, no_ammo_amount = 0;
    int air_rate = 0;
    int radial = UNSET, gap_radius = 0;
    int fall_para = 1, fall_nopara = 1, fall_para_max = UNSET, fall_nopara_max = UNSET;
    int veteran_flash = UNSET;
};
ExtMap<TechnoTypeClass, TypeExt> types;

struct Rules {
    char decloak[32] = "";
    bool type_select_use_deploy = true;
    bool enemy_insignia = true;
    int veteran_flash = 0;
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

bool blank(char const *name) { return !stricmp(name, "none") || !stricmp(name, "<none>"); }

// A sound name as Ares reads one (ValueableIdx<VocClass>): none is no sound, an unknown name is unset.
bool sound_index(char const *name, int &index)
{
    if (!name[0]) return false;
    if (blank(name)) { index = -1; return true; }
    int found = VocClass::FindIndex(name);
    if (found < 0) return false;
    index = found;
    return true;
}

void read_int(CCINIClass &ini, char const *s, char const *key, int &value)
{
    char buffer[32];
    if (text(ini, s, key, buffer, sizeof buffer)) value = ini.Get_Int(s, key, value);
}

void read_bool(CCINIClass &ini, char const *s, char const *key, bool &value)
{
    char buffer[32];
    if (text(ini, s, key, buffer, sizeof buffer)) value = ini.Get_Bool(s, key, value);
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

TypeExt const *ext(TechnoTypeClass const *type) { return type ? types.find(type) : NULL; }
TypeExt const *ext(TechnoClass const *techno) { return techno ? ext(techno->Techno_Type_Class()) : NULL; }

template<class T> TechnoTypeClass *find_in(DynamicVectorClass<T *> &list, char const *name)
{
    for (int i = 0; i < list.Count(); ++i)
        if (list[i] && !stricmp(list[i]->Name(), name)) return list[i];
    return NULL;
}

TechnoTypeClass *find_techno_type(char const *name)
{
    if (TechnoTypeClass *t = find_in(BuildingTypes, name)) return t;
    if (TechnoTypeClass *t = find_in(UnitTypes, name)) return t;
    if (TechnoTypeClass *t = find_in(InfantryTypes, name)) return t;
    return find_in(AircraftTypes, name);
}
}  // namespace

void technobeh_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    static char const *const keys[] = {"KeepAlive", "GroupAs", "TurretROT", "DecloakSound", "NoManualFire",
        "ReloadAmount", "EmptyReloadAmount", "NoAmmoWeapon", "NoAmmoAmount", "CanPassiveAquire.Guard",
        "CanPassiveAquire.Cloak", "CivilianEnemy", "OmniCrusher.Aggressive", "AirRate", "CrashSpin",
        "NoSelfGuardArea", "EnemyUIName", "FakeOf", "IsCow", "IsDesolator", "RadialIndicatorRadius",
        "GapRadiusInCells", "FallRate.Parachute", "FallRate.NoParachute", "FallRate.ParachuteMax",
        "FallRate.NoParachuteMax", "Promote.VeteranFlash", "Insignia.ShowEnemy"};
    char const *s = type.Name();
    char buffer[64];
    bool any = false;
    for (char const *key : keys)
        if (text(ini, s, key, buffer, sizeof buffer)) { any = true; break; }
    if (!any) return;
    TypeExt &e = *types.find_or_make(&type);
    read_tri(ini, s, "KeepAlive", e.keep_alive);
    read_name(ini, s, "GroupAs", e.group, sizeof e.group);
    read_int(ini, s, "TurretROT", e.turret_rot);
    read_name(ini, s, "DecloakSound", e.decloak, sizeof e.decloak);
    read_bool(ini, s, "NoManualFire", e.no_manual_fire);
    read_int(ini, s, "ReloadAmount", e.reload_amount);
    read_int(ini, s, "EmptyReloadAmount", e.empty_reload);
    read_int(ini, s, "NoAmmoWeapon", e.no_ammo_weapon);
    read_int(ini, s, "NoAmmoAmount", e.no_ammo_amount);
    read_bool(ini, s, "CanPassiveAquire.Guard", e.guard_acquire);
    read_bool(ini, s, "CanPassiveAquire.Cloak", e.cloak_acquire);
    read_bool(ini, s, "CivilianEnemy", e.civilian_enemy);
    read_bool(ini, s, "OmniCrusher.Aggressive", e.omni_aggressive);
    read_int(ini, s, "AirRate", e.air_rate);
    read_bool(ini, s, "CrashSpin", e.crash_spin);
    read_bool(ini, s, "NoSelfGuardArea", e.no_self_guard);
    read_name(ini, s, "EnemyUIName", e.enemy_ui_name, sizeof e.enemy_ui_name);
    read_name(ini, s, "FakeOf", e.fake_of, sizeof e.fake_of);
    read_tri(ini, s, "IsCow", e.is_cow);
    read_tri(ini, s, "IsDesolator", e.is_deso);
    read_int(ini, s, "RadialIndicatorRadius", e.radial);
    read_int(ini, s, "GapRadiusInCells", e.gap_radius);
    read_int(ini, s, "FallRate.Parachute", e.fall_para);
    read_int(ini, s, "FallRate.NoParachute", e.fall_nopara);
    read_int(ini, s, "FallRate.ParachuteMax", e.fall_para_max);
    read_int(ini, s, "FallRate.NoParachuteMax", e.fall_nopara_max);
    read_int(ini, s, "Promote.VeteranFlash", e.veteran_flash);
    read_tri(ini, s, "Insignia.ShowEnemy", e.show_enemy);
}

void technobeh_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// RulesClass's read (Antares RulesExt::ExtData::LoadBeforeTypeData).
void technobeh_read_rules(CCINIClass &ini)
{
    read_name(ini, "AudioVisual", "DecloakSound", rules.decloak, sizeof rules.decloak);
    read_bool(ini, "General", "TypeSelectUseDeploy", rules.type_select_use_deploy);
    read_bool(ini, "General", "EnemyInsignia", rules.enemy_insignia);
    read_int(ini, "General", "VeteranFlashTimer", rules.veteran_flash);
    trigger_read_rules(ini);
    htech_read_rules(ini);
    rtechno_read_rules(ini);
}

// ---- KeepAlive and the defeat check (Antares 0x4FF563/0x4FF71B, 0x4F8EBD).
// Ares counts the KeepAlive objects as HouseClass::Tracking_Add/Remove go by; the same set is every
// techno the house tracks (CountedAsOwned) whose type keeps it alive, counted here when asked.
static bool keeps_alive(TechnoClass const *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    bool keep = techno->Fetch_RTTI() == RTTI_BUILDING;
    if (type->IsInsignificant || type->DontScore) keep = false;
    TypeExt const *e = ext(type);
    if (e && e->keep_alive >= 0) keep = e->keep_alive != 0;
    return keep;
}

template<class T> static bool any_foot_on_map(DynamicVectorClass<T *> &list, HouseClass const *house)
{
    for (int i = 0; i < list.Count(); ++i) {
        T const *foot = list[i];
        if (foot && foot->House == house && (!foot->IsInLimbo || foot->ParasiteImUsing != NULL)) return true;
    }
    return false;
}

// HouseExt KeepAliveCount / KeepAliveBuildingsCount, counted when asked (the trigger events 87/88).
int keep_alive_count(HouseClass const *house, bool buildings_only)
{
    if (!house) return 0;
    int count = 0;
    for (int i = 0; i < Technos.Count(); ++i) {
        TechnoClass const *t = Technos[i];
        if (!t || t->House != house || !t->CountedAsOwned || !keeps_alive(t)) continue;
        if (buildings_only && t->Fetch_RTTI() != RTTI_BUILDING) continue;
        ++count;
    }
    return count;
}

// HouseClass::AI: whether the house has lost (Antares HouseClass_Update_HasBeenDefeated).
bool keep_alive_defeated(HouseClass *house)
{
    for (int i = 0; i < Technos.Count(); ++i) {
        TechnoClass const *t = Technos[i];
        if (t && t->House == house && t->CountedAsOwned && keeps_alive(t)) return false;
    }
    bool alive = false;
    if (Session.Options.ShortGame) {
        for (int i = 0; i < Rule->BaseUnit.Count() && !alive; ++i)
            if (Rule->BaseUnit[i] && house->UQuantity.Value(Rule->BaseUnit[i]->HeapID)) alive = true;
    } else {
        alive = (house->AUQuantity.Total() && any_foot_on_map(Units, house))
             || (house->AIQuantity.Total() && any_foot_on_map(Infantry, house))
             || (house->AAQuantity.Total() && any_foot_on_map(Aircraft, house));
    }
    static int told = 0;
    if (!alive) say(told, 10, "KeepAlive: %s has nothing left that keeps it alive: defeated", house->Class->Name());
    return !alive;
}

// ---- GroupAs (Antares 0x7327AA, 0x732C30, 0x732D47, 0x4ABD6C/0x4ABD9D/0x4ABE58, 0x6DA665).
char const *group_id(ObjectTypeClass const *type)
{
    if (!type) return "";
    TypeExt const *e = types.find((TechnoTypeClass const *)type);
    return e && e->group[0] ? e->group : type->Name();
}

bool group_matches(TechnoClass const *techno, char const *name)
{
    return techno && name && !stricmp(group_id(techno->Class_Of()), name);
}

// The type-select key's list of names: each selected object's group, and (TypeSelectUseDeploy) the groups
// of what it deploys or undeploys into.
void group_collect(DynamicVectorClass<char const *> *list)
{
    auto add = [list](ObjectTypeClass const *type) {
        if (!type) return;
        char const *id = group_id(type);
        for (int i = 0; i < list->Count(); ++i)
            if (!stricmp((*list)[i], id)) return;
        list->Add(id);
    };
    for (int i = 0; i < CurrentObject.Count(); ++i) {
        ObjectClass *object = CurrentObject[i];
        TechnoTypeClass const *type = object ? object->Techno_Type_Class() : NULL;
        if (!type) continue;
        add(type);
        if (rules.type_select_use_deploy) {
            add(type->DeploysInto);
            add(type->UndeploysInto);
        }
    }
    static int told = 0;
    if (list->Count()) say(told, 10, "GroupAs: type select by %s (%d names)", (*list)[0], list->Count());
}

// ---- TurretROT (Antares 0x413FFA, 0x735584, 0x416C3A).
int turret_rot(TechnoTypeClass const *type)
{
    TypeExt const *e = ext(type);
    if (e && e->turret_rot != UNSET) {
        static int told = 0;
        say(told, 10, "TurretROT: %s turret %d (ROT %d)", type->Name(), e->turret_rot, type->ROT);
        return e->turret_rot;
    }
    return type->ROT;
}

// AircraftClass::Drop_Off_Cargo: the dropped unit's rates of turn again.
void carryall_dropped(FootClass *cargo)
{
    if (!cargo) return;
    TechnoTypeClass const *type = cargo->Techno_Type_Class();
    cargo->PrimaryFacing.Set_ROT(type->ROT);
    cargo->SecondaryFacing.Set_ROT(turret_rot(type));
}

// ---- DecloakSound (Antares 0x70375B).
int decloak_sound(TechnoClass const *techno)
{
    int sound = Rule->CloakSound;
    sound_index(rules.decloak, sound);
    TypeExt const *e = ext(techno);
    if (e) sound_index(e->decloak, sound);
    static int told = 0;
    if (sound != Rule->CloakSound) say(told, 10, "DecloakSound: %s uncloaks with sound %d", techno->Techno_Type_Class()->Name(), sound);
    return sound;
}

// ---- NoManualFire (Antares 0x700536, 0x7008D4).
bool no_manual_fire(TechnoClass const *techno)
{
    TypeExt const *e = ext(techno);
    if (!e || !e->no_manual_fire) return false;
    static int told = 0;
    say(told, 10, "NoManualFire: %s takes no attack order", techno->Techno_Type_Class()->Name());
    return true;
}

// ---- Ammo (Antares 0x6FB05B, 0x6F3410).
void reload_amount(TechnoClass *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    TypeExt const *e = ext(type);
    int amount = e ? e->reload_amount : 1;
    if (e && !techno->Ammo && e->empty_reload != UNSET) amount = e->empty_reload;
    int ammo = techno->Ammo + amount;
    techno->Ammo = ammo < 0 ? 0 : ammo > type->MaxAmmo ? type->MaxAmmo : ammo;
    static int told = 0;
    if (amount != 1) say(told, 10, "ReloadAmount: %s reloads %d, now %d", type->Name(), amount, techno->Ammo);
}

int no_ammo_weapon(TechnoClass const *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (type->MaxAmmo < 0) return -1;
    TypeExt const *e = ext(type);
    if (!e || e->no_ammo_weapon < 0 || techno->Ammo > e->no_ammo_amount) return -1;
    static int told = 0;
    say(told, 10, "NoAmmoWeapon: %s at %d ammo uses weapon %d", type->Name(), techno->Ammo, e->no_ammo_weapon);
    return e->no_ammo_weapon;
}

// ---- CivilianEnemy (Antares 0x6F826E): the civilian and insignificant tests are skipped.
bool civilian_enemy(TechnoTypeClass const *type)
{
    TypeExt const *e = ext(type);
    return e && e->civilian_enemy;
}

// ---- CanPassiveAquire.Guard / .Cloak (Antares FootClass_SelectAutoTarget_Cloaked, 0x4D9920).
bool passive_acquire_blocked(FootClass const *foot)
{
    if (!foot->House->FUN_0050B730() || foot->CurrentMission != MISSION_GUARD) return false;
    TypeExt const *e = ext(foot);
    if (!e) return false;
    bool blocked = !e->guard_acquire
        || (!e->cloak_acquire && (foot->Is_Allowed_To_Recloak() || foot->Has_Ability(ABILITY_CLOAK)));
    static int told = 0;
    if (blocked) say(told, 10, "CanPassiveAquire: %s on guard picks no target", foot->Techno_Type_Class()->Name());
    return blocked;
}

// ---- OmniCrusher.Aggressive (Antares 0x741613).
bool omni_crusher_aggressive(TechnoTypeClass const *type)
{
    TypeExt const *e = ext(type);
    return !e || e->omni_aggressive;
}

// ---- AirRate (Antares FootClass_Update_AnimRate, 0x4DA8B2): 0 the game decides, -1 no step, 1 a step.
int air_rate_step(FootClass const *foot)
{
    TypeExt const *e = ext(foot);
    if (!e || e->air_rate <= 0) return 0;
    if (foot->IsBeingWarpedOut() || foot->IsWarpingIn() || foot->IsAttackedByLocomotor) return -1;
    if (foot->Get_Height_AGL() <= 0) return 0;
    return (Frame % e->air_rate) ? -1 : 1;
}

// ---- CrashSpin (Antares 0x4DECAE).
bool crash_spin(FootClass const *foot)
{
    TypeExt const *e = ext(foot);
    if (!e || e->crash_spin) return true;
    static int told = 0;
    say(told, 10, "CrashSpin: %s crashes without spinning", foot->Techno_Type_Class()->Name());
    return false;
}

// ---- NoSelfGuardArea (Antares 0x51E748).
bool no_self_guard_area(TechnoClass const *techno)
{
    TypeExt const *e = ext(techno);
    return e && e->no_self_guard;
}

// ---- EnemyUIName (Antares BuildingClass_GetUIName, 0x459ED0).
wchar_t const *enemy_ui_name(BuildingClass const *building)
{
    TypeExt const *e = ext(building);
    if (!e || !e->enemy_ui_name[0] || !PlayerPtr) return NULL;
    if (PlayerPtr == DAT_00AC1198 || PlayerPtr->Is_Ally((ObjectClass const *)building)) return NULL;
    if (building->SpiedBy & (1u << PlayerPtr->Class->House)) return NULL;
    static int told = 0;
    say(told, 10, "EnemyUIName: %s shown to an enemy as %s", building->Techno_Type_Class()->Name(), e->enemy_ui_name);
    return StringTable::LoadString(e->enemy_ui_name, NULL, __FILE__, __LINE__);
}

// ---- FakeOf (Antares 0x731E08): what the selection is worth.
ObjectTypeClass const *fake_of(ObjectTypeClass const *type)
{
    TypeExt const *e = type ? types.find((TechnoTypeClass const *)type) : NULL;
    if (!e || !e->fake_of[0]) return type;
    TechnoTypeClass *real = find_techno_type(e->fake_of);
    if (!real) return type;
    static int told = 0;
    say(told, 10, "FakeOf: %s is worth what %s costs", type->Name(), real->Name());
    return real;
}

// ---- IsCow / IsDesolator (Antares 0x51CE9A, 0x51F76D, 0x52138C, 0x5215F9).
bool is_cow(TechnoClass const *techno)
{
    TypeExt const *e = ext(techno);
    if (e && e->is_cow >= 0) return e->is_cow != 0;
    return !strcmp(techno->Techno_Type_Class()->Name(), "COW");
}

bool is_desolator(TechnoClass const *techno)
{
    TypeExt const *e = ext(techno);
    bool deso = e && e->is_deso >= 0 ? e->is_deso != 0 : !strcmp(techno->Techno_Type_Class()->Name(), "DESO");
    static int told = 0;
    if (deso) say(told, 10, "IsDesolator: %s deploy-fires as a desolator", techno->Techno_Type_Class()->Name());
    return deso;
}

// ---- RadialIndicatorRadius (Antares 0x4566B0 buildings, 0x41BE80 the others).
bool radial_indicator_radius(TechnoTypeClass const *type, int &radius)
{
    TypeExt const *e = ext(type);
    if (!e || e->radial == UNSET) return false;
    radius = e->radial;
    return true;
}

// Tactical::Draw_Radial_Indicators, for a selected object that is no building (the game draws none).
void draw_radial(ObjectClass *object)
{
    if (!object || !(object->AbstractFlags & 1) || object->Fetch_RTTI() == RTTI_BUILDING) return;
    TechnoClass *techno = (TechnoClass *)object;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (!type || !type->IsHasRadialIndicator || techno->Deactivated) return;
    if (!techno->House->Is_Player_Control()) return;
    TypeExt const *e = ext(type);
    int radius;
    if (e && e->radial != UNSET) {
        radius = e->radial;
    } else if (type->GapGenerator) {
        radius = e ? e->gap_radius : 0;
    } else {
        WeaponDataStruct const *weapon = techno->GetTurretWeapon();
        if (!weapon || !weapon->Weapon || weapon->Weapon->Range <= 0) return;
        radius = weapon->Weapon->Range / 256;
    }
    if (radius <= 0) return;
    DrawRadialIndicator(techno->Center_Coord(), techno->House->RemapColorRGB, (float)radius, false, true, false, true);
    static int told = 0;
    say(told, 5, "RadialIndicatorRadius: %s draws a radius of %d", type->Name(), radius);
}

// ---- FallRate.* (Antares ObjectClass_Update_MaxFallRate, 0x5F3FB2): the object's fall this frame.
void fall_rate(ObjectClass *object)
{
    TechnoTypeClass const *type = (object->AbstractFlags & 1) ? object->Techno_Type_Class() : NULL;
    bool parachuted = type ? object->Parachute != NULL : object->IsAnimAttached;
    int rate = 1;
    int most = parachuted ? Rule->ParachuteMaxFallRate : Rule->NoParachuteMaxFallRate;
    if (TypeExt const *e = ext(type)) {
        rate = parachuted ? e->fall_para : e->fall_nopara;
        int over = parachuted ? e->fall_para_max : e->fall_nopara_max;
        if (over != UNSET) {
            most = over;
            static int told = 0;
            say(told, 5, "FallRate: %s falls at most %d", type->Name(), most);
        }
    }
    int z = object->Riser.Z - rate;
    object->Riser.Z = z >= most ? z : most;
}

// ---- Promote.VeteranFlash / VeteranFlashTimer (Antares TechnoExt HandlePromotion).
void veteran_flash(TechnoClass *techno)
{
    int duration = rules.veteran_flash;
    TypeExt const *e = ext(techno);
    if (e && e->veteran_flash != UNSET) duration = e->veteran_flash;
    if (duration <= 0) return;
    techno->Flashing.FlashCount = duration;
    static int told = 0;
    say(told, 10, "VeteranFlashTimer: %s flashes %d frames", techno->Techno_Type_Class()->Name(), duration);
}

// ---- Insignia.ShowEnemy / EnemyInsignia (Antares TechnoClass_DrawVeterancy, 0x70A990).
bool insignia_visible(TechnoClass const *techno)
{
    if (!PlayerPtr || techno->House->Is_Ally(PlayerPtr) || PlayerPtr == DAT_00AC1198) return true;
    TypeExt const *e = ext(techno);
    if (e && e->show_enemy >= 0) return e->show_enemy != 0;
    return rules.enemy_insignia;
}
}  // namespace ares
