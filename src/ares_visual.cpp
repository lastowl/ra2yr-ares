// SPDX-License-Identifier: BSD-4-Clause
// Ares's visual tweaks in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.Art.cpp ObjectClass_SpawnParachuted_Animation 0x5F5ADD;
// Ext/WeaponType/Hooks.Bolt.cpp EBolt_Draw_Colors 0x4C1F33, EBolt_Draw_Color1/2/3 0x4C24BE/0x4C25CB/
// 0x4C26CF, TechnoClass_FireEBolt 0x6FD469, EBolt_DTOR 0x4C2951; Ext/WeaponType/Hooks.Beam.cpp
// TechnoClass_FireRadBeam2 0x6FD79C; Ext/WarheadType/Hooks.Ion.cpp IonBlastClass_Update_Duration
// 0x53CBF5, IonBlastClass_DTOR 0x53CB91; Ext/WarheadType/Body.cpp applyIonCannon), Copyright (c) 2008+,
// All Ares Contributors.
//   [TechnoType] Parachute.Anim= the animation a paradropped unit (a foot, not a building) hangs from,
//   in place of [General]Parachute. Mental Omega: 31 types (PARACHBIG, PARACHTD, YUNPARA, DUMMY).
//   [TechnoType] HealthBar.Hide=yes: no health bar and no pips when selected or hovered (Ares 3.0;
//   not in Antares). Mental Omega: 30 dummy/marker types.
//   [Weapon] Bolt.Color1/2/3=R,G,B: the colours of an IsElectricBolt's three arcs (unset: the game's
//   palette colours 10 (5 with IsAlternateColor), 10/5, 15). Bolt.Disable1/2/3=yes: that arc is not
//   drawn (Ares 3.0; Mental Omega sets none). Mental Omega: 35 weapons.
//   [Weapon] Beam.Color=R,G,B, Beam.Duration= (15), Beam.Amplitude= (40.0): an IsRadBeam's colour (unset:
//   [AudioVisual]RadColor, ChronoBeamColor for a Temporal warhead), period and wave amplitude.
//   Mental Omega: 18/7/7 weapons (healing and repair beams, radiation beams).
//   [Warhead] Ripple.Radius= (or IonCannon.Ripple=, which wins): a hit starts the Ion Cannon's ripple
//   shockwave (no beam, no damage) that lasts min(79, Ripple.Radius + 1) frames. Mental Omega: 29.
//   [Weapon] Bolt.ParticleSystem= (default [AudioVisual] DefaultSparkSystem; none: no sparks): the particle
//   system an electric bolt makes where it ends, owned by the firer (Antares EBolt_Fire_Particles 0x4C2AFF).
// Not ported: Parachute.Anim on countries and sides (Mental Omega sets none; [General]Parachute stays the
// fallback), Beam.IsHouseColor (none), IonCannon= and its .Blast/.Beam/.Warhead/
// .Damage/.Rock (none), and a ripple from a GenericWarhead superweapon. The ripples' and bolts' table is
// not saved: after a load a ripple runs its full 79 frames, a live bolt its default colours.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "animtype.h"
#include "object.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "weapon.h"
#include "rules.h"
#include "_rules.h"
#include "radbeam.h"
#include "ebolt.h"
#include "partsys.h"
#include "psystype.h"
#include "ionblast.h"
#include "tactical.h"
#include "_tactica.h"
#include "dsurface.h"
#include "_surface.h"
#include "convert.h"
#include "_convert.h"
#include "rgb.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct TypeVisual { AnimTypeClass *parachute = nullptr; bool hide_health = false; };
struct WeaponVisual {
    bool beam_color_set = false;
    RGBClass beam_color;
    int beam_duration = 15;
    double beam_amplitude = 40.0;
    bool beam_set = false;  // any Beam.* key given
    bool bolt_color_set[3] = {false, false, false};
    RGBClass bolt_color[3];
    bool bolt_disable[3] = {false, false, false};
    bool bolt_set = false;  // any Bolt.* key given
    bool bolt_particles_set = false;
    ParticleSystemTypeClass const *bolt_particles = nullptr;
};
struct WarheadVisual { int ripple = 0; };
struct BoltLink { WeaponVisual const *weapon = nullptr; };
struct RippleLink { int lifetime = 79; };

