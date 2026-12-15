// SPDX-License-Identifier: BSD-4-Clause
// Ares's bullet area in the native Yuri's Revenge (ares/README.md; the pilot): ported from Antares
// (vendor/antares/src/Ext/Bullet, Ext/BulletType), Copyright (c) 2008+, All Ares Contributors,
// written against the decompiled classes (vendor/ra2-decomp) instead of YRpp.
//   BulletType extra keys: Parachuted, BallisticScatter.Min/Max, AnimLength, and the ones later areas
//   use (SubjectToBuildings, SolidLevel, SubjectToTrenches, Splits, RetargetSelf, RetargetAccuracy,
//   AirburstSpread, AroundTarget), read now so the data layer is whole.
//   Not yet: AttachedSystem (needs the bullet's constructor hook), saved games (the extension data is
//   made again from the INI the type reads; a game loaded from a save has the defaults until then).
#include "always.h"
#include "geometry.h"
#include "bullet.h"
#include "_convert.h"
#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "aircraft.h"
#include "anim.h"
#include "building.h"
#include "bullettype.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "convert.h"
#include "draw.h"
#include "empulse.h"
#include "fly.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "inline.h"
#include "lightcon.h"
#include "map.h"
#include "missile.h"
#include "notify.h"
#include "overtype.h"
#include "partsys.h"
#include "radsite.h"
#include "rules.h"
#include "scheme.h"
#include "stimer.h"
#include "sun.h"
#include "swizzle.h"
#include "tactical.h"
#include "techno.h"
#include "tracker.h"
#include "trajhelp.h"
#include "unit.h"
#include "voxdrsys.h"
#include "warhead.h"
#include "weapon.h"
#include "cast.h"
#include "airstrike.h"
#include "bomb.h"
#include "bomblist.h"
#include "capmgr.h"
#include "parasite.h"
#include "scenario.h"
#include "tag.h"
#include "temporal.h"
#include "unittype.h"
#include "vanim.h"
#include "vector3.h"
#include "voc.h"
#include "revent.h"
#include "voxel.h"
#include "ccfile.h"
#include <stdio.h>
#include <stdlib.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
template <class T>
struct Nullable {
    T value = T();
    bool set = false;
    T get(T fallback) const { return set ? value : fallback; }
};

struct BulletTypeExt {
    bool SubjectToBuildings = false;
    int SolidLevel = 0;
    bool Parachuted = false;
    bool SubjectToTrenches = true;
    bool Splits = false;
    bool RetargetSelf = true;
    double RetargetAccuracy = 0.0;
    double AirburstSpread = 1.5;
    Nullable<bool> AroundTarget;
    Nullable<int> BallisticScatterMin, BallisticScatterMax;   // leptons
    int AnimLength = 0;
};

ExtMap<BulletTypeClass, BulletTypeExt> bullet_types;
const BulletTypeExt kDefaults;

BulletTypeExt const &ext(BulletTypeClass const *type)
{
    BulletTypeExt const *e = type ? bullet_types.find(type) : nullptr;
    return e ? *e : kDefaults;
}

// Test log (RA2_NATIVE_ARES_LOG=1): each Ares key read, and the first few times each feature acts.
bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") && atoi(getenv("RA2_NATIVE_ARES_LOG")) ? 1 : 0;
    return on == 1;
}
bool log_some(int &count) { return logging() && count++ < 5; }

bool has_key(CCINIClass &ini, char const *section, char const *key)
{
    char buffer[64];
    return ini.Get_String(section, key, "", buffer, sizeof buffer) > 0;
}
// A value in cells written as leptons (Antares read<Leptons>: the number times 256).
void read_leptons(CCINIClass &ini, char const *section, char const *key, Nullable<int> &out)
{
    if (!has_key(ini, section, key)) return;
    out.value = (int)(ini.Get_Float(section, key, 0.0) * 256.0);
    out.set = true;
}
}  // namespace

