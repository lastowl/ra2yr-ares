// SPDX-License-Identifier: BSD-4-Clause
// Ares's weapon, warhead and related keys in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/WeaponType/Body.cpp, Hooks.cpp, Hooks.IvanBomb.cpp, Hooks.Wave.cpp;
// Ext/WarheadType/Body.cpp, Hooks.cpp, Hooks.Damage.cpp, Hooks.CellSpread.cpp; Ext/Bullet/Hooks.cpp;
// Ext/Techno/Hooks.cpp, Hooks.Temporal.cpp; Ext/SWType/Hooks.Legacy.cpp BulletClass_Update_NukeBall;
// Ext/AnimType/Body.cpp, Ext/Infantry/Hooks.MakeInf.cpp; Misc/Bugfixes.cpp; Ext/Rules/Body.cpp),
// Copyright (c) 2008+, All Ares Contributors.
//   [Weapon] IsDetachedRailgun=yes: fires as a railgun (IsRailgun) whose particle system the firer does
//   not keep, so the next shot need not wait for it. LaserThickness= (lasers: 2 for units, 3 for
//   buildings when unset). ApplyDamage= (default: not IsSonic and not UseFireParticles). ProjectileRange=
//   (cells, default 100000 leptons): a Ranged= projectile explodes after flying that far.
//   IvanBomb.Damage/.Warhead/.Delay/.FlickerRate/.TickingSound/.AttachSound/.Image/.DestroysBridges/
//   .Detachable/.CanDetonateTimeBomb/.CanDetonateDeathBomb/.DeathBomb/.DeathBombOnAllies/.DetonateOnSell:
//   the bomb an IvanBomb warhead plants (any techno may plant one; with CellSpread >= 0.5 every techno
//   in the spread gets one). Wave.Color=, Wave.Intensity=, Wave.ReverseAgainstVehicles/Aircraft/
//   Buildings/Infantry/Others=: the tint and direction of an IsMagBeam / IsSonic wave; Wave.IsHouseColor=yes:
//   the firer's house colour as the tint.
//   [Warhead] Malicious=no: no "under attack" announcement for buildings and ore miners.
//   DamageAirThreshold=: aircraft are hit when the blast is higher above the ground than this (0).
//   EffectsRequireDamage= (no) / EffectsRequireVerses= (yes): KillDriver only when damage landed / the
//   armour's Versus is not 0. PreImpactAnim=: an animation played before the bullet explodes (NUKE:
//   NUKEBALL). DieSound.Override=, UnitLost.Suppress=yes: the death sound / "unit lost" line of a
//   victim. CellSpread.MaxAffect=: how often a spread blast may hit one object. AllowZeroDamage=yes: a
//   zero-damage blast still hits. RelativeDamage=yes with RelativeDamage.Buildings/Aircraft/Infantry/
//   Vehicles/Terrain= (percent of max health, negative: of current health). MindControl.Permanent=yes.
//   Temporal.HealthFactor=: damaged victims are erased faster. VoiceDie.Override=: the victim's dying voice
//   (none: silent). Culling=yes with Culling.BelowHealth / Culling.<Rookie|Veteran|Elite>BelowHealth= (a
//   positive percentage, or the negated damage state: 0 red, -1 yellow; default red, elite yellow) and
//   Culling.Chance / Culling.<rank>Chance= (percent, default always): any hit kills such a victim outright,
//   and the Squid's grapple uses the same test (Ext/WarheadType/Hooks.Damage.cpp, Body.cpp ApplyCulling).
//   [AnimType] MakeInfantryOwner= (invoker): who owns the infantry an InfDeathAnim/DeathAnims anim makes.
//   [AudioVisual] IronCurtainFlash=, [CombatDamage] BerserkROFMultiplier= (0.5).
// A saved game keeps the bombs' weapons (bombs_save/bombs_load, ares_save.cpp); not the waves' (a wave lives
// a few frames: one loaded keeps the game's colours).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "scenario.h"
#include "_map.h"
#include "_rules.h"
#include "rules.h"
#include "anim.h"
#include "animtype.h"
#include "bomb.h"
#include "bomblist.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "capmgr.h"
#include "cast.h"
#include "cell.h"
#include "dsurface.h"
#include "filesystem.h"
#include "house.h"
#include "laser.h"
#include "map.h"
#include "rgb.h"
#include "scheme.h"
#include "shapeset.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"
#include "warhead.h"
#include "wave.h"
#include "weapon.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace Unsorted { extern int CurrentFrame; }