ExtMap<TechnoTypeClass, TypeVisual> types;
ExtMap<WeaponTypeClass, WeaponVisual> weapons;
ExtMap<WarheadTypeClass, WarheadVisual> warheads;
ExtMap<EBolt, BoltLink> bolts;
ExtMap<IonBlastClass, RippleLink> ripples;
int logged = 0;

bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") && logged < 30; }

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[64];
    return ini.Get_String(section, key, "", text, sizeof text) && text[0];
}

// Ares's R,G,B parse (INI_EX::Read3Bytes): three numbers, else the key is ignored.
bool read_rgb(CCINIClass &ini, char const *section, char const *key, RGBClass &out)
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    int r, g, b;
    if (sscanf(text, "%d,%d,%d", &r, &g, &b) != 3) return false;
    out = RGBClass((unsigned char)r, (unsigned char)g, (unsigned char)b);
    return true;
}
}  // namespace

// TechnoTypeClass::Read_INI's end (Antares TechnoTypeExt Parachute.Anim; Ares 3.0 HealthBar.Hide).
void visual_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    bool para = has(ini, section, "Parachute.Anim"), hide = has(ini, section, "HealthBar.Hide");
    if (!para && !hide) return;
    TypeVisual &v = *types.find_or_make(&type);
    if (para) {
        char text[64];
        ini.Get_String(section, "Parachute.Anim", "", text, sizeof text);
        AnimType anim = AnimTypeClass::From_Name(text);
        // Ares reads it with Find: an unknown name is ignored, "none" means the default.
        if (anim >= 0 && anim < AnimTypes.Count()) v.parachute = AnimTypes[anim];
        else if (!_stricmp(text, "none") || !_stricmp(text, "<none>")) v.parachute = nullptr;
    }
    if (hide) v.hide_health = ini.Get_Bool(section, "HealthBar.Hide", v.hide_health);
}

void visual_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// ObjectClass::Paradrop: the parachute for a foot (Antares ObjectClass_SpawnParachuted_Animation).
AnimTypeClass const *parachute_anim(ObjectClass const *object, AnimTypeClass const *fallback)
{
    if (!object || !(object->AbstractFlags & 4)) return fallback;
    TypeVisual const *v = types.find(object->Techno_Type_Class());
    if (!v || !v->parachute) return fallback;
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s drops on parachute %s\n", object->Techno_Type_Class()->Name(), v->parachute->Name());
    }
    return v->parachute;
}

// TechnoClass::Draw_Health_Bar: HealthBar.Hide skips the bar and the pips drawn with it.
bool health_bar_hidden(TechnoClass const *techno)
{
    TypeVisual const *v = techno ? types.find(techno->Techno_Type_Class()) : nullptr;
    return v && v->hide_health;
}

