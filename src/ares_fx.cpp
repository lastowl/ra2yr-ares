// SPDX-License-Identifier: BSD-4-Clause
// Ares's effects area in the native Yuri's Revenge (ares/README.md): animations, particles, Tiberium,
// ion blasts, waves, rad beams and a few warhead keys. Ported from Antares (vendor/antares/src/
// Ext/AnimType/Body.cpp, Hooks.cpp; Ext/ParticleType/Body.cpp, Hooks.cpp; Ext/ParticleSystem/Body.cpp
// AnnounceInvalidPointer_Particle, Hooks.cpp AnimClass_Expired_SpawnsParticle; Ext/Tiberium/Body.cpp,
// Hooks.cpp; Ext/WarheadType/Body.cpp, Hooks.cpp, Hooks.Ion.cpp, Hooks.EMP.cpp; Ext/WeaponType/
// Hooks.Beam.cpp, Hooks.Wave.cpp; Misc/EMPulse.cpp UpdateSparkleAnim), Copyright (c) 2008+, All Ares
// Contributors.
//   [AnimType] (art) Damage.Delay= frames between hits (the full Damage lands at once); Weapon= a weapon
//   whose projectile detonates in place of the anim's own damage (Warhead= is honoured now, an owner too);
//   SpawnsParticle.RangeMinimum/.RangeMaximum= (leptons): SpawnsParticle's particles spread in a ring.
//   Scorch=yes anims leave a burning SmallFire on ground that burns; Flamer=yes spawn small/large fires.
//   [ParticleType] Palette= the particle's palette (ANIM.PAL otherwise); DamageRange= (cells) a gas
//   particle damages everything within that distance, not only its own cell.
//   [Tiberium] ExplosionWarhead= / ExplosionDamage= (C4Warhead / TiberiumExplosionDamage),
//   Debris.Chance= (33, percent): a TiberiumChainReaction anim's blast and its debris; Damage=, Warhead=,
//   Heal.Step/.IStep/.UStep/.Delay= read for the hooks that use them (fx_tiberium_* accessors). A cell's
//   chain reaction (an empty stub in the game) is Ares's: a ChainReaction overlay with Tiberium explodes
//   and sets off its neighbours.
//   [Warhead] Damage.Deployed= (1.0) multiplies the damage a deployed infantry takes (in place of
//   ProneDamage). PreImpactAnim.Moves=yes: the bullet follows its PreImpactAnim. Temporal.WarpAway= the
//   erased victim's anim. IonCannon=yes (+ .Rock, .Blast, .Beam, .Warhead, .Damage): a hit calls down an
//   Ion Cannon blast (with Ripple.Radius / IonCannon.Ripple its length).
//   [Weapon] Beam.IsHouseColor=yes: a rad beam in the firer's house colour. A rad beam starts at the firing
//   weapon's FLH, not the primary's.
// Fixes: an EMP'd harvester shows no ore-gathering anim, an EMP'd factory offers nothing to build, an
// undeployed building's EMP goes on in its unit, a voxel anim's bounce no longer changes its type's
// Damage, sonic waves hurt with the firing weapon and break walls only with Wall=yes warheads.
// Per-object tables (ion blasts, waves) are cleared after a load; types are read again (fx_after_load).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "scenario.h"
#include "_map.h"
#include "_rules.h"
#include "rules.h"
#include "_palette.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "abstract.h"
#include "anim.h"
#include "animtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "combat.h"
#include "convert.h"
#include "filesystem.h"
#include "foot.h"
#include "house.h"
#include "ionblast.h"
#include "map.h"
#include "object.h"
#include "overtype.h"
#include "palette.h"
#include "particle.h"
#include "partsys.h"
#include "ptype.h"
#include "rgb.h"
#include "tactical.h"
#include "techno.h"
#include "techtype.h"
#include "tiberium.h"
#include "unit.h"
#include "warhead.h"
#include "wave.h"
#include "weapon.h"
#include "ext_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
int logged = 0;
bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") && logged < 40; }
int each_logged[16];
bool log_once(int which) { return getenv("RA2_NATIVE_ARES_LOG") && each_logged[which]++ < 3; }

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[8];
    return ini.Get_String(section, key, "", text, sizeof text) && text[0];
}

bool is_none(char const *text) { return !strcasecmp(text, "none") || !strcasecmp(text, "<none>"); }

// Ares's Valueable/Nullable<pointer>: a name is found or made; "none" is null.
template <class T> bool read_type(CCINIClass &ini, char const *section, char const *key, T *&out)
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    out = is_none(text) ? nullptr : T::Find_Or_Make(text);
    return true;
}

// ---- Ares CustomPalette (Utilities/Constructs.cpp): one converter per palette file -----------------
struct Loaded { char name[32]; ConvertClass *convert; };
Loaded loaded[64];
int loaded_count = 0;