namespace ares {
namespace {
enum { REV_VEHICLE, REV_AIRCRAFT, REV_BUILDING, REV_INFANTRY, REV_OTHER };

struct WeaponExt {
    WeaponTypeClass const *weapon = nullptr;
    bool detached_railgun = false;
    int laser_thickness = -1;
    int apply_damage = -1;          // -1: not IsSonic and not UseFireParticles
    int projectile_range = 100000;  // leptons
    // Ivan bombs (-1 / null: [CombatDamage] rules)
    bool ivan_death_bomb = false, ivan_death_bomb_allies = false, ivan_kills_bridges = true;
    bool ivan_detachable = true, ivan_detonate_on_sell = true;
    int ivan_damage = -1, ivan_delay = -1, ivan_flicker = -1;
    bool ivan_damage_set = false, ivan_delay_set = false, ivan_flicker_set = false;
    bool ivan_ticking_set = false, ivan_attach_set = false;
    int ivan_ticking = -1, ivan_attach = -1;
    WarheadTypeClass const *ivan_warhead = nullptr;
    ShapeSet const *ivan_image = nullptr;
    int ivan_can_time = -1, ivan_can_death = -1;
    // waves
    bool wave_intensity_set = false, wave_color_set = false;
    bool wave_house_color = false;   // Wave.IsHouseColor
    bool ambient_logged = false;
    int wave_intensity[3] = {0, 0, 0};
    int wave_color[3] = {0, 0, 0};
    bool wave_reverse[5] = {false, false, false, false, false};
};

struct WarheadExt {
    bool malicious = true;
    int damage_air_threshold = 0;
    bool effects_require_damage = false;
    bool effects_require_verses = true;
    AnimTypeClass *pre_impact = nullptr;
    int die_sound = -1;
    bool die_sound_set = false;
    int voice_die = -1;
    bool voice_die_set = false;
    int cull_below[3] = {0, 0, -1};     // rookie, veteran, elite
    int cull_chance[3] = {-1, -1, -1};
    bool unit_lost_suppress = false;
    int max_affect = -1;
    bool allow_zero_damage = false;
    bool relative = false;
    int relative_damage[5] = {0, 0, 0, 0, 0};  // buildings, aircraft, infantry, vehicles, terrain
    bool perma_mc = false;
    double temporal_health_factor = 0.0;
    int ic_flash = -1;   // IronCurtain.Flash: -1 unset ([CombatDamage] IronCurtainFlash), 0 no, 1 yes
};

struct AnimExt { int owner = 1; };  // OwnerHouseKind: 0 default, 1 invoker, 2 killer, 3 victim, 4 civilian, 5 special, 6 neutral, 7 random
struct BombLink { WeaponExt const *weapon = nullptr; };
struct WaveLink { WeaponExt const *weapon = nullptr; bool has_house = false; int house_color[3] = {0, 0, 0}; };

ExtMap<WeaponTypeClass, WeaponExt> weapons;
ExtMap<WarheadTypeClass, WarheadExt> warheads;
ExtMap<AnimTypeClass, AnimExt> anims;
ExtMap<BombClass, BombLink> bombs;
ExtMap<WaveClass, WaveLink> waves;

bool iron_curtain_flash_rule = true;
double berserk_rof_rule = 0.5;
WarheadTypeClass const *receive_damage_wh = nullptr;
TechnoClass const *lost_suppressed = nullptr;
bool wave_tinted = false;
int wave_tint_intensity[3];
int wave_tint_color[3];
int logged = 0;

bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") && logged < 40; }

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[64];
    return ini.Get_String(section, key, "", text, sizeof text) && text[0];
}

bool blank(char const *text)
{
    return !text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>");
}

// Ares's NullableIdx<VocClass>: a known sound or none sets the value; an unknown name is ignored.
void read_sound(CCINIClass &ini, char const *section, char const *key, bool &set, int &value)
{
    char text[128];
    if (!ini.Get_String(section, key, "", text, sizeof text)) return;
    int index = blank(text) ? -1 : VocClass::FindIndex(text);
    if (index != -1 || blank(text)) { set = true; value = index; }
}

void read_bool(CCINIClass &ini, char const *section, char const *key, bool &value)
{
    if (has(ini, section, key)) value = ini.Get_Bool(section, key, value);
}

void read_int(CCINIClass &ini, char const *section, char const *key, int &value)
{
    if (has(ini, section, key)) value = ini.Get_Int(section, key, value);
}

int read_tristate(CCINIClass &ini, char const *section, char const *key, int value)
{
    return has(ini, section, key) ? (ini.Get_Bool(section, key, false) ? 1 : 0) : value;
}

bool read_vector(CCINIClass &ini, char const *section, char const *key, int out[3])
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    int a, b, c;
    if (sscanf(text, "%d,%d,%d", &a, &b, &c) != 3) return false;
    out[0] = a; out[1] = b; out[2] = c;
    return true;
}

AnimTypeClass *find_anim(char const *name)
{
    AnimType anim = AnimTypeClass::From_Name(name);
    return anim >= 0 && anim < AnimTypes.Count() ? AnimTypes[anim] : nullptr;
}

ShapeSet const *load_shape(char const *name)
{
    struct Loaded { char name[40]; ShapeSet const *shape; };
    static Loaded loaded[64];
    static int count = 0;
    char file[40];
    snprintf(file, sizeof file, "%s.shp", name);
    for (int i = 0; i < count; ++i)
        if (!strcasecmp(loaded[i].name, file)) return loaded[i].shape;
    ShapeSet const *shape = (ShapeSet const *)FileSystem::LoadFile(file, false);
    if (count < 64) {
        snprintf(loaded[count].name, sizeof loaded[0].name, "%s", file);
        loaded[count++].shape = shape;
    }
    return shape;
}

WeaponExt const *bomb_data(BombClass const *bomb)
{
    BombLink const *link = bomb ? bombs.find(bomb) : nullptr;
    return link ? link->weapon : nullptr;
}

WarheadExt const *wh(WarheadTypeClass const *warhead) { return warhead ? warheads.find(warhead) : nullptr; }

}  // namespace

// The temporal weapon of a firer (Ares keeps the slot it fired: TechnoExt idxSlot_Warp; also ares_abduct.cpp).
WeaponTypeClass const *temporal_weapon(TechnoClass *owner, AbstractClass *target)
{
    if (!owner) return nullptr;
    WeaponDataStruct const *data = owner->Get_Class_Weapon_Data(owner->What_Weapon_Should_I_Use(target));
    if (data && data->Weapon && data->Weapon->WarheadPtr && data->Weapon->WarheadPtr->Temporal) return data->Weapon;
    for (int i = 0; i < 2; ++i) {
        data = owner->Get_Class_Weapon_Data(i);
        if (data && data->Weapon && data->Weapon->WarheadPtr && data->Weapon->WarheadPtr->Temporal) return data->Weapon;
    }
    return nullptr;
}

// ---- reading -------------------------------------------------------------------------------------

