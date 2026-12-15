// SPDX-License-Identifier: BSD-4-Clause
// Ares's combat leftovers in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Bullet/Hooks.cpp BulletClass_DetonateAt_Splits 0x469EBA, BulletClass_Fire_SplitsA/B
// 0x468EB9/0x468FFA; Ext/Bullet/Body.cpp CreateAttachedParticleSys; Ext/ParticleSystem/Hooks.cpp ObjectClass_Put
// 0x5F4FE7; Ext/Infantry/Hooks.MakeInf.cpp 0x5183DE/0x518575/0x518698../0x51887B/0x518A96/0x6E232E/0x469C4E),
// Copyright (c) 2008+, All Ares Contributors, written against the decompiled classes (vendor/ra2-decomp).
//   [Projectile] Airburst=yes / Splits=yes: the airburst is Ares's. Without Splits each cell within
//   AirburstSpread= (cells, default 1.5: the 3x3 block) of the detonation (or of the target, AroundTarget=yes)
//   gets one AirburstWeapon shot. With Splits=yes Cluster= shots fall on the technos within five cells
//   (four leptons short) the airburst warhead can affect (RetargetSelf=no spares the firer), the rest on
//   random cells within three of the destination; RetargetAccuracy= the chance a shot keeps the original
//   target. The airburst shots fall straight down at the weapon's Speed and have its ProjectileRange.
//   A splitting projectile is not scattered by Cluster= on its own detonation (Bullet_Explodes).
//   [Projectile] AttachedSystem= a particle system made when the projectile is placed, following it.
//   [AnimType] MakeInfantryOwner= also for the infantry death anims (InfantryExplode, FlamingInfantry,
//   electrocution, InfantryHeadPop, InfantryNuked, InfantryBrute: owner by kind, invoker none),
//   InfantryVirus (invoker; on the gas death the default owner keeps the anim's own colours),
//   InfantryMutate (invoker), the PlayAnimAt trigger action (the trigger's house) and the warhead's
//   explosion anim when it makes infantry (invoker: the firer's house; victim: the target's).
//   An InfantryVirus anim without a valid SpawnsParticle no longer spawns a gas particle (Ares's bonus).
// The split keys are read here again (ares_bullet.cpp reads them into its own table but has no accessor).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_map.h"
#include "_rules.h"
#include "rules.h"
#include "abstract.h"
#include "anim.h"
#include "animtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "house.h"
#include "map.h"
#include "object.h"
#include "partsys.h"
#include "psystype.h"
#include "scenario.h"
#include "scheme.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "weapon.h"
#include "velocity.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct CombatBulletType {
    bool splits = false;
    bool retarget_self = true;
    double retarget_accuracy = 0.0;
    double airburst_spread = 1.5;
    int around_target = -1;   // -1: Splits
    ParticleSystemTypeClass *attached_system = nullptr;
};
struct CombatBullet { bool made_system = false; };
struct CombatAnim { int owner = 1; };   // OwnerHouseKind (1: Invoker, the Antares default)

ExtMap<BulletTypeClass, CombatBulletType> bullet_types;
ExtMap<BulletClass, CombatBullet> bullets;
ExtMap<AnimTypeClass, CombatAnim> anim_types;
const CombatBulletType kBulletDefaults;

bool combat_log()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") && atoi(getenv("RA2_NATIVE_ARES_LOG")) ? 1 : 0;
    return on == 1;
}
bool combat_log_some(int &count) { return combat_log() && count++ < 5; }

bool combat_has(CCINIClass &ini, char const *section, char const *key)
{
    char buffer[64];
    return ini.Get_String(section, key, "", buffer, sizeof buffer) > 0;
}

CombatBulletType const &bullet_ext(BulletTypeClass const *type)
{
    CombatBulletType const *e = type ? bullet_types.find(type) : nullptr;
    return e ? *e : kBulletDefaults;
}

// A random value in [0, 1) from the scenario generator.
double combat_random_double() { return Scen->RandomNumber(1, 0x7FFFFFFF) / 2147483648.0; }

// The cell at a position, or nullptr off the map.
CellClass *combat_try_cell(Cell const &cell)
{
    CellClass &c = Map[cell];
    return &c == &InvalidCell ? nullptr : &c;
}

double combat_distance(Coord const &a, Coord const &b)
{
    double dx = a.X - b.X, dy = a.Y - b.Y, dz = a.Z - b.Z;
    return sqrt(dx * dx + dy * dy + dz * dz);
}

HouseClass *house_of(AbstractClass *target)
{
    if (!target || !(target->AbstractFlags & 1)) return nullptr;   // TechnoClass (generic_cast<TechnoClass*>)
    return ((TechnoClass *)target)->House;
}
}  // namespace