ConvertClass *palette_convert(char const *file)
{
    for (int i = 0; i < loaded_count; ++i)
        if (!strcasecmp(loaded[i].name, file)) return loaded[i].convert;
    if (loaded_count >= (int)(sizeof loaded / sizeof loaded[0]) || !VisibleSurface) return nullptr;
    void const *data = FileSystem::LoadFile(file, false);
    ConvertClass *convert = nullptr;
    if (data) {
        PaletteClass pal;
        memmove(&pal[0], data, sizeof(pal));
        for (int index = 0; index < 256; index++)
            pal[index] = RGBClass((unsigned char)(pal[index].Get_Red() << 2),
                (unsigned char)(pal[index].Get_Green() << 2), (unsigned char)(pal[index].Get_Blue() << 2));
        convert = new ConvertClass(pal, GamePalette, *VisibleSurface, 0x35, false);
    }
    if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: particle Palette %s %s\n", file, convert ? "loaded" : "not found");
    snprintf(loaded[loaded_count].name, sizeof loaded[0].name, "%s", file);
    loaded[loaded_count++].convert = convert;
    return convert;
}

ConvertClass *read_palette(CCINIClass &ini, char const *section, char const *key, bool &set)
{
    char file[32];
    if (!ini.Get_String(section, key, "", file, sizeof file) || !file[0]) return nullptr;
    set = true;
    if (char *suffix = strstr(file, "~~~")) {
        TheaterType theater = Scen ? Scen->Theater : THEATER_TEMPERATE;
        if (theater >= 0 && theater < THEATER_COUNT) memcpy(suffix, Theaters[theater].Suffix, 3);
    }
    return palette_convert(file);
}

// ---- the tables -------------------------------------------------------------------------------------
struct AnimFx {
    WeaponTypeClass *weapon = nullptr;
    int damage_delay = 0;
    int range_min = 0;
    int range_max = 0;
};
ExtMap<AnimTypeClass, AnimFx> anims;

struct WarheadFx {
    double deployed_damage = 1.0;
    bool pre_impact_moves = false;
    bool warp_away_set = false;
    AnimTypeClass const *warp_away = nullptr;
    bool ion = false;
    bool ion_rock = true;
    int ripple = 0;
    bool blast_set = false; AnimTypeClass const *blast = nullptr;
    bool beam_set = false; AnimTypeClass const *beam = nullptr;
    bool ion_warhead_set = false; WarheadTypeClass const *ion_warhead = nullptr;
    bool ion_damage_set = false; int ion_damage = 0;
};
ExtMap<WarheadTypeClass, WarheadFx> warheads;

struct WeaponFx { bool beam_house_color = false; };
ExtMap<WeaponTypeClass, WeaponFx> weapons;

struct ParticleFx {
    bool palette_set = false;
    ConvertClass *palette = nullptr;
    double damage_range = 0.0;
};
ExtMap<ParticleTypeClass, ParticleFx> particles;

struct TiberiumFx {
    bool damage_set = false; int damage = 0;
    bool warhead_set = false; WarheadTypeClass const *warhead = nullptr;
    bool step_set = false; int step = 0;
    bool istep_set = false; int istep = 0;
    bool ustep_set = false; int ustep = 0;
    bool delay_set = false; double delay = 0.0;
    bool xwarhead_set = false; WarheadTypeClass const *xwarhead = nullptr;
    bool xdamage_set = false; int xdamage = 0;
    int debris_chance = 33;
};
ExtMap<TiberiumClass, TiberiumFx> tiberiums;

struct BulletPal { ConvertClass *convert = nullptr; };
ExtMap<BulletTypeClass, BulletPal> bullet_pals;

struct IonLink { WarheadFx const *warhead = nullptr; int lifetime = 79; };
ExtMap<IonBlastClass, IonLink> ions;

struct WaveLink { WeaponTypeClass *weapon = nullptr; };
ExtMap<WaveClass, WaveLink> waves;

// the rad beam being made by TechnoClass::Fire_At (Antares reads the caller's idxWeapon off the stack)
int beam_slot = 0;
WeaponTypeClass const *beam_weapon = nullptr;

TiberiumFx const *tib(TiberiumClass const *t) { return t ? tiberiums.find(t) : nullptr; }

// Antares TechnoExt idxSlot_Warp: the temporal weapon its firer uses on the target.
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

AnimTypeClass const *anim_named(char const *name)
{
    int index = AnimTypeClass::From_Name(name);
    return index >= 0 && index < AnimTypes.Count() ? AnimTypes[index] : nullptr;
}
}  // namespace

// ==== reading ========================================================================================

// AnimTypeClass::Read_INI's end, art INI (Antares AnimTypeExt::LoadFromINIFile 0x4287DC/0x4287E9).
void fx_read_anim(AnimTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    bool w = has(ini, section, "Weapon"), d = has(ini, section, "Damage.Delay");
    bool mn = has(ini, section, "SpawnsParticle.RangeMinimum"), mx = has(ini, section, "SpawnsParticle.RangeMaximum");
    if (!w && !d && !mn && !mx) return;
    AnimFx &e = *anims.find_or_make(&type);
    if (w) read_type(ini, section, "Weapon", e.weapon);
    if (d) e.damage_delay = ini.Get_Int(section, "Damage.Delay", e.damage_delay);
    if (mn) e.range_min = (int)(ini.Get_Float(section, "SpawnsParticle.RangeMinimum", e.range_min / 256.0) * 256.0);
    if (mx) e.range_max = (int)(ini.Get_Float(section, "SpawnsParticle.RangeMaximum", e.range_max / 256.0) * 256.0);
}

void fx_anim_removed(AnimTypeClass const *type) { anims.remove(type); }