void bullet_type_read_ini(BulletTypeClass &type, CCINIClass &ini)
{
    fx_bullet_type_reset(&type);
    // Test aid (RA2_NATIVE_ARES_DUMP_INI=1): the first INI with [General] read here (the rules, as the
    // game parsed them out of its MIX files) saved as ARES_RULES_DUMP.INI in the write folder, to
    // make test mods from.
    static bool dumped = false;
    if (!dumped && getenv("RA2_NATIVE_ARES_DUMP_INI") && ini.Is_Present("General")) {
        dumped = true;
        CCFileClass file("ARES_RULES_DUMP.INI");
        ini.Save(file, false);
        fprintf(stderr, "ares: rules saved as ARES_RULES_DUMP.INI\n");
    }
    BulletTypeExt &e = *bullet_types.find_or_make(&type);
    char const *id = type.Name();
    if (logging()) {
        static char const *const keys[] = {"SubjectToBuildings", "SolidLevel", "Parachuted", "SubjectToTrenches",
            "AirburstSpread", "RetargetAccuracy", "Splits", "RetargetSelf", "AroundTarget",
            "BallisticScatter.Min", "BallisticScatter.Max", "AnimLength"};
        char value[64];
        for (char const *key : keys)
            if (ini.Get_String(id, key, "", value, sizeof value) > 0) fprintf(stderr, "ares: [%s] %s=%s\n", id, key, value);
    }
    e.SubjectToBuildings = ini.Get_Bool(id, "SubjectToBuildings", e.SubjectToBuildings);
    e.SolidLevel = ini.Get_Int(id, "SolidLevel", e.SolidLevel);
    e.Parachuted = ini.Get_Bool(id, "Parachuted", e.Parachuted);
    e.SubjectToTrenches = ini.Get_Bool(id, "SubjectToTrenches", e.SubjectToTrenches);
    e.AirburstSpread = ini.Get_Float(id, "AirburstSpread", e.AirburstSpread);
    e.RetargetAccuracy = ini.Get_Float(id, "RetargetAccuracy", e.RetargetAccuracy);
    e.Splits = ini.Get_Bool(id, "Splits", e.Splits);
    e.RetargetSelf = ini.Get_Bool(id, "RetargetSelf", e.RetargetSelf);
    if (has_key(ini, id, "AroundTarget")) {
        e.AroundTarget.value = ini.Get_Bool(id, "AroundTarget", false);
        e.AroundTarget.set = true;
    }
    read_leptons(ini, id, "BallisticScatter.Min", e.BallisticScatterMin);
    read_leptons(ini, id, "BallisticScatter.Max", e.BallisticScatterMax);
    e.AnimLength = ini.Get_Int(id, "AnimLength", e.AnimLength);
    combat_read_bullet_type(type, ini);
}

void bullet_type_removed(BulletTypeClass const *type) { bullet_types.remove(type); combat_bullet_type_removed(type); fx_bullet_type_reset(type); }

bool bullet_subject_to_trenches(BulletTypeClass const *type) { return ext(type).SubjectToTrenches; }
bool bullet_subject_to_buildings(BulletTypeClass const *type) { return ext(type).SubjectToBuildings; }
int bullet_solid_level(BulletTypeClass const *type) { return ext(type).SolidLevel; }

int ballistic_scatter(BulletTypeClass const *type, bool flak)
{
    BulletTypeExt const &e = ext(type);
    int scatter = Rule->BallisticScatter;
    int lo = e.BallisticScatterMin.get(flak ? 0 : scatter / 2);
    int hi = e.BallisticScatterMax.get(scatter);
    if (hi < lo) hi = lo;
    int picked = Scen->RandomNumber(lo, hi);
    static int logged = 0;
    if ((e.BallisticScatterMin.set || e.BallisticScatterMax.set) && log_some(logged))
        fprintf(stderr, "ares: [%s] scatter %d (%d..%d leptons)\n", type->Name(), picked, lo, hi);
    return picked;
}

int bullet_shape_number(BulletClass const &bullet)
{
    BulletTypeClass const *type = bullet.Class;
    if (type->AnimLow || type->AnimHigh) return bullet.AnimFrame;
    if (type->NoRotate) return 0;
    int facing = TechnoClass::BodyShape[DirType(fastmath::atan2(-bullet.Velocity.Y, bullet.Velocity.X)).As_Dir32()];
    int length = ext(type).AnimLength;
    if (length > 1) {
        static int logged = 0;
        if (log_some(logged)) fprintf(stderr, "ares: [%s] AnimLength %d frames per facing\n", type->Name(), length);
        int rate = type->AnimRate > 0 ? type->AnimRate : 1;
        return facing * length + (Frame / rate) % length;
    }
    return facing;
}

bool bullet_unlimbo(BulletClass &bullet, Coord const &coord)
{
    if (ext(bullet.Class).Parachuted) {
        bool placed = bullet.Paradrop(coord);
        static int logged = 0;
        if (log_some(logged)) fprintf(stderr, "ares: [%s] dropped by parachute: %s\n", bullet.Class->Name(), placed ? "placed" : "not placed");
        bullet.IsABomb = true;
        return placed;
    }
    return bullet.ObjectClass::Unlimbo(coord, DIR_N);
}
}  // namespace ares