// ---- INI ---------------------------------------------------------------------------------------

// BulletTypeClass::Read_INI's end (dispatched from ares_bullet.cpp bullet_type_read_ini).
void combat_read_bullet_type(BulletTypeClass &type, CCINIClass &ini)
{
    char const *id = type.Name();
    CombatBulletType &e = *bullet_types.find_or_make(&type);
    e.splits = ini.Get_Bool(id, "Splits", e.splits);
    e.retarget_self = ini.Get_Bool(id, "RetargetSelf", e.retarget_self);
    e.retarget_accuracy = ini.Get_Float(id, "RetargetAccuracy", e.retarget_accuracy);
    e.airburst_spread = ini.Get_Float(id, "AirburstSpread", e.airburst_spread);
    if (combat_has(ini, id, "AroundTarget")) e.around_target = ini.Get_Bool(id, "AroundTarget", false) ? 1 : 0;
    char text[64];
    if (ini.Get_String(id, "AttachedSystem", "", text, sizeof text) > 0) {
        e.attached_system = (!strcasecmp(text, "none") || !strcasecmp(text, "<none>")) ? nullptr : ParticleSystemTypeClass::Find_Or_Make(text);
        if (combat_log()) fprintf(stderr, "ares: [%s] AttachedSystem=%s\n", id, text);
    }
}

void combat_bullet_type_removed(BulletTypeClass const *type) { bullet_types.remove(type); }

// AnimTypeClass::Read_INI's end (dispatched from ares_weapons.cpp weapons_read_anim): MakeInfantryOwner,
// read again for the kind (InfantryVirus resets the colours only for Invoker).
void combat_read_anim(AnimTypeClass &type, CCINIClass &ini)
{
    char text[32];
    if (!ini.Get_String(type.Name(), "MakeInfantryOwner", "", text, sizeof text) || !text[0]) return;
    static char const *const kinds[8] = {"default", "invoker", "killer", "victim", "civilian", "special", "neutral", "random"};
    for (int i = 0; i < 8; ++i)
        if (!strcasecmp(text, kinds[i])) anim_types.find_or_make(&type)->owner = i;
}

void combat_anim_removed(AnimTypeClass const *type) { anim_types.remove(type); }

// ---- airburst / splits -------------------------------------------------------------------------

// Antares BulletTypeExt::HasSplitBehavior: "behavior in FS: Splits defaults to Airburst".
bool combat_bullet_splits(BulletTypeClass const *type)
{
    return type && (type->IsAirburst || bullet_ext(type).splits);
}