// WarheadTypeClass::Read_INI's end (Antares WarheadTypeExt::LoadFromINIFile, 0x75DEAF).
void fx_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *s = warhead.Name();
    static char const *const keys[] = {"Damage.Deployed", "PreImpactAnim.Moves", "Temporal.WarpAway", "IonCannon",
        "IonCannon.Rock", "Ripple.Radius", "IonCannon.Ripple", "IonCannon.Blast", "IonCannon.Beam",
        "IonCannon.Warhead", "IonCannon.Damage"};
    bool any = false;
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0] && !any; ++i) any = has(ini, s, keys[i]);
    if (!any) return;
    WarheadFx &e = *warheads.find_or_make(&warhead);
    if (has(ini, s, "Damage.Deployed")) e.deployed_damage = ini.Get_Float(s, "Damage.Deployed", e.deployed_damage);
    if (has(ini, s, "PreImpactAnim.Moves")) e.pre_impact_moves = ini.Get_Bool(s, "PreImpactAnim.Moves", e.pre_impact_moves);
    AnimTypeClass *anim = nullptr;
    if (read_type(ini, s, "Temporal.WarpAway", anim)) { e.warp_away_set = true; e.warp_away = anim; }
    if (has(ini, s, "IonCannon")) e.ion = ini.Get_Bool(s, "IonCannon", e.ion);
    if (has(ini, s, "IonCannon.Rock")) e.ion_rock = ini.Get_Bool(s, "IonCannon.Rock", e.ion_rock);
    if (has(ini, s, "Ripple.Radius")) e.ripple = ini.Get_Int(s, "Ripple.Radius", e.ripple);
    if (has(ini, s, "IonCannon.Ripple")) e.ripple = ini.Get_Int(s, "IonCannon.Ripple", e.ripple);   // wins
    if (read_type(ini, s, "IonCannon.Blast", anim)) { e.blast_set = true; e.blast = anim; }
    if (read_type(ini, s, "IonCannon.Beam", anim)) { e.beam_set = true; e.beam = anim; }
    WarheadTypeClass *wh = nullptr;
    if (read_type(ini, s, "IonCannon.Warhead", wh)) { e.ion_warhead_set = true; e.ion_warhead = wh; }
    if (has(ini, s, "IonCannon.Damage")) { e.ion_damage_set = true; e.ion_damage = ini.Get_Int(s, "IonCannon.Damage", 0); }
}

void fx_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

// WeaponTypeClass::Read_INI's end (Antares WeaponTypeExt::LoadFromINIFile, 0x7729C7/0x7729D6).
void fx_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    char const *s = weapon.Name();
    if (!has(ini, s, "Beam.IsHouseColor")) return;
    WeaponFx &e = *weapons.find_or_make(&weapon);
    e.beam_house_color = ini.Get_Bool(s, "Beam.IsHouseColor", e.beam_house_color);
}

void fx_weapon_removed(WeaponTypeClass const *weapon) { weapons.remove(weapon); }

// ParticleTypeClass::Read_INI's end (Antares ParticleTypeExt::LoadFromINIFile, 0x645405).
void fx_particle_type_read(ParticleTypeClass &type, CCINIClass &ini)
{
    char const *s = type.Name();
    bool p = has(ini, s, "Palette"), r = has(ini, s, "DamageRange");
    if (!p && !r) return;
    ParticleFx &e = *particles.find_or_make(&type);
    if (p) e.palette = read_palette(ini, s, "Palette", e.palette_set);
    if (r) e.damage_range = ini.Get_Float(s, "DamageRange", e.damage_range);
}

void fx_particle_type_removed(ParticleTypeClass const *type) { particles.remove(type); }

// TiberiumClass::Read_INI (Antares TiberiumExt::LoadFromINIFile, 0x721C7B/0x721CDC/0x721CE9).
void fx_tiberium_read(TiberiumClass &type, CCINIClass &ini)
{
    char const *s = type.Name();
    TiberiumFx &e = *tiberiums.find_or_make(&type);
    if (has(ini, s, "Damage")) { e.damage_set = true; e.damage = ini.Get_Int(s, "Damage", e.damage); }
    WarheadTypeClass *wh = nullptr;
    if (read_type(ini, s, "Warhead", wh)) { e.warhead_set = true; e.warhead = wh; }
    if (has(ini, s, "Heal.Step")) { e.step_set = true; e.step = ini.Get_Int(s, "Heal.Step", e.step); }
    if (has(ini, s, "Heal.IStep")) { e.istep_set = true; e.istep = ini.Get_Int(s, "Heal.IStep", e.istep); }
    if (has(ini, s, "Heal.UStep")) { e.ustep_set = true; e.ustep = ini.Get_Int(s, "Heal.UStep", e.ustep); }
    if (has(ini, s, "Heal.Delay")) { e.delay_set = true; e.delay = ini.Get_Float(s, "Heal.Delay", e.delay); }
    if (read_type(ini, s, "ExplosionWarhead", wh)) { e.xwarhead_set = true; e.xwarhead = wh; }
    if (has(ini, s, "ExplosionDamage")) { e.xdamage_set = true; e.xdamage = ini.Get_Int(s, "ExplosionDamage", e.xdamage); }
    if (has(ini, s, "Debris.Chance")) e.debris_chance = ini.Get_Int(s, "Debris.Chance", e.debris_chance);
}