// WeaponTypeClass::Read_INI's end (Antares WeaponTypeExt::LoadFromINIFile).
void weapons_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    fx_read_weapon(weapon, ini);
    char const *s = weapon.Name();
    WeaponExt &e = *weapons.find_or_make(&weapon);
    e.weapon = &weapon;
    e.wave_reverse[REV_VEHICLE] = e.wave_reverse[REV_VEHICLE] || weapon.IsMagBeam;  // Initialize
    read_bool(ini, s, "IsDetachedRailgun", e.detached_railgun);
    read_int(ini, s, "LaserThickness", e.laser_thickness);
    e.apply_damage = read_tristate(ini, s, "ApplyDamage", e.apply_damage);
    if (has(ini, s, "ProjectileRange")) e.projectile_range = (int)(ini.Get_Float(s, "ProjectileRange", 0.0) * 256.0);
    read_bool(ini, s, "IvanBomb.DeathBomb", e.ivan_death_bomb);
    read_bool(ini, s, "IvanBomb.DeathBombOnAllies", e.ivan_death_bomb_allies);
    read_bool(ini, s, "IvanBomb.DestroysBridges", e.ivan_kills_bridges);
    read_bool(ini, s, "IvanBomb.Detachable", e.ivan_detachable);
    read_bool(ini, s, "IvanBomb.DetonateOnSell", e.ivan_detonate_on_sell);
    if (has(ini, s, "IvanBomb.Damage")) { e.ivan_damage = ini.Get_Int(s, "IvanBomb.Damage", 0); e.ivan_damage_set = true; }
    if (has(ini, s, "IvanBomb.Delay")) { e.ivan_delay = ini.Get_Int(s, "IvanBomb.Delay", 0); e.ivan_delay_set = true; }
    if (has(ini, s, "IvanBomb.FlickerRate")) { e.ivan_flicker = ini.Get_Int(s, "IvanBomb.FlickerRate", 0); e.ivan_flicker_set = true; }
    read_sound(ini, s, "IvanBomb.TickingSound", e.ivan_ticking_set, e.ivan_ticking);
    read_sound(ini, s, "IvanBomb.AttachSound", e.ivan_attach_set, e.ivan_attach);
    char text[64];
    if (ini.Get_String(s, "IvanBomb.Warhead", "", text, sizeof text) && text[0])
        e.ivan_warhead = blank(text) ? nullptr : WarheadTypeClass::Find_Or_Make(text);
    if (ini.Get_String(s, "IvanBomb.Image", "", text, sizeof text) && text[0])
        e.ivan_image = blank(text) ? nullptr : load_shape(text);
    e.ivan_can_time = read_tristate(ini, s, "IvanBomb.CanDetonateTimeBomb", e.ivan_can_time);
    e.ivan_can_death = read_tristate(ini, s, "IvanBomb.CanDetonateDeathBomb", e.ivan_can_death);
    if (read_vector(ini, s, "Wave.Intensity", e.wave_intensity)) e.wave_intensity_set = true;
    if (read_vector(ini, s, "Wave.Color", e.wave_color)) e.wave_color_set = true;
    read_bool(ini, s, "Wave.IsHouseColor", e.wave_house_color);
    read_bool(ini, s, "Wave.ReverseAgainstVehicles", e.wave_reverse[REV_VEHICLE]);
    read_bool(ini, s, "Wave.ReverseAgainstAircraft", e.wave_reverse[REV_AIRCRAFT]);
    read_bool(ini, s, "Wave.ReverseAgainstBuildings", e.wave_reverse[REV_BUILDING]);
    read_bool(ini, s, "Wave.ReverseAgainstInfantry", e.wave_reverse[REV_INFANTRY]);
    read_bool(ini, s, "Wave.ReverseAgainstOthers", e.wave_reverse[REV_OTHER]);
}

void weapons_weapon_removed(WeaponTypeClass const *weapon) { weapons.remove(weapon); fx_weapon_removed(weapon); }

// WarheadTypeClass::Read_INI (Antares WarheadTypeExt::Initialize / LoadFromINIFile).
void weapons_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *s = warhead.Name();
    bool made = warheads.find(&warhead) != nullptr;
    WarheadExt &e = *warheads.find_or_make(&warhead);
    if (!made && !strcasecmp(s, "NUKE")) e.pre_impact = find_anim("NUKEBALL");
    read_bool(ini, s, "Malicious", e.malicious);
    read_int(ini, s, "DamageAirThreshold", e.damage_air_threshold);
    read_bool(ini, s, "EffectsRequireDamage", e.effects_require_damage);
    read_bool(ini, s, "EffectsRequireVerses", e.effects_require_verses);
    char text[64];
    if (ini.Get_String(s, "PreImpactAnim", "", text, sizeof text) && text[0]) {
        AnimTypeClass *anim = blank(text) ? nullptr : find_anim(text);
        if (anim || blank(text)) e.pre_impact = anim;  // ValueableIdx: unknown names are ignored
    }
    read_sound(ini, s, "DieSound.Override", e.die_sound_set, e.die_sound);
    read_sound(ini, s, "VoiceDie.Override", e.voice_die_set, e.voice_die);
    {
        // Promotable<int>: Culling.BelowHealth sets every rank, Culling.<rank>BelowHealth one.
        static char const *const ranks[3] = {"Rookie", "Veteran", "Elite"};
        char key[64];
        int all;
        if (ini.Get_String(s, "Culling.BelowHealth", "", text, sizeof text) && text[0]) {
            all = ini.Get_Int(s, "Culling.BelowHealth", 0);
            for (int r = 0; r < 3; ++r) e.cull_below[r] = all;
        }
        if (ini.Get_String(s, "Culling.Chance", "", text, sizeof text) && text[0]) {
            all = ini.Get_Int(s, "Culling.Chance", -1);
            for (int r = 0; r < 3; ++r) e.cull_chance[r] = all;
        }
        for (int r = 0; r < 3; ++r) {
            snprintf(key, sizeof key, "Culling.%sBelowHealth", ranks[r]);
            e.cull_below[r] = ini.Get_Int(s, key, e.cull_below[r]);
            snprintf(key, sizeof key, "Culling.%sChance", ranks[r]);
            e.cull_chance[r] = ini.Get_Int(s, key, e.cull_chance[r]);
        }
    }
    read_bool(ini, s, "UnitLost.Suppress", e.unit_lost_suppress);
    read_int(ini, s, "CellSpread.MaxAffect", e.max_affect);
    read_bool(ini, s, "AllowZeroDamage", e.allow_zero_damage);
    read_bool(ini, s, "RelativeDamage", e.relative);
    static char const *const rel[5] = {"RelativeDamage.Buildings", "RelativeDamage.Aircraft", "RelativeDamage.Infantry",
                                       "RelativeDamage.Vehicles", "RelativeDamage.Terrain"};
    for (int i = 0; i < 5; ++i) read_int(ini, s, rel[i], e.relative_damage[i]);
    read_bool(ini, s, "MindControl.Permanent", e.perma_mc);
    if (has(ini, s, "Temporal.HealthFactor"))
        e.temporal_health_factor = ini.Get_Float(s, "Temporal.HealthFactor", e.temporal_health_factor);
    if (has(ini, s, "IronCurtain.Flash")) e.ic_flash = ini.Get_Bool(s, "IronCurtain.Flash", true) ? 1 : 0;
}

