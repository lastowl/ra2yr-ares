// SPDX-License-Identifier: BSD-4-Clause
// Ares's custom missiles in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/CustomMissile.cpp; Ext/TechnoType/Body.cpp #245 custom missiles and
// Initialize; Utilities/TemplateDef.h read<RocketStruct>), Copyright (c) 2008+, All Ares Contributors.
//   [AircraftType] Missile.Custom=yes: the aircraft flies as a V3-style rocket (RocketLocomotion) with its
//   own flight data instead of the [General] V3Rocket/DMisl data the game picks by type:
//   Missile.PauseFrames/.TiltFrames/.PitchInitial/.PitchFinal/.TurnRate/.RaiseRate/.Acceleration/
//   .Altitude/.Damage/.EliteDamage/.BodyLength/.LazyCurve (all 0/no when unset, as Ares), and
//   Missile.Warhead= / Missile.EliteWarhead= (the blast's warhead, elite when the spawner is). Spawners
//   treat it as a spawned missile (launch timer PauseFrames + TiltFrames).
//   [AircraftType] Missile.TakeOffAnim= (V3TAKOFF), Missile.TrailerAnim= (V3TRAIL),
//   Missile.TrailerSeparation= (3 frames): the launch flash and the trail, for any rocket.
//   Mental Omega: [V2ROCKET] (V2 launcher), [PSBOM] (Resheph sub, PSBOMLOAD take-off, DUMMY trail every 3
//   frames), [ICBMROCKET] (Topol-M).
// Not ported (Mental Omega sets none): Missile.Weapon= / Missile.EliteWeapon= (a weapon detonated instead
// of the warhead, Antares RocketLocomotionClass_Explode_CustomMissile2 0x663218), Missile.Type.
// One deviation: a custom missile whose Missile.Warhead names no warhead keeps the game's warhead (Ares
// would detonate a null warhead).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "anim.h"
#include "animtype.h"
#include "techtype.h"
#include "warhead.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { MISSILE_NAME_MAX = 32 };
struct Missile {
    bool custom = false;
    RocketStruct data;
    char warhead[MISSILE_NAME_MAX] = "";          // Missile.Warhead ("" none)
    char elite_warhead[MISSILE_NAME_MAX] = "";    // Missile.EliteWarhead
    char takeoff[MISSILE_NAME_MAX] = "V3TAKOFF";  // Missile.TakeOffAnim ("" none)
    char trailer[MISSILE_NAME_MAX] = "V3TRAIL";   // Missile.TrailerAnim ("" none)
    int trailer_separation = 3;           // Missile.TrailerSeparation
    Missile() { memset(&data, 0, sizeof data); }
};
ExtMap<TechnoTypeClass, Missile> missiles;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}
int told = 0;

bool blank(char const *text) { return !text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>"); }

// Antares Valueable<T*>::Read: a name that is not a type keeps the old value; none/blank clears it.
template <class Find>
void read_name(CCINIClass &ini, char const *section, char const *key, char *out, Find find)
{
    char text[MISSILE_NAME_MAX * 2] = "";
    if (!ini.Get_String(section, key, "", text, sizeof text)) return;
    if (blank(text)) { out[0] = 0; return; }
    if (find(text)) snprintf(out, MISSILE_NAME_MAX, "%s", text);
    else if (logging()) fprintf(stderr, "ares: [%s] %s=%s names no such type\n", section, key, text);
}

AnimTypeClass *anim_named(char const *name)
{
    if (!name[0]) return nullptr;
    int i = AnimTypeClass::From_Name(name);
    return (i >= 0 && i < AnimTypes.Count()) ? AnimTypes[i] : nullptr;
}

bool any_key(CCINIClass &ini, char const *s)
{
    static char const *const keys[] = {
        "Missile.Custom", "Missile.PauseFrames", "Missile.TiltFrames", "Missile.PitchInitial",
        "Missile.PitchFinal", "Missile.TurnRate", "Missile.RaiseRate", "Missile.Acceleration",
        "Missile.Altitude", "Missile.Damage", "Missile.EliteDamage", "Missile.BodyLength",
        "Missile.LazyCurve", "Missile.Warhead", "Missile.EliteWarhead", "Missile.TakeOffAnim",
        "Missile.TrailerAnim", "Missile.TrailerSeparation"};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; ++i)
        if (ini.Is_Present(s, keys[i])) return true;
    return false;
}
}  // namespace