// ~TiberiumClass: by pointer only.
void fx_tiberium_removed(TiberiumClass const *type) { tiberiums.remove(type); }

// BulletTypeClass::Read_INI and ~BulletTypeClass (Antares BulletTypeExt ImageConvert.clear()).
void fx_bullet_type_reset(BulletTypeClass const *type) { bullet_pals.remove(type); }

// After a saved game is loaded (ares_load.cpp after_load): the per-object tables go, and the particle
// and Tiberium types (not read again by the game after a load) are read again.
void fx_after_load()
{
    ions.clear();
    waves.clear();
    bullet_pals.clear();
    beam_slot = 0;
    beam_weapon = nullptr;
    particles.clear();
    tiberiums.clear();
    if (!RuleINI) return;
    for (int i = 0; i < ParticleTypes.Count(); ++i)
        if (ParticleTypes[i]) fx_particle_type_read(*ParticleTypes[i], *RuleINI);
    for (int i = 0; i < Tiberiums.Count(); ++i)
        if (Tiberiums[i]) fx_tiberium_read(*Tiberiums[i], *RuleINI);
}

// Accessors for the Tiberium hooks of other areas (Antares TiberiumExt::GetDamage/GetWarhead/
// GetHealStep/GetHealDelay; FootClass_UpdatePosition_TiberiumDamage, the Tiberium heal).
int fx_tiberium_damage(TiberiumClass const *type)
{
    TiberiumFx const *e = tib(type);
    int damage = type ? type->Power / 10 : 1;
    if (damage < 1) damage = 1;
    return e && e->damage_set ? e->damage : damage;
}

WarheadTypeClass const *fx_tiberium_warhead(TiberiumClass const *type)
{
    TiberiumFx const *e = tib(type);
    return e && e->warhead_set ? e->warhead : Rule->C4Warhead;
}

double fx_tiberium_heal_delay(TiberiumClass const *type)
{
    TiberiumFx const *e = tib(type);
    return e && e->delay_set ? e->delay : Rule->TiberiumHeal;
}

int fx_tiberium_heal_step(TiberiumClass const *type, int rtti, int step)
{
    TiberiumFx const *e = tib(type);
    if (!e) return step;
    if (rtti == RTTI_INFANTRY || rtti == RTTI_INFANTRYTYPE) return e->istep_set ? e->istep : step;
    if (rtti == RTTI_UNIT || rtti == RTTI_UNITTYPE) return e->ustep_set ? e->ustep : step;
    return e->step_set ? e->step : step;
}

// ==== animations =====================================================================================

// AnimClass::Bounce_AI (Antares AnimClass_UpdateBounce_Damage 0x4239F0): a bounce hurts only with a
// DamageRadius >= 0, a Warhead and some Damage.
bool fx_anim_bounce_damages(AnimTypeClass const *type)
{
    return type && type->DamageRadius >= 0 && type->Warhead != nullptr && (int)type->Damage != 0;
}

// AnimClass::AI (Antares AnimClass_Update_DamageDelay 0x424538): the anim's damage, Damage.Delay and
// Weapon= with it. True when damage was dealt (the caller then stops if the anim is gone).
bool fx_anim_damage(AnimClass *anim)
{
    AnimTypeClass const *type = anim->Type;
    AnimFx const *e = anims.find(type);
    int multiplier = (anim->OwnerObject && anim->OwnerObject->Fetch_RTTI() == RTTI_TERRAIN) ? 5 : 1;
    int damage;
    bool spend;
    if (e && e->damage_delay > 0 && type->Damage >= 1.0) {
        spend = false;
        anim->Accum += 1.0;
        if (anim->Accum < e->damage_delay) return false;
        damage = (int)type->Damage * multiplier;
    } else {
        spend = true;
        anim->Accum += multiplier * type->Damage;
        if (anim->Accum < 1.0) return false;
        damage = (int)anim->Accum;
    }
    if (damage <= 0 || anim->IsInert) return false;
    anim->Accum = spend ? anim->Accum - damage : 0.0;

    Coord coord = anim->Center_Coord();
    if (e && e->weapon) {
        WeaponTypeClass *weapon = e->weapon;
        if (weapon->Bullet) {
            BulletClass *bullet = Create_Bullet(weapon->Bullet, &Map[coord], nullptr, damage, weapon->WarheadPtr, 0,
                weapon->IsBright);
            if (bullet) {
                bullet->Range = 0;
                bullet->WeaponType = weapon;
                bullet->Limbo();
                bullet->Detonate(coord);
                bullet->Delete_Me();
            }
        }
        if (log_once(0)) fprintf(stderr, "ares: anim %s fires %s for %d (Damage.Delay %d)\n", type->Name(), weapon->Name(),
            damage, e->damage_delay);
        return true;
    }

    WarheadTypeClass const *warhead = type->Warhead;
    if (!warhead) warhead = strcmp(type->Name(), "INVISO") ? Rule->FlameDamage2 : Rule->C4Warhead;
    HouseClass *owner = anim->Owner;
    if (!owner && anim->OwnerObject && (anim->OwnerObject->AbstractFlags & 1))
        owner = ((TechnoClass *)anim->OwnerObject)->House;
    Explosion_Damage(coord, damage, nullptr, warhead, true, owner);
    if (e && e->damage_delay > 0 && log_once(1))
        fprintf(stderr, "ares: anim %s deals %d every %d frames\n", type->Name(), damage, e->damage_delay);
    return true;
}