void weapons_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

// AnimTypeClass::Read_INI's end (art INI; Antares AnimTypeExt MakeInfantryOwner).
void weapons_read_anim(AnimTypeClass &type, CCINIClass &ini)
{
    fx_read_anim(type, ini);
    combat_read_anim(type, ini);
    char text[32];
    if (!ini.Get_String(type.Name(), "MakeInfantryOwner", "", text, sizeof text) || !text[0]) return;
    static char const *const kinds[8] = {"default", "invoker", "killer", "victim", "civilian", "special", "neutral", "random"};
    for (int i = 0; i < 8; ++i)
        if (!strcasecmp(text, kinds[i])) anims.find_or_make(&type)->owner = i;
}

void weapons_anim_removed(AnimTypeClass const *type) { anims.remove(type); combat_anim_removed(type); fx_anim_removed(type); }

// [AudioVisual] IronCurtainFlash, [CombatDamage] BerserkROFMultiplier (Antares RulesExt).
void weapons_read_rules(CCINIClass &ini)
{
    iron_curtain_flash_rule = ini.Get_Bool("AudioVisual", "IronCurtainFlash", true);
    berserk_rof_rule = ini.Get_Float("CombatDamage", "BerserkROFMultiplier", 0.5);
}

// ---- weapons -------------------------------------------------------------------------------------

// TechnoClass::Fire (Antares TechnoClass_Fire_DetachedRailgun 0x6FF1FB / 0x6FF26E).
bool weapon_detached_railgun(WeaponTypeClass const *weapon)
{
    WeaponExt const *e = weapon ? weapons.find(weapon) : nullptr;
    if (!e || !e->detached_railgun) return false;
    if (log_on()) { ++logged; fprintf(stderr, "ares: %s fires a detached railgun\n", weapon->Name()); }
    return true;
}

// TechnoClass::CreateLaser (Antares TechnoClass_FireLaser 0x6FD438).
void laser_created(LaserDrawClass *laser, WeaponTypeClass const *weapon)
{
    WeaponExt const *e = weapon ? weapons.find(weapon) : nullptr;
    if (laser && e && e->laser_thickness > 1) laser->Thickness = e->laser_thickness;
}

// TechnoClass::Fire's IsLaser block (Antares TechnoClass_Fire_IsLaser 0x6FF4DE). Prism forwarding is
// not ported: the prism tower (Rules PrismType) keeps its supported beam (+2, PrismForwarding.Intensity=-2).
void laser_fire(TechnoClass *techno, AbstractClass *target, int which, WeaponTypeClass *weapon)
{
    WeaponExt const *e = weapon ? weapons.find(weapon) : nullptr;
    int thickness = e ? e->laser_thickness : -1;
    if (techno->Fetch_RTTI() == RTTI_BUILDING) {
        BuildingClass *building = (BuildingClass *)techno;
        LaserDrawClass *laser = techno->CreateLaser(target, which, techno->GetTurretWeapon()->Weapon, COORD_NONE);
        if (!laser) return;
        laser->Thickness = thickness < 0 ? 3 : thickness;
        prism_laser_intensity(building, laser);
    } else {
        LaserDrawClass *laser = techno->CreateLaser(target, which, weapon, COORD_NONE);
        if (!laser) return;
        if (thickness < 0) {
            laser->Thickness = 2;
        } else {
            laser->Thickness = thickness;
            laser->IsSupported = thickness > 3;
        }
        // Test log (RA2_NATIVE_ARES_LOG): LaserThickness as drawn (tests/keymod/cases/laser_thickness.ini).
        static int told = 0;
        if (thickness >= 0 && told < 3 && log_on()) {
            ++told;
            fprintf(stderr, "ares: %s laser thickness %d\n", weapon->Name(), laser->Thickness);
        }
    }
}

// TechnoClass::Fire (Antares TechnoClass_Fire_AllowDamage 0x6FE31C).
bool weapon_apply_damage(WeaponTypeClass const *weapon)
{
    WeaponExt const *e = weapons.find(weapon);
    if (e && e->apply_damage >= 0) return e->apply_damage != 0;
    return !weapon->IsSonic && !weapon->UseFireParticles;
}

// TechnoClass::Fire (Antares TechnoClass_Fire_CreateBullet 0x6FE53F).
int weapon_projectile_range(WeaponTypeClass const *weapon)
{
    WeaponExt const *e = weapon ? weapons.find(weapon) : nullptr;
    return e ? e->projectile_range : 100000;
}

// BulletClass::AI (Antares BulletClass_Update_Ranged 0x467B94): a Ranged projectile's fuel.
void bullet_ranged_move(BulletClass *bullet, Coord const &to, bool &forced)
{
    if (!bullet->Class || !bullet->Class->IsFueled) return;
    bullet->Range -= to.Distance_To(bullet->PositionCoord);
    if (bullet->Range <= 0) {
        if (!forced && log_on()) {
            ++logged;
            fprintf(stderr, "ares: %s projectile out of range\n", bullet->WeaponType ? bullet->WeaponType->Name() : "?");
        }
        forced = true;
    }
}

// TechnoClass::Fire (Antares TechnoClass_Fire_BerserkROFMultiplier 0x6FF28F; the type key not ported).
int berserk_rearm(int delay) { return (int)(delay * berserk_rof_rule); }

// ---- waves ---------------------------------------------------------------------------------------