// WeaponTypeClass::Read_INI's end (Antares WeaponTypeExt Beam.* / Bolt.*).
void visual_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    char const *section = weapon.Name();
    static char const *const color_keys[3] = {"Bolt.Color1", "Bolt.Color2", "Bolt.Color3"};
    static char const *const disable_keys[3] = {"Bolt.Disable1", "Bolt.Disable2", "Bolt.Disable3"};
    bool any = has(ini, section, "Beam.Color") || has(ini, section, "Beam.Duration") || has(ini, section, "Beam.Amplitude");
    any = any || has(ini, section, "Bolt.ParticleSystem");
    for (int i = 0; i < 3 && !any; ++i) any = has(ini, section, color_keys[i]) || has(ini, section, disable_keys[i]);
    if (!any) return;
    WeaponVisual &v = *weapons.find_or_make(&weapon);
    if (read_rgb(ini, section, "Beam.Color", v.beam_color)) v.beam_color_set = true;
    if (has(ini, section, "Beam.Duration")) v.beam_duration = ini.Get_Int(section, "Beam.Duration", v.beam_duration);
    if (has(ini, section, "Beam.Amplitude")) v.beam_amplitude = ini.Get_Float(section, "Beam.Amplitude", v.beam_amplitude);
    v.beam_set = v.beam_color_set || v.beam_duration != 15 || v.beam_amplitude != 40.0;
    for (int i = 0; i < 3; ++i) {
        if (read_rgb(ini, section, color_keys[i], v.bolt_color[i])) v.bolt_color_set[i] = true;
        if (has(ini, section, disable_keys[i])) v.bolt_disable[i] = ini.Get_Bool(section, disable_keys[i], v.bolt_disable[i]);
    }
    if (has(ini, section, "Bolt.ParticleSystem")) {
        char text[64];
        ini.Get_String(section, "Bolt.ParticleSystem", "", text, sizeof text);
        v.bolt_particles_set = true;
        v.bolt_particles = (!text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>"))
            ? nullptr : ParticleSystemTypeClass::Find_Or_Make(text);
    }
    v.bolt_set = v.bolt_color_set[0] || v.bolt_color_set[1] || v.bolt_color_set[2] || v.bolt_disable[0] ||
                 v.bolt_disable[1] || v.bolt_disable[2] || v.bolt_particles_set;
}

void visual_weapon_removed(WeaponTypeClass const *weapon) { weapons.remove(weapon); }

// TechnoClass::Fire, after CreateRadBeam (Antares TechnoClass_FireRadBeam2): Beam.Color, .Duration,
// .Amplitude. Unset, they are the game's own (RadColor / ChronoBeamColor, 15, 40.0).
void weapon_rad_beam(WeaponTypeClass const *weapon, RadBeam *beam)
{
    WeaponVisual const *v = weapon ? weapons.find(weapon) : nullptr;
    if (!beam || !v || !v->beam_set) return;
    if (v->beam_color_set) beam->Set_Color(v->beam_color);
    beam->Set_Period(v->beam_duration);
    beam->Set_Amplitude(v->beam_amplitude);
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s rad beam colour %d,%d,%d period %d amplitude %.1f\n", weapon->Name(),
                beam->Color.Get_Red(), beam->Color.Get_Green(), beam->Color.Get_Blue(), v->beam_duration,
                v->beam_amplitude);
    }
}

// TechnoClass::CreateEBolt (Antares TechnoClass_FireEBolt / WeaponTypeExt::CreateBolt): the bolt
// remembers its weapon's Bolt.* settings until it is deleted.
void ebolt_created(EBolt *bolt, WeaponTypeClass const *weapon)
{
    WeaponVisual const *v = weapon ? weapons.find(weapon) : nullptr;
    if (!bolt) return;
    if (!v || !v->bolt_set) { bolts.remove(bolt); return; }
    bolts.find_or_make(bolt)->weapon = v;
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s electric bolt with custom arcs\n", weapon->Name());
    }
}

// EBolt::Fire's sparks (Antares EBolt_Fire_Particles 0x4C2AFF): true when the weapon's Bolt.ParticleSystem=
// decided them (made here, or none).
bool ebolt_fire_particles(EBolt const *bolt, Coord const &end)
{
    BoltLink const *link = bolt ? bolts.find(bolt) : nullptr;
    if (!link || !link->weapon || !link->weapon->bolt_particles_set) return false;
    ParticleSystemTypeClass const *type = link->weapon->bolt_particles;
    if (type) new ParticleSystemClass(type, end, NULL, bolt->Owner, COORD_NONE, NULL);
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: electric bolt particles %s\n", type ? type->Name() : "none");
    }
    return true;
}