// BulletClass::Detonate's airburst (Antares BulletClass_DetonateAt_Splits 0x469EBA).
void combat_bullet_airburst(BulletClass *bullet, TechnoClass *payback)
{
    BulletTypeClass const *type = bullet->Class;
    CombatBulletType const &e = bullet_ext(type);
    if (!type->IsAirburst && !e.splits) return;

    int cluster = type->Cluster;
    bool around = e.around_target >= 0 ? e.around_target != 0 : e.splits;
    Coord dest = around ? (bullet->TarCom ? bullet->TarCom->Center_Coord() : bullet->Center_Coord()) : bullet->Center_Coord();
    Cell cell_dest = dest.As_Cell();

    DynamicVectorClass<AbstractClass *> targets;
    WeaponTypeClass *weapon = type->AirburstWeapon;

    if (!e.splits) {
        // default hardcoded YR way: hit each cell around the destination once (CellRangeIterator, row by row)
        double radius = e.airburst_spread;
        int range = (int)floor(radius + 0.99) * 2 + 1;
        int left = cell_dest.X - range / 2, top = cell_dest.Y - range / 2;
        for (int y = top; y <= top + range; ++y) {
            for (int x = left; x <= left + range; ++x) {
                double dx = x - cell_dest.X, dy = y - cell_dest.Y;
                if (dx * dx + dy * dy > radius * radius) continue;
                if (CellClass *c = combat_try_cell(Cell(x, y))) targets.Add(c);
            }
        }
        cluster = targets.Count();
    } else {
        WarheadTypeClass const *warhead = weapon ? weapon->WarheadPtr : nullptr;
        HouseClass *firer_house = payback ? payback->House : nullptr;
        bool anti_air = weapon && weapon->Bullet && weapon->Bullet->IsAntiAircraft;
        for (int i = 0; i < Technos.Count(); ++i) {
            TechnoClass *techno = Technos[i];
            if (!techno->IsInPlayfield || !techno->IsDown || techno->Strength <= 0) continue;
            if (!e.retarget_self && techno == payback) continue;
            if (!warhead_can_affect(warhead, techno, firer_house)) continue;
            if (combat_distance(dest, techno->Center_Coord()) >= 0x500) continue;
            if (!anti_air && techno->In_Air()) continue;
            targets.Add(techno);
        }
        int const range = 3;
        while (targets.Count() < cluster) {
            int x = Scen->RandomNumber(-range, range);
            int y = Scen->RandomNumber(-range, range);
            targets.Add(&Map[Cell(cell_dest.X + x, cell_dest.Y + y)]);
        }
    }

    static int logged = 0;
    if (combat_log_some(logged))
        fprintf(stderr, "ares: [%s] airburst%s: %d shots of %s over %d targets\n", type->Name(), e.splits ? " (Splits)" : "",
            cluster, weapon ? weapon->Name() : "<none>", targets.Count());

    for (int i = 0; i < cluster; ++i) {
        AbstractClass *target = bullet->TarCom;
        if (!e.splits) {
            target = targets[i];
        } else if (!target || e.retarget_accuracy < combat_random_double()) {
            if (targets.Count() <= 0) break;
            int index = Scen->RandomNumber(0, targets.Count() - 1);
            target = targets[index];
            if (target == payback) {
                if (combat_random_double() > 0.5) {
                    index = Scen->RandomNumber(0, targets.Count() - 1);
                    target = targets[index];
                }
            }
            targets.Delete_Index(index);
        }

        if (target && weapon) {
            BulletClass *shot = Create_Bullet(weapon->Bullet, target, payback, weapon->Attack, weapon->WarheadPtr, weapon->MaxSpeed, weapon->IsBright);
            if (shot) {
                shot->Range = weapon_projectile_range(weapon);
                // AresDir::FromFacing<5>(random 0..31), almost straight down
                int raw = Scen->RandomNumber(0, 31) << 11;
                double radians = (raw - 0x3FFF) * -(6.283185307179586 / 65536.0);
                double const cos_factor = -2.44921270764e-16;
                double flat = cos_factor * shot->MaxSpeed;
                TVelocity3D<double> velocity(cos(radians) * flat, sin(radians) * flat, (double)-shot->MaxSpeed);
                shot->Unlimbo(bullet->PositionCoord, velocity);
            }
        }
    }
}

// ---- attached particle system ------------------------------------------------------------------

// BulletClass::Unlimbo, once placed on the map (Antares ObjectClass_Put 0x5F4FE7, which runs inside the
// ObjectClass::Unlimbo the bullet's calls; BulletExt::CreateAttachedParticleSys). The firer is passed in: Payback
// is private to BulletClass.
void combat_bullet_attached_system(BulletClass *bullet, TechnoClass *owner)
{
    if (!bullet) return;
    ParticleSystemTypeClass *type = bullet_ext(bullet->Class).attached_system;
    if (!type) return;
    CombatBullet *b = bullets.find_or_make(bullet);
    if (b->made_system) return;
    b->made_system = true;
    HouseClass *house = owner ? owner->House : nullptr;
    new ParticleSystemClass(type, bullet->PositionCoord, owner, bullet, COORD_NONE, house);
    static int logged = 0;
    if (combat_log_some(logged)) fprintf(stderr, "ares: [%s] AttachedSystem %s made\n", bullet->Class->Name(), type->Name());
}

// BulletClass's destructor (Antares BulletClass_DTOR 0x4665E9).
void combat_bullet_removed(BulletClass const *bullet) { bullets.remove(bullet); }

// After a saved game is loaded: the bullets are new objects.
void combat_after_load() { bullets.clear(); }

// ---- MakeInfantryOwner on more anims ------------------------------------------------------------

// Antares InfantryClass_ReceiveDamage_InfantryVirus2 (0x51887B): the gas death's InfantryVirus anim; the
// Invoker kind (the default) keeps the anim's own colours.
void combat_virus_anim_owner(AnimClass *anim, HouseClass *invoker, HouseClass *victim)
{
    if (!anim || !anim->Type) return;
    anim_make_infantry_owner(anim, invoker, victim, invoker);
    CombatAnim const *e = anim_types.find(anim->Type);
    if ((e ? e->owner : 1) == 1) anim->LightConvert = nullptr;
}

// Antares BulletClass_DetonateAt_DamageAnimSelected (0x469C4E): the warhead's explosion anim, when it makes
// infantry.
void combat_detonate_anim_owner(AnimClass *anim, TechnoClass *payback, AbstractClass *target)
{
    if (!anim || !anim->Type || anim->Type->MakeInfantry <= -1) return;
    HouseClass *invoker = payback ? payback->House : nullptr;
    anim_make_infantry_owner(anim, invoker, house_of(target), invoker);
}
}  // namespace ares