void wave_created(WaveClass *wave, WeaponTypeClass const *weapon, TechnoClass const *firer)
{
    fx_wave_created(wave, weapon);
    WeaponExt const *e = weapon ? weapons.find(weapon) : nullptr;
    if (!wave) return;
    if (!e) { waves.remove(wave); return; }
    WaveLink &link = *waves.find_or_make(wave);
    link.weapon = e;
    // Wave.IsHouseColor: the firer's house colour (Antares reads pWave->Owner->Owner->Color as it draws;
    // the firer's house is taken here, as the wave is made).
    link.has_house = firer && firer->House;
    if (link.has_house) {
        RGBClass const &c = firer->House->RemapColorRGB;
        link.house_color[0] = c.Get_Red();
        link.house_color[1] = c.Get_Green();
        link.house_color[2] = c.Get_Blue();
    }
}

void wave_removed(WaveClass const *wave) { waves.remove(wave); fx_wave_removed(wave); }

// WaveClass::AI (Antares WaveClass_Update 0x760F50): the wave's weapon has AmbientDamage, so the cells it
// covers are hurt this frame (logged once per weapon).
void wave_ambient_damage(WeaponTypeClass const *weapon)
{
    WeaponExt *e = weapons.find(weapon);
    if (!e || e->ambient_logged || !log_on()) return;
    e->ambient_logged = true;
    fprintf(stderr, "ares: %s wave AmbientDamage %d\n", weapon->Name(), weapon->AmbientDamage);
}

// WaveClass::Update_Wave (Antares WaveClass_Update_Beam 0x762B62 IsWaveReversedAgainst).
bool wave_reversed(WaveClass const *wave, TechnoClass const *target, int type)
{
    WaveLink const *link = waves.find(wave);
    if (!target) return false;
    int index;
    switch (target->Fetch_RTTI()) {
    case RTTI_UNIT: index = REV_VEHICLE; break;
    case RTTI_AIRCRAFT: index = REV_AIRCRAFT; break;
    case RTTI_BUILDING: index = REV_BUILDING; break;
    case RTTI_INFANTRY: index = REV_INFANTRY; break;
    default: index = REV_OTHER; break;
    }
    if (!link || !link->weapon) return type == 3 && index == REV_VEHICLE;  // the game's own
    return link->weapon->wave_reverse[index];
}

// WaveClass::Draw_It (Antares WaveClass_Draw_Colors 0x75FA29, WeaponTypeExt::GetWaveColorData).
void wave_begin_draw(WaveClass const *wave)
{
    wave_tinted = false;
    WaveLink const *link = waves.find(wave);
    if (!link || !link->weapon) return;
    WeaponExt const &e = *link->weapon;
    bool house = e.wave_house_color && link->has_house;
    if (!e.wave_intensity_set && !e.wave_color_set && !house) return;
    WeaponTypeClass const *w = e.weapon;
    static int const laser[2][3] = {{0, 0, 0}, {0x40, 0x00, 0x60}};
    static int const sonic[2][3] = {{0, 0x100, 0x100}, {0, 0, 0}};
    static int const mag[2][3] = {{0x80, 0, 0x400}, {0, 0, 0}};
    int const (*d)[3] = w->IsMagBeam ? mag : (w->IsSonic ? sonic : laser);
    for (int i = 0; i < 3; ++i) {
        wave_tint_intensity[i] = e.wave_intensity_set ? e.wave_intensity[i] : d[0][i];
        wave_tint_color[i] = house ? link->house_color[i] : (e.wave_color_set ? e.wave_color[i] : d[1][i]);
    }
    for (int i = 0; i < 3; ++i)
        if (wave_tint_intensity[i] || wave_tint_color[i]) wave_tinted = true;
    if (wave_tinted && log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s wave tinted %d,%d,%d\n", w->Name(), wave_tint_color[0], wave_tint_color[1], wave_tint_color[2]);
    }
}

// The wave's pixels (Antares WaveClass_Draw_Sonic 0x75EE57, WaveClass_Draw_Magnetron2 0x7601FB,
// WeaponTypeExt::ModifyWaveColor): false when the wave keeps the game's colours.
bool wave_tint(unsigned short source, int intensity, unsigned short *dest)
{
    if (!wave_tinted) return false;
    RGBClass rgb = DSurface::Deconstruct_Hicolor_Pixel(source);
    int comp[3] = {rgb.Get_Red(), rgb.Get_Green(), rgb.Get_Blue()};
    for (int i = 0; i < 3; ++i) {
        int v = comp[i] + ((comp[i] * wave_tint_intensity[i] * intensity) >> 16) + ((wave_tint_color[i] * intensity) >> 8);
        comp[i] = v < 0 ? 0 : (v > 255 ? 255 : v);
    }
    *dest = (unsigned short)DSurface::Build_Hicolor_Pixel(comp[0], comp[1], comp[2]);
    return true;
}

// ---- Ivan bombs ----------------------------------------------------------------------------------

// Antares WeaponTypeExt::ExtData::PlantBomb (BombListClass::Plant without its sound, for any techno).
static void plant_bomb(WeaponExt const *e, TechnoClass *source, ObjectClass *target)
{
    if (!target || target->AttachedBomb) return;
    BombListInstance.Plant(source, target);
    BombClass *bomb = target->AttachedBomb;
    if (!bomb) return;
    bombs.find_or_make(bomb)->weapon = e;
    bomb->DetonationFrame = Unsorted::CurrentFrame + (e->ivan_delay_set ? e->ivan_delay : Rule->IvanTimedDelay);
    bomb->TickSound = e->ivan_ticking_set ? e->ivan_ticking : Rule->BombTickingSound;
    HouseClass *victim = target->Owner_HouseClass();
    bool allied = victim && source->House->Is_Ally(victim);
    if (allied ? e->ivan_death_bomb_allies : e->ivan_death_bomb) bomb->DeathBomb = 1;
    int sound = e->ivan_attach_set ? e->ivan_attach : Rule->BombAttachSound;
    if (sound != -1 && source->House->Is_Player_Control()) VocClass::PlayAt(sound, bomb->Target->PositionCoord, NULL);
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s plants a bomb on %s\n", e->weapon ? e->weapon->Name() : "?",
                target->Techno_Type_Class() ? target->Techno_Type_Class()->Name() : "?");
    }
}