// EBolt::~EBolt (Antares EBolt_DTOR). Called whether or not Ares is on: the table is empty when off.
void ebolt_removed(EBolt const *bolt) { bolts.remove(bolt); }

// EBolt::Draw_Bolt, one segment's three arcs (Antares EBolt_Draw_Colors/Color1/2/3): false when the bolt
// has no Bolt.* settings (the game then draws them). The arcs as FUN_004C1E70 draws them, with each
// set colour as a pixel in the surface's format (Ares Drawing::RGB_To_Int) and the rest from the palette.
bool ebolt_draw_arcs(EBolt const *bolt, Coord const *starts, Coord const *ends, int color, int start_depth, int end_depth)
{
    BoltLink const *link = bolts.find(bolt);
    if (!link || !link->weapon) return false;
    WeaponVisual const &v = *link->weapon;
    static int const order[3] = {1, 2, 0};  // the arcs in the game's drawing order: Color1, Color2, Color3
    for (int arc = 0; arc < 3; ++arc) {
        if (v.bolt_disable[arc]) continue;
        int pixel = v.bolt_color_set[arc] ? DSurface::Build_Hicolor_Pixel(v.bolt_color[arc])
                                          : NormalDrawer->Convert_Pixel(arc == 2 ? 15 : color);
        Coord const &start = starts[order[arc]];
        Coord const &end = ends[order[arc]];
        Point2D p1;
        Point2D p2;
        TacticalMap->Coord_To_Pixel(start, p1);
        TacticalMap->Coord_To_Pixel(end, p2);
        int d1 = start_depth - Tactical::Z_Lepton_To_Pixel(start.Z) - 2;
        int d2 = end_depth - Tactical::Z_Lepton_To_Pixel(end.Z) - 2;
        DSurface::Composite->Draw_Depth_Shaded_Line(DSurface::ViewBounds, p1, p2, pixel, d1, d2);
    }
    return true;
}

// WarheadTypeClass::Read_INI's end (Antares WarheadTypeExt Ripple.Radius / IonCannon.Ripple).
void visual_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *section = warhead.Name();
    bool ripple = has(ini, section, "Ripple.Radius"), ion = has(ini, section, "IonCannon.Ripple");
    if (!ripple && !ion) return;
    WarheadVisual &v = *warheads.find_or_make(&warhead);
    if (ripple) v.ripple = ini.Get_Int(section, "Ripple.Radius", v.ripple);
    if (ion) v.ripple = ini.Get_Int(section, "IonCannon.Ripple", v.ripple);
}

void visual_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

// BulletClass::Detonate (Antares BulletClass_Detonate applyIonCannon): a Ripple.Radius warhead starts
// an Ion Cannon blast without its beam, which draws only the ripple.
void ripple_detonate(WarheadTypeClass const *warhead, Coord const &coord)
{
    WarheadVisual const *v = warhead ? warheads.find(warhead) : nullptr;
    if (!v || v->ripple <= 0) return;
    IonBlastClass *blast = new (ra2port::factory_alloc) IonBlastClass(coord);
    if (!blast) return;
    blast->DisableIonBeam = 1;
    int lifetime = v->ripple + 1;
    ripples.find_or_make(blast)->lifetime = lifetime < 79 ? lifetime : 79;
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s ripple for %d frames at %d,%d\n", warhead->Name(), lifetime < 79 ? lifetime : 79,
                coord.X, coord.Y);
    }
}

// IonBlastClass::AI (Antares IonBlastClass_Update_Duration): the frame the blast ends on (79).
int ion_blast_lifetime(IonBlastClass const *blast)
{
    RippleLink const *r = ripples.find(blast);
    return r ? r->lifetime : 79;
}

// IonBlastClass::~IonBlastClass (Antares IonBlastClass_DTOR). Called whether or not Ares is on.
void ion_blast_removed(IonBlastClass const *blast) { ripples.remove(blast); }
}  // namespace ares