// VoxelAnimClass::Bounce_AI (Antares VoxelAnimClass_Update_Damage 0x74A884): the bounce's damage, a copy
// (the game hurt with the type's Damage itself, and could change it), only with a radius, damage and
// warhead, walking on to the next object first (the hit one may leave the cell).
void fx_voxel_anim_damage(Coord const &coord, int damage, int radius, WarheadTypeClass const *warhead)
{
    if (radius < 0 || !damage || !warhead) return;
    ObjectClass *object = Map[coord].Cell_Occupier();
    while (object) {
        ObjectClass *next = object->Next;
        int distance = abs(object->Position.Y - coord.Y) + abs(object->Position.X - coord.X);
        if (distance <= radius) {
            int value = damage;
            object->Take_Damage(value, TacticalMap->Z_Lepton_To_Pixel(distance), warhead, nullptr, false, false, nullptr);
        }
        object = next;
    }
}

// AnimClass::Middle's end (Antares AnimClass_Expired_ScorchFlamer 0x4250C9/0x42511B/0x42513F): a Flamer
// anim spawns fires around; a Scorch anim on burnable ground leaves a SmallFire on what it is attached to.
void fx_anim_middle(AnimClass *anim)
{
    AnimTypeClass const *type = anim->Type;
    Coord coord = anim->Center_Coord();
    auto spawn = [&coord](AnimTypeClass const *fire, int dist) -> AnimClass * {
        if (!fire) return nullptr;
        Coord at = coord;
        if (dist > 0) {
            Coord near_coord = Coord_Scatter(coord, dist, false);
            at = Map.Closest_Free_Spot(near_coord, true);
        }
        int count = Scen->RandomNumber(1, 2);
        return new (ra2port::factory_alloc) AnimClass(fire, at, 0, count, ShapeFlags_Type(0x600), 0, false);
    };
    if (type->Flamer) {
        spawn(Rule->SmallFire, 64);
        if (Scen->RandomNumber(0, 99) < 50) spawn(Rule->SmallFire, 160);
        if (Scen->RandomNumber(0, 99) < 50) spawn(Rule->LargeFire, 112);
        if (log_once(2)) fprintf(stderr, "ares: flamer anim %s spawns fires\n", type->Name());
    } else if (type->Scorch) {
        if (anim->Get_Height_AGL() < 10) {
            switch (Map[coord].Land_Type()) {
            case LAND_WATER: case LAND_BEACH: case LAND_ICE: case LAND_ROCK:
                break;
            default:
                if (AnimClass *fire = spawn(Rule->SmallFire, 0)) {
                    if (anim->OwnerObject) fire->Attach_To(anim->OwnerObject);
                    if (log_once(3)) fprintf(stderr, "ares: scorch anim %s leaves a fire\n", type->Name());
                }
            }
        }
    }
}

// AnimClass::Middle (Antares AnimClass_Expired_SpawnsParticle 0x425002): SpawnsParticle.RangeMinimum/
// Maximum spread the particles in a ring around the anim. False: the game's own spawning.
bool fx_spawn_particles(AnimClass *anim)
{
    AnimTypeClass const *type = anim->Type;
    AnimFx const *e = anims.find(type);
    if (!e || (!e->range_min && !e->range_max) || type->SpawnsParticle < 0 || !GasSystem) return false;
    ParticleTypeClass *ptype = ParticleTypes[type->SpawnsParticle];
    int count = type->NumParticles;
    Coord center = anim->Center_Coord();
    int height = center.Z - Map.Get_Height_GL(center);
    double step = 6.283185307179586 / (count ? count : 1);
    double angle = 0.0;
    for (int index = count; index > 0; --index) {
        int distance = abs(Scen->RandomNumber(e->range_min, e->range_max));
        double radians = (Scen->RandomNumber(1, 0x7FFFFFFF) / 2147483648.0) * step + angle;
        Coord at(center.X + (int)(distance * cos(radians)), center.Y - (int)(sin(radians) * distance), center.Z);
        at.Z = Map.Get_Height_GL(at) + height;
        GasSystem->Spawn_Particle(ptype, at);
        angle += step;
    }
    if (log_once(4)) fprintf(stderr, "ares: anim %s spreads %d particles %d-%d leptons out\n", type->Name(), count,
        e->range_min, e->range_max);
    return true;
}

// ==== bullets ========================================================================================

// BulletClass::Draw_It (Antares BulletClass_Draw_SetAnimPalette 0x468379): a shape projectile draws in
// the CustomPalette of the anim of its image's name. Null: the game's choice.
ConvertClass *fx_bullet_palette(BulletTypeClass const *type)
{
    if (!type) return nullptr;
    if (BulletPal *p = bullet_pals.find(type)) return p->convert;
    ConvertClass *convert = nullptr;
    if (type->GraphicName[0]) {
        if (AnimTypeClass const *anim = anim_named(type->GraphicName)) convert = anim_palette(anim);
    }
    bullet_pals.find_or_make(type)->convert = convert;
    if (convert && log_once(5)) fprintf(stderr, "ares: projectile %s draws in its anim's palette\n", type->Name());
    return convert;
}