// BulletClass::Detonate's IvanBomb case (Antares BulletClass_DetonateAt_IvanBombs 0x46934D).
void bomb_plant_bullet(BulletClass *bullet, TechnoClass *owner)
{
    if (!owner) return;
    WeaponExt const *e = bullet->WeaponType ? weapons.find(bullet->WeaponType) : nullptr;
    if (!e) return;
    if (bullet->Warhead->SpreadFactor < 0.5f) {
        TechnoClass *target = As_Techno(bullet->TarCom);
        if (target) plant_bomb(e, owner, target);
        return;
    }
    int rings = (int)bullet->Warhead->SpreadFactor;
    Coord at = bullet->TarCom ? bullet->TarCom->As_Coord() : bullet->TargetCoords;
    Cell center = at.As_Cell();
    int count = spread_count(rings);
    for (int i = 0; i < count; ++i) {
        short x, y;
        spread_offset(rings, i, x, y);
        Cell cell(center.X + x, center.Y + y);
        if (!Map.In_Radar(cell)) continue;
        for (ObjectClass *object = Map[cell].Cell_Occupier(); object; object = object->Next) {
            if (!object->Is_Techno() || object == owner || object->AttachedBomb) continue;
            plant_bomb(e, owner, (TechnoClass *)object);
        }
    }
}

// BombClass::~BombClass (Antares BombClass_SDDTOR 0x4393F2). Called whether or not Ares is on.
void bomb_removed(BombClass const *bomb) { bombs.remove(bomb); }

// The saved game's bombs (ares_save.cpp; Antares BombExt Weapon): each by the techno it is on, which keeps its
// AttachedBomb in the game's save.
int bombs_save(SaveOut &out)
{
    int entries = 0;
    auto saved = [](BombClass const *bomb, BombLink const *link) -> bool {
        return link->weapon && link->weapon->weapon && bomb->Target && bomb->Target->Is_Techno() && bomb->Target->AttachedBomb == bomb;
    };
    bombs.each([&](BombClass const *bomb, BombLink *link) { if (saved(bomb, link)) ++entries; });
    out.i32(entries);
    bombs.each([&](BombClass const *bomb, BombLink *link) {
        if (!saved(bomb, link)) return;
        out.techno((TechnoClass const *)bomb->Target);
        out.type(ST_WEAPON, link->weapon->weapon);
    });
    return entries;
}

int bombs_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        TechnoClass *techno = in.techno();
        WeaponTypeClass const *weapon = (WeaponTypeClass const *)in.type(ST_WEAPON);
        if (!techno || !weapon || !in.ok || !techno->AttachedBomb) continue;
        WeaponExt const *e = weapons.find(weapon);
        if (!e) continue;
        bombs.find_or_make(techno->AttachedBomb)->weapon = e;
        ++restored;
    }
    return restored;
}

// BombClass::Get_Current_Flicker_Frame (Antares BombClass_GetCurrentFrame 0x438A00).
bool bomb_frame(BombClass const *bomb, int &frame)
{
    WeaponExt const *e = bomb_data(bomb);
    if (!e) return false;
    ShapeSet const *shape = e->ivan_image ? e->ivan_image : Rule->BOMBCURS_SHP;
    frame = 0;
    int frames = shape ? shape->Get_Count() : 0;
    if (frames < 2) return true;
    if (bomb->DeathBomb) { frame = frames - 1; return true; }
    int delay = e->ivan_delay_set ? e->ivan_delay : Rule->IvanTimedDelay;
    int rate = e->ivan_flicker_set ? e->ivan_flicker : Rule->IvanIconFlickerRate;
    int lifetime = Unsorted::CurrentFrame - bomb->PlantingFrame;
    int stages = frames / 2;
    int last = stages - 1;
    if (rate > 0) {
        int step = delay / stages;
        int stage = step ? lifetime / step : last;
        if (stage > last) stage = last;
        frame = 2 * stage;
        if (Unsorted::CurrentFrame % (2 * rate) >= rate) ++frame;
    } else {
        int step = delay / (2 * stages);
        frame = step ? lifetime / step : last;
        if (frame > last) frame = last;
    }
    return true;
}

// TechnoClass::Draw_Extras (Antares TechnoClass_DrawExtras_IvanBombImage 0x6F523C).
ShapeSet const *bomb_image(BombClass const *bomb)
{
    WeaponExt const *e = bomb_data(bomb);
    return e && e->ivan_image ? e->ivan_image : Rule->BOMBCURS_SHP;
}

// BombClass::Detonate (Antares BombClass_Detonate1/2/3 0x438799 / 0x438843 / 0x438879).
int bomb_damage(BombClass const *bomb)
{
    WeaponExt const *e = bomb_data(bomb);
    return e && e->ivan_damage_set ? e->ivan_damage : Rule->IvanDamage;
}

WarheadTypeClass const *bomb_warhead(BombClass const *bomb)
{
    WeaponExt const *e = bomb_data(bomb);
    return e && e->ivan_warhead ? e->ivan_warhead : Rule->IvanWarhead;
}

bool bomb_kills_bridges(BombClass const *bomb)
{
    WeaponExt const *e = bomb_data(bomb);
    return !e || e->ivan_kills_bridges;
}

// TechnoClass::Can_Fire / InfantryClass::What_Action (Antares 0x6FCBAD, 0x51E488).
bool bomb_detachable(BombClass const *bomb)
{
    WeaponExt const *e = bomb_data(bomb);
    return !e || e->ivan_detachable;
}

// TechnoClass::What_Action (Antares BombCanDetonate, 0x6FFEC0).
bool bomb_can_detonate(BombClass const *bomb, bool death)
{
    WeaponExt const *e = bomb_data(bomb);
    int set = e ? (death ? e->ivan_can_death : e->ivan_can_time) : -1;
    if (set >= 0) return set != 0;
    return death ? Rule->CanDetonateDeathBomb : Rule->CanDetonateTimeBomb;
}

// Selling a bombed object (Antares Bugfixes 0x4471D5 / 0x44A1FF / 0x4D9F7B, DetonateBombOnSell).
void bomb_sold(BombClass *bomb)
{
    if (!bomb) return;
    WeaponExt const *e = bomb_data(bomb);
    if (e && !e->ivan_detonate_on_sell) return;
    bomb->Detonate();
}