// TechnoTypeClass::Read_INI (Antares TechnoTypeExt::LoadFromINIFile, aircraft only).
void missile_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_AIRCRAFTTYPE) return;
    char const *s = type.Name();
    if (!missiles.find(&type) && !any_key(ini, s)) return;
    Missile &m = *missiles.find_or_make(&type);
    RocketStruct &d = m.data;
    m.custom = ini.Get_Bool(s, "Missile.Custom", m.custom);
    d.PauseFrames = ini.Get_Int(s, "Missile.PauseFrames", d.PauseFrames);
    d.TiltFrames = ini.Get_Int(s, "Missile.TiltFrames", d.TiltFrames);
    d.PitchInitial = (float)ini.Get_Float(s, "Missile.PitchInitial", d.PitchInitial);
    d.PitchFinal = (float)ini.Get_Float(s, "Missile.PitchFinal", d.PitchFinal);
    d.TurnRate = (float)ini.Get_Float(s, "Missile.TurnRate", d.TurnRate);
    if (ini.Is_Present(s, "Missile.RaiseRate"))   // sic (Ares): an integer read as a float
        d.RaiseRate = (int)(float)ini.Get_Float(s, "Missile.RaiseRate", d.RaiseRate);
    d.Acceleration = (float)ini.Get_Float(s, "Missile.Acceleration", d.Acceleration);
    d.Altitude = ini.Get_Int(s, "Missile.Altitude", d.Altitude);
    d.Damage = ini.Get_Int(s, "Missile.Damage", d.Damage);
    d.EliteDamage = ini.Get_Int(s, "Missile.EliteDamage", d.EliteDamage);
    d.BodyLength = ini.Get_Int(s, "Missile.BodyLength", d.BodyLength);
    d.LazyCurve = ini.Get_Bool(s, "Missile.LazyCurve", d.LazyCurve);
    d.Type = (AircraftTypeClass const *)&type;   // Ares: CustomMissileData.Type = the aircraft itself
    read_name(ini, s, "Missile.Warhead", m.warhead, WarheadTypeClass::From_Name);
    read_name(ini, s, "Missile.EliteWarhead", m.elite_warhead, WarheadTypeClass::From_Name);
    read_name(ini, s, "Missile.TakeOffAnim", m.takeoff, anim_named);
    read_name(ini, s, "Missile.TrailerAnim", m.trailer, anim_named);
    m.trailer_separation = ini.Get_Int(s, "Missile.TrailerSeparation", m.trailer_separation);
    if (logging() && told < 20) {
        ++told;
        fprintf(stderr, "ares: missile %s custom=%d warhead %s/%s take-off %s trailer %s every %d\n", s, m.custom,
                m.warhead, m.elite_warhead, m.takeoff[0] ? m.takeoff : "none", m.trailer[0] ? m.trailer : "none",
                m.trailer_separation);
    }
}

void missile_type_removed(ObjectTypeClass const *type) { missiles.remove((TechnoTypeClass const *)type); }

// The aircraft's own rocket data when Missile.Custom=yes (Antares 0x6622E0, 0x66305A, 0x6632F2, 0x6634F6).
RocketStruct const *missile_data(TechnoTypeClass const *type)
{
    Missile const *m = missiles.find(type);
    return (m && m->custom) ? &m->data : nullptr;
}

bool missile_custom(TechnoTypeClass const *type) { return missile_data(type) != nullptr; }

// Whether Ares's take-off / trailer data replaces the game's for the type (it has Missile.* keys; any other
// type keeps the game's V3TAKOFF / V3TRAIL every 3 frames, which are Ares's defaults too).
bool missile_has(TechnoTypeClass const *type) { return missiles.find(type) != nullptr; }

// RocketLocomotionClass::Detonate (Antares RocketLocomotionClass_Explode_CustomMissile 0x66305A).
WarheadTypeClass const *missile_warhead(TechnoTypeClass const *type, bool elite, WarheadTypeClass const *fallback)
{
    Missile const *m = missiles.find(type);
    if (!m || !m->custom) return fallback;
    WarheadTypeClass const *w = WarheadTypeClass::From_Name(elite ? m->elite_warhead : m->warhead);
    static int detonated = 0;
    if (logging() && detonated < 10) {
        ++detonated;
        fprintf(stderr, "ares: custom missile %s detonates, %s warhead %s, damage %d\n", type->Name(),
                elite ? "elite" : "rookie", w ? w->Name() : "(none: the game's)", elite ? m->data.EliteDamage : m->data.Damage);
    }
    return w ? w : fallback;
}

// The take-off flash (Antares RocketLocomotionClass_ILocomotion_Process_CustomMissileTakeoff1-3 0x66238A,
// 0x662512, 0x6627E5; SpawnManagerClass_Update_CustomMissileTakeoff 0x6B752E): false when the game's own
// V3TAKOFF is to be played.
bool missile_takeoff(TechnoTypeClass const *type, Coord const &where)
{
    Missile const *m = missiles.find(type);
    if (!m) return false;
    if (AnimTypeClass *anim = anim_named(m->takeoff))
        new AnimClass(anim, where, 2, 1, ShapeFlags_Type(0x600), -10, false);
    return true;
}

// The trail (Antares RocketLocomotionClass_ILocomotion_Process_CustomMissileTrailer 0x662D85): plays the
// type's trailer and gives the frames to the next one.
int missile_trailer(TechnoTypeClass const *type, Coord const &where)
{
    Missile const *m = missiles.find(type);
    if (!m) return 3;
    if (AnimTypeClass *anim = anim_named(m->trailer)) new AnimClass(anim, where);
    return m->trailer_separation;
}

// The spawner's launch timer for a custom missile (Antares SpawnManagerClass_Update_CustomMissile2 0x6B7A72).
int missile_launch_frames(TechnoTypeClass const *type)
{
    RocketStruct const *d = missile_data(type);
    return d ? d->PauseFrames + d->TiltFrames : 0;
}
}  // namespace ares