// BulletClass::AI (Antares BulletClass_Update_PreImpactAnim 0x46670F): while the PreImpactAnim plays, a
// PreImpactAnim.Moves=yes bullet goes where the anim is.
void fx_pre_impact_moves(BulletClass *bullet)
{
    WarheadFx const *e = bullet->Warhead ? warheads.find(bullet->Warhead) : nullptr;
    if (!e || !e->pre_impact_moves || !bullet->NextAnim) return;
    Coord coord = bullet->NextAnim->Center_Coord();
    bullet->Position = coord;
    bullet->TarCom = &Map[coord];
}

// ==== warheads =======================================================================================

// InfantryClass::Take_Damage (Antares InfantryClass_ReceiveDamage_DeployedDamage 0x517FC1).
double fx_deployed_damage(WarheadTypeClass const *warhead)
{
    WarheadFx const *e = warhead ? warheads.find(warhead) : nullptr;
    if (e && e->deployed_damage != 1.0 && log_once(6))
        fprintf(stderr, "ares: %s hits a deployed infantry x%.2f\n", warhead->Name(), e->deployed_damage);
    return e ? e->deployed_damage : 1.0;
}

// TemporalClass::AI (Antares TemporalClass_Update_WarpAway 0x71A900): the warp-away anim of the
// erasing weapon's warhead (Temporal.WarpAway; [General]WarpAway).
AnimTypeClass const *fx_warp_away(TechnoClass *owner, TechnoClass *target)
{
    WeaponTypeClass const *weapon = temporal_weapon(owner, target);
    WarheadFx const *e = weapon && weapon->WarheadPtr ? warheads.find(weapon->WarheadPtr) : nullptr;
    if (e && e->warp_away_set) {
        if (log_once(7)) fprintf(stderr, "ares: %s erases with %s\n", weapon->WarheadPtr->Name(),
            e->warp_away ? e->warp_away->Name() : "no anim");
        return e->warp_away;
    }
    return Rule->WarpAway;
}

// BulletClass::Detonate (Antares WarheadTypeExt::applyIonCannon): an IonCannon=yes warhead calls down
// an Ion Cannon blast (with a Ripple.Radius it lasts that long). False: not one (the ripple's own code
// in ares_visual.cpp then runs).
bool fx_ion_detonate(WarheadTypeClass const *warhead, Coord const &coord)
{
    WarheadFx const *e = warhead ? warheads.find(warhead) : nullptr;
    if (!e || !e->ion) return false;
    IonBlastClass *blast = new (ra2port::factory_alloc) IonBlastClass(coord);
    if (!blast) return true;
    blast->DisableIonBeam = 0;
    IonLink &link = *ions.find_or_make(blast);
    link.warhead = e;
    int lifetime = e->ripple + 1;
    link.lifetime = e->ripple > 0 && lifetime < 79 ? lifetime : 79;
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s calls an ion cannon blast at %d,%d\n", warhead->Name(), coord.X, coord.Y);
    }
    return true;
}

// IonBlastClass::AI, its first frame (Antares IonBlastClass_Update_Beam 0x53CC63; location: the blast's
// private Position, passed by the row): an Ares blast's
// anims, damage and flash. 0: not an Ares blast (the game's own); 1: done, the units rock; 2: done,
// IonCannon.Rock=no (no rocking this frame).
int fx_ion_first_frame(IonBlastClass *blast, Coord const &location)
{
    IonLink const *link = ions.find(blast);
    if (!link || !link->warhead) return 0;
    WarheadFx const &e = *link->warhead;
    CellClass &cell = Map[location];
    Coord blast_coord(location.X, location.Y, location.Z + 5);
    AnimTypeClass const *anim = cell.Land_Type() == LAND_WATER
        ? (Rule->SplashList.Count() > 0 ? Rule->SplashList[Rule->SplashList.Count() - 1] : nullptr)
        : (e.blast_set ? e.blast : Rule->IonBlast);
    if (anim) new (ra2port::factory_alloc) AnimClass(anim, blast_coord);
    AnimTypeClass const *beam = e.beam_set ? e.beam : Rule->IonBeam;
    if (beam) new (ra2port::factory_alloc) AnimClass(beam, blast_coord);
    WarheadTypeClass const *warhead = e.ion_warhead_set ? e.ion_warhead : Rule->IonCannonWarhead;
    int damage = e.ion_damage_set ? e.ion_damage : Rule->IonCannonDamage;
    if (warhead) {
        if (cell.IsUnderBridge) {
            Coord bridge(location.X, location.Y, location.Z + BRIDGE_LEPTON_HEIGHT);
            Explosion_Damage(bridge, damage, nullptr, warhead, true, nullptr);
        }
        Explosion_Damage(location, damage, nullptr, warhead, true, nullptr);
        Combat_Lighting(location, damage, warhead, false, 0);
    }
    return e.ion_rock ? 1 : 2;
}

// IonBlastClass::AI: the frame the blast ends on.
int fx_ion_lifetime(IonBlastClass const *blast)
{
    IonLink const *link = ions.find(blast);
    return link ? link->lifetime : ion_blast_lifetime(blast);
}

// ~IonBlastClass (Antares IonBlastClass_DTOR, IonBlastClass_Update_DTOR 0x53CC0D): by pointer only.
void fx_ion_removed(IonBlastClass const *blast) { ions.remove(blast); }