// ---- warheads ------------------------------------------------------------------------------------

bool warhead_malicious(WarheadTypeClass const *warhead)
{
    WarheadExt const *e = wh(warhead);
    return !e || e->malicious;
}

// BuildingClass::Take_Damage (Antares BuildingClass_ReceiveDamage_Malicious 0x442974): the house is
// told with the warhead at hand; HouseClass::Attacked asks attack_malicious (0x4F94A5).
void building_attacked(BuildingClass *building, WarheadTypeClass const *warhead)
{
    receive_damage_wh = warhead;
    building->House->Attacked(building);
    receive_damage_wh = nullptr;
}

bool attack_malicious()
{
    if (!receive_damage_wh || warhead_malicious(receive_damage_wh)) return true;
    if (log_on()) { ++logged; fprintf(stderr, "ares: %s is not malicious: no attack warning\n", receive_damage_wh->Name()); }
    return false;
}

// Explosion_Damage (Antares DamageArea_NullDamage 0x4892BE).
bool warhead_allow_zero_damage(WarheadTypeClass const *warhead)
{
    WarheadExt const *e = wh(warhead);
    return e && e->allow_zero_damage;
}

// Explosion_Damage (Antares DamageArea_DamageAir 0x4893BA; DamageAirConsiderBridges is off by default).
bool warhead_damages_air(WarheadTypeClass const *warhead, int height_above_ground)
{
    WarheadExt const *e = wh(warhead);
    return height_above_ground > (e ? e->damage_air_threshold : 0);
}

// Explosion_Damage (Antares DamageArea_Damage_MaxAffect 0x4899DA): -1 no limit.
int cell_spread_max_affect(WarheadTypeClass const *warhead)
{
    WarheadExt const *e = wh(warhead);
    return e ? e->max_affect : -1;
}

// BulletClass::AI (Antares BulletClass_Update_NukeBall 0x467E59): the animation played before the blast.
AnimTypeClass *bullet_pre_impact(WarheadTypeClass const *warhead)
{
    WarheadExt const *e = wh(warhead);
    if (!e || !e->pre_impact) return nullptr;
    if (log_on()) { ++logged; fprintf(stderr, "ares: %s pre-impact anim %s\n", warhead->Name(), e->pre_impact->Name()); }
    return e->pre_impact;
}

// TechnoClass::Take_Damage's end (Antares TechnoClass_ReceiveDamage_Aftermath 0x702819): whether the
// warhead's after-effects (KillDriver) apply.
bool warhead_effects_apply(TechnoClass const *techno, WarheadTypeClass const *warhead, bool damaging, int damage,
                           bool forced, bool unaffected)
{
    WarheadExt const *e = wh(warhead);
    if (!warhead) return false;
    bool shrugged = unaffected && !forced && damaging && !damage;
    if (shrugged && e && e->effects_require_damage) return false;
    if ((!e || e->effects_require_verses) && verses(warhead, techno->Techno_Type_Class()->Armor).value < 0.0001)
        return false;
    return true;
}

// TechnoClass::Take_Damage, destroyed (Antares TechnoClass_ReceiveDamage_SuppressUnitLost 0x702050).
void warhead_unit_lost(TechnoClass const *techno, WarheadTypeClass const *warhead)
{
    WarheadExt const *e = wh(warhead);
    lost_suppressed = e && e->unit_lost_suppress ? techno : nullptr;
}

// TemporalClass::AI, erasing (Antares TemporalClass_Update_Erase 0x71A917).
void temporal_unit_lost(TechnoClass *owner, TechnoClass *target)
{
    WeaponTypeClass const *weapon = temporal_weapon(owner, target);
    warhead_unit_lost(target, weapon ? weapon->WarheadPtr : nullptr);
}

// FootClass::Death_Announcement (Antares FootClass_Destroyed 0x4D98C0 SuppressLossMessage).
bool unit_lost_suppressed(TechnoClass const *techno)
{
    if (!techno || techno != lost_suppressed) return false;
    lost_suppressed = nullptr;
    if (log_on()) { ++logged; fprintf(stderr, "ares: %s lost silently\n", techno->Techno_Type_Class()->Name()); }
    return true;
}

// TechnoClass::Take_Damage (Antares TechnoClass_ReceiveDamage_OverrideDieSound 0x7021F5): true when
// the warhead decides the death sound (and has played it).
bool warhead_die_sound(WarheadTypeClass const *warhead, Coord const &coord)
{
    WarheadExt const *e = wh(warhead);
    if (!e || !e->die_sound_set) return false;
    if (e->die_sound >= 0) VocClass::PlayAt(e->die_sound, coord, NULL);
    return true;
}

// TechnoClass::Take_Damage's dying voice (Antares TechnoClass_ReceiveDamage_OverrideVoiceDie 0x702185):
// true when the warhead's VoiceDie.Override= replaced it.
bool warhead_voice_die(WarheadTypeClass const *warhead, Coord const &coord)
{
    WarheadExt const *e = wh(warhead);
    if (!e || !e->voice_die_set) return false;
    if (e->voice_die >= 0) VocClass::PlayAt(e->voice_die, coord, NULL);
    static int told = 0;
    if (told < 4 && getenv("RA2_NATIVE_ARES_LOG")) {
        ++told;
        fprintf(stderr, "ares: %s VoiceDie.Override %d\n", warhead->Name(), e->voice_die);
    }
    return true;
}

// WarheadTypeExt::ApplyCulling: a Culling=yes warhead kills a victim in the band its attacker's rank allows
// (ObjectClass::Take_Damage 0x5F5456 and the Squid's grapple 0x629BC0).
bool warhead_culls(WarheadTypeClass const *warhead, TechnoClass const *attacker, ObjectClass const *victim)
{
    if (!warhead || !warhead->Culling || !attacker || !victim) return false;
    static WarheadExt const defaults;
    WarheadExt const *e = wh(warhead);
    if (!e) e = &defaults;
    int const rank = attacker->Veterancy.Is_Elite() ? 2 : attacker->Veterancy.Is_Veteran() ? 1 : 0;
    int const below = e->cull_below[rank];
    if (below > 0) {
        if ((int)(victim->Get_Health_Ratio() * 100.0) > below) return false;
    } else if ((int)victim->GetHealthStatus() > -below) {
        return false;
    }
    int const chance = e->cull_chance[rank];
    if (chance >= 0 && Scen->RandomNumber(0, 99) >= chance) return false;
    static int told = 0;
    if (told < 6 && getenv("RA2_NATIVE_ARES_LOG")) {
        ++told;
        fprintf(stderr, "ares: %s culls %s (rank %d)\n", warhead->Name(), victim->Class_Of()->Name(), rank);
    }
    return true;
}

// ObjectClass::Take_Damage (Antares ObjectClass_ReceiveDamage_Relative 0x5F53E5,
// WarheadTypeExt::CalculateRelativeDamage).
void warhead_relative_damage(WarheadTypeClass const *warhead, ObjectClass *victim, int &damage)
{
    WarheadExt const *e = wh(warhead);
    if (!e || !e->relative) return;
    int relative;
    switch (victim->Fetch_RTTI()) {
    case RTTI_UNIT: {
        TechnoTypeClass const *type = victim->Techno_Type_Class();
        relative = type->ConsideredAircraft ? e->relative_damage[1] : (type->Organic ? e->relative_damage[2] : e->relative_damage[3]);
        break;
    }
    case RTTI_BUILDING: relative = e->relative_damage[0]; break;
    case RTTI_AIRCRAFT: relative = e->relative_damage[1]; break;
    case RTTI_INFANTRY: relative = e->relative_damage[2]; break;
    case RTTI_TERRAIN: relative = e->relative_damage[4]; break;
    default: relative = 0; break;
    }
    int amount = 0;
    if (relative < 0) amount = relative * victim->Strength / -100;
    else if (relative > 0 && victim->Class_Of()) amount = relative * victim->Class_Of()->MaxStrength / 100;
    damage = damage < 0 ? -amount : amount;
    if (log_on()) { ++logged; fprintf(stderr, "ares: %s relative damage %d\n", warhead->Name(), amount); }
}

// BulletClass::Detonate (Antares BulletClass_Detonate 0x46920B applyPermaMC): true when the target
// was taken (the rest of the detonation is skipped).
bool warhead_perma_mc(WarheadTypeClass const *warhead, HouseClass *owner, AbstractClass *target)
{
    WarheadExt const *e = wh(warhead);
    if (!e || !e->perma_mc || !owner) return false;
    TechnoClass *techno = As_Techno(target);
    if (!techno) return false;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (type->ImmuneToPsionics) return false;
    if (techno->MindControlledBy && techno->MindControlledBy->CaptureManager)
        techno->MindControlledBy->CaptureManager->FreeUnit(techno);
    techno->Captured(owner, true);
    techno->MindControlledByAUnit = true;
    techno->QueueMission(MISSION_GUARD, false);
    if (techno->MindControlRingAnim) {
        techno->MindControlRingAnim->Delete_Me();
        techno->MindControlRingAnim = NULL;
    }
    BuildingClass *building = As_Building(techno);
    Coord location = techno->Center_Coord();
    location.Z += building ? building->Class->ZHeight * LEVEL_LEPTON_H : type->MindControlRingOffset;
    if (Rule->PermaControlledAnimationType) {
        AnimClass *anim = new (ra2port::factory_alloc) AnimClass(Rule->PermaControlledAnimationType, location, 0, 1, ShapeFlags_Type(0x600), 0, false);
        techno->MindControlRingAnim = anim;
        if (anim) {
            anim->Attach_To(techno);
            if (building) anim->ZAdjust = -1024;
        }
    }
    if (log_on()) { ++logged; fprintf(stderr, "ares: %s permanently controls %s\n", warhead->Name(), type->Name()); }
    return true;
}

// TemporalClass::Fire (Antares TemporalClass_Fire_HealthFactor 0x71AFB2): the warp to erase the target.
int temporal_warp(TechnoClass *owner, TechnoClass *target)
{
    int strength = target->Techno_Type_Class()->MaxStrength;
    WeaponTypeClass const *weapon = temporal_weapon(owner, target);
    WarheadExt const *e = weapon ? wh(weapon->WarheadPtr) : nullptr;
    double hf = e ? e->temporal_health_factor : 0.0;
    double factor = (1.0 - (double)target->Strength / (double)strength) * hf;
    double duration = (1.0 - factor) * (10 * strength);
    return duration > 1.0 ? (int)duration : 1;
}

// TechnoClass::Take_Damage (Antares TechnoClass_ReceiveDamage_IronCurtainFlash 0x701A5C): the warhead's
// IronCurtain.Flash, else [CombatDamage] IronCurtainFlash.
bool iron_curtain_flash(WarheadTypeClass const *warhead)
{
    if (!warhead) return true;
    WarheadExt const *e = warheads.find(warhead);
    if (e && e->ic_flash >= 0) return e->ic_flash != 0;
    return iron_curtain_flash_rule;
}

// ---- animations ----------------------------------------------------------------------------------

// Antares AnimTypeExt::SetMakeInfOwner / HouseExt::GetHouseKind.
void anim_make_infantry_owner(AnimClass *anim, HouseClass *invoker, HouseClass *victim, HouseClass *killer)
{
    if (!anim || !anim->Type) return;
    AnimExt const *e = anims.find(anim->Type);
    int kind = e ? e->owner : 1;
    HouseClass *house = nullptr;
    switch (kind) {
    case 1: house = invoker; break;
    case 2: house = killer; break;
    case 3: house = victim; break;
    case 7: house = Houses.Count() ? Houses[Scen->RandomNumber(0, Houses.Count() - 1)] : nullptr; break;
    // civilian / special / neutral: not ported (no Mental Omega anim uses them), the anim keeps its owner
    default: break;
    }
    if (!house) return;
    anim->Owner = house;
    if (anim->Type->MakeInfantry > -1) anim->LightConvert = ColorSchemes[house->Scheme]->Converter;
    if (e && log_on()) { ++logged; fprintf(stderr, "ares: %s makes infantry for house %d (kind %d)\n", anim->Type->Name(), house->Fetch_ID(), kind); }
}
}  // namespace ares