// ==== weapons ========================================================================================

// TechnoClass::Fire_At, before CreateRadBeam (Antares TechnoClass_FireRadBeam1 0x6FD64A reads the
// firing slot off the caller's stack): the slot and weapon of the beam being made.
void fx_rad_beam_begin(int which, WeaponTypeClass const *weapon)
{
    beam_slot = which;
    beam_weapon = weapon;
}

// TechnoClass::CreateRadBeam: the FLH the beam starts at.
int fx_rad_beam_slot() { return beam_slot; }

// TechnoClass::CreateRadBeam: the beam's colour. Beam.IsHouseColor=yes: the firer's house colour (or
// [Radiation]RadColor without a house); otherwise the game's (Beam.Color is set after, ares_visual.cpp).
RGBClass fx_rad_beam_color(TechnoClass const *techno, RGBClass const &color)
{
    WeaponFx const *e = beam_weapon ? weapons.find(beam_weapon) : nullptr;
    WeaponTypeClass const *weapon = beam_weapon;
    beam_slot = 0;
    beam_weapon = nullptr;
    if (!e || !e->beam_house_color) return color;
    if (log_once(8)) fprintf(stderr, "ares: %s rad beam in house colour\n", weapon->Name());
    return techno && techno->House ? techno->House->RemapColorRGB : Rule->RadColor;
}

// The wave's weapon (TechnoClass::Fire_At via ares::wave_created; Antares WeaponTypeExt::WaveExt).
void fx_wave_created(WaveClass *wave, WeaponTypeClass const *weapon)
{
    if (!wave) return;
    if (!weapon) { waves.remove(wave); return; }
    waves.find_or_make(wave)->weapon = (WeaponTypeClass *)weapon;
}

// ~WaveClass (via ares::wave_removed): by pointer only.
void fx_wave_removed(WaveClass const *wave) { waves.remove(wave); }

// WaveClass::Sonic_Damage (Antares WaveClass_DamageCell 0x75F38F): the wave hurts with the weapon that
// fired it, not the firer's primary. Null: unknown (the game's own).
WeaponTypeClass *fx_wave_weapon(WaveClass const *wave)
{
    WaveLink const *link = waves.find(wave);
    if (link && link->weapon && log_once(9)) fprintf(stderr, "ares: wave of %s damages a cell\n", link->weapon->Name());
    return link ? link->weapon : nullptr;
}

// ==== particles ======================================================================================

// ParticleClass::Draw_It (Antares ParticleClass_Draw_Palette 0x62D015): Palette=; null: ANIM.PAL.
ConvertClass *fx_particle_palette(ParticleTypeClass const *type)
{
    ParticleFx const *e = type ? particles.find(type) : nullptr;
    return e ? e->palette : nullptr;
}

// ParticleClass::Gas_AI (Antares ParticleClass_Update_Gas_DamageRange 0x62C23D): with a DamageRange,
// everything within that many cells of the particle is hurt (each once). False: the game's own damage.
bool fx_particle_gas_damage(ParticleClass *particle)
{
    ParticleTypeClass const *type = particle->Class;
    ParticleFx const *e = type ? particles.find(type) : nullptr;
    double range = e ? e->damage_range : 0.0;
    if (range <= 0.0) return false;
    enum { MAX_OBJECTS = 256 };
    ObjectClass *items[MAX_OBJECTS];
    int count = 0;
    Coord const center = particle->Position;
    double range_sq = (range * 256.0) * (range * 256.0);
    Cell cell = center.As_Cell();
    int rings = (int)ceil(range);
    if (rings > 256) rings = 256;
    int cells = spread_count(rings);
    for (int i = 0; i < cells; ++i) {
        short sx, sy;
        spread_offset(rings, i, sx, sy);
        Cell at((short)(cell.X + sx), (short)(cell.Y + sy));
        CellClass &c = Map[at];
        if (&c == &InvalidCell) continue;
        ObjectClass *object = c.Cell_Occupier(c.IsUnderBridge);
        while (object) {
            ObjectClass *next = object->Next;
            double dx = object->Position.X - center.X, dy = object->Position.Y - center.Y, dz = object->Position.Z - center.Z;
            if (dx * dx + dy * dy + dz * dz <= range_sq) {
                bool seen = false;
                for (int k = 0; k < count && !seen; ++k) seen = items[k] == object;
                if (!seen && count < MAX_OBJECTS) items[count++] = object;
            }
            object = next;
        }
    }
    ParticleSystemClass *system = particle->System;
    HouseClass *house = system ? system->OwnerHouse : nullptr;
    for (int i = 0; i < count; ++i) {
        ObjectClass *object = items[i];
        if (object->IsActive && object->Strength > 0) {
            int distance = TacticalMap->Z_Lepton_To_Pixel(abs(center.X - object->Position.X) + abs(center.Y - object->Position.Y));
            int value = type->Damage;
            object->Take_Damage(value, distance, type->Warhead, nullptr, false, false, house);
        }
    }
    if (log_once(10)) fprintf(stderr, "ares: gas %s hits %d objects within %.1f cells\n", type->Name(), count, range);
    return true;
}

// Detach_This_From_All (Antares AnnounceInvalidPointer_Particle 0x72590E): a particle going away only
// leaves its system's list (nothing else points at particles). Reached from ~ParticleClass: no
// virtual calls.
void fx_particle_detached(ParticleClass *particle)
{
    ParticleSystemClass *system = particle->System;
    if (!system) return;
    // the system's own Detach (called without the vtable: it only takes the particle off its list here)
    system->ParticleSystemClass::Detach(particle, true);
}

// ==== Tiberium =======================================================================================

// Chain_Reaction_Damage, an empty stub left from Tiberian Sun (Antares CellChainReact 0x489270), called
// by Explosion_Damage (Antares DamageArea_ChainReaction 0x48964F), terrain and waves: a ChainReaction
// overlay holding Tiberium explodes with some of it and may set off its neighbours.
void fx_chain_reaction(Cell const &at)
{
    static int const react_chance_multiplier = 5;
    static int const spread_chance = 80;
    static int const min_delay = 15;
    static int const max_delay = 120;
    CellClass *cell = &Map[at];
    if (cell == &InvalidCell) return;
    int tib_index = cell->Tiberium_Type_Here();
    TiberiumClass *tiberium = tib_index >= 0 && tib_index < Tiberiums.Count() ? Tiberiums[tib_index] : nullptr;
    OverlayTypeClass *overlay = cell->Overlay >= 0 && cell->Overlay < OverlayTypes.Count() ? OverlayTypes[cell->Overlay] : nullptr;
    if (!tiberium || !overlay || !overlay->IsChainReaction || cell->OverlayData <= 1) return;
    Coord coord = cell->Center_Coord();
    if (Scen->RandomNumber(0, 99) >= react_chance_multiplier * cell->OverlayData) return;
    bool full_grown = cell->OverlayData >= 11;
    unsigned char delta = (unsigned char)(cell->OverlayData / 2);
    int damage = tiberium->Power * delta;
    cell->OverlayData = (unsigned char)(cell->OverlayData - delta);
    cell->Register_For_Redraw();
    WarheadTypeClass const *warhead = fx_tiberium_explosion_warhead(tiberium);
    if (AnimTypeClass const *boom = Combat_Anim(4 * damage, warhead, cell->Land_Type(), coord))
        new (ra2port::factory_alloc) AnimClass(boom, coord, 0, 1, ShapeFlags_Type(0x600), 0);
    Explosion_Damage(coord, damage, nullptr, warhead, false, nullptr);
    if (AnimTypeClass const *inviso = anim_named("INVISO")) {
        for (int i = 0; i < 8; ++i) {
            CellClass &neighbour = cell->Adjacent_Cell((FacingType)i);
            // as Ares: the centre cell's Tiberium is asked, not the neighbour's
            if (cell->Tiberium_Type_Here() != -1 && neighbour.OverlayData > 2) {
                if (Scen->RandomNumber(0, 99) < spread_chance) {
                    int delay = Scen->RandomNumber(min_delay, max_delay);
                    new (ra2port::factory_alloc) AnimClass(inviso, neighbour.Center_Coord(), delay, 1, ShapeFlags_Type(0x600), 0);
                }
            }
        }
    }
    if (full_grown) tiberium->Queue_Growth(at);
    if (log_once(11)) fprintf(stderr, "ares: Tiberium chain reaction at %d,%d for %d\n", at.X, at.Y, damage);
}

// AnimClass::Start (Antares AnimClass_ReInit_TiberiumChainReaction_Chance 0x424DD3): Debris.Chance.
bool fx_tiberium_debris(TiberiumClass const *type)
{
    TiberiumFx const *e = tib(type);
    return Scen->RandomNumber(0, 99) < (e ? e->debris_chance : 33);
}

// AnimClass::Start (Antares AnimClass_ReInit_TiberiumChainReaction_Damage 0x424EC5).
int fx_tiberium_explosion_damage(TiberiumClass const *type)
{
    TiberiumFx const *e = tib(type);
    return e && e->xdamage_set ? e->xdamage : Rule->TiberiumExplosionDamage;
}

WarheadTypeClass const *fx_tiberium_explosion_warhead(TiberiumClass const *type)
{
    TiberiumFx const *e = tib(type);
    return e && e->xwarhead_set ? e->xwarhead : Rule->C4Warhead;
}

// ==== EMP ============================================================================================

// BuildingClass::Mission_Deconstruction (Antares BuildingClass_Mi_Selling_EMPDuration 0x44A04C,
// EMPulse::UpdateSparkleAnim): the unit a paralysed building undeploys into stays paralysed, sparkling.
void fx_emp_transfer(TechnoClass *from, UnitClass *to)
{
    if (!from || !to) return;
    to->EMPLockRemaining = from->EMPLockRemaining;
    if (!to->EMPLockRemaining) return;
    if (to->Locomotion) {
        to->Locomotion->Power_Off();
        if (to->Locomotion->Is_Moving()) to->Locomotion->Stop_Moving();
    }
    if (AnimTypeClass const *spark = Rule->EMPulseSparkles) {
        AnimClass *anim = new (ra2port::factory_alloc) AnimClass(spark, to->Center_Coord(), 0, 0x7FFF);
        if (anim) anim->Attach_To(to);
    }
    if (log_once(12)) fprintf(stderr, "ares: undeployed unit keeps its EMP for %u frames\n", to->EMPLockRemaining);
}
}  // namespace ares
