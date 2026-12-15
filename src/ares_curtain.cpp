// SPDX-License-Identifier: BSD-4-Clause
// Ares's Iron Curtain and Force Shield strengths in the native Yuri's Revenge (ares/README.md): ported
// from Antares (vendor/antares/src/Ext/Techno/Hooks.cpp TechnoClass_IronCurtain 0x70E2B0;
// Ext/WarheadType/Body.cpp applyIronCurtain), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] IronCurtain.Modifier=, ForceShield.Modifier=: multiply how long the Iron Curtain or a
//   Force Shield lasts on the type (0: not at all). Mental Omega sets 0 on 116 and 74 types.
//   [Warhead] IronCurtain.Duration= frames a hit puts the Iron Curtain on what is in its CellSpread
//   (negative: shortens it), IronCurtain.Cap= (as EMP.Cap: -1 no stacking, 0 no cap). The warhead must
//   be able to affect the techno and do more than nothing to its armour; a new curtain takes the
//   weapon's damage first.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "weapon.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct TypeCurtain { double iron = 1.0, force = 1.0; };
struct WarheadCurtain { int duration = 0; int cap = -1; };
ExtMap<TechnoTypeClass, TypeCurtain> types;
ExtMap<WarheadTypeClass, WarheadCurtain> warheads;
int logged = 0;

int capped(int current, int duration, int cap)
{
    int proposed = current + duration;
    if (duration > 0) {
        if (cap < 0) return duration > current ? duration : current;
        if (cap > 0) { int c = proposed < cap ? proposed : cap; return c > current ? c : current; }
        return proposed;
    }
    return cap < 0 ? proposed : (proposed < cap ? proposed : cap);
}

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[32];
    return ini.Get_String(section, key, "", text, sizeof text) && text[0];
}
}  // namespace

void curtain_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    bool iron = has(ini, section, "IronCurtain.Modifier"), force = has(ini, section, "ForceShield.Modifier");
    if (!iron && !force) return;
    TypeCurtain &c = *types.find_or_make(&type);
    if (iron) c.iron = ini.Get_Float(section, "IronCurtain.Modifier", c.iron);
    if (force) c.force = ini.Get_Float(section, "ForceShield.Modifier", c.force);
}

void curtain_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

void curtain_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *section = warhead.Name();
    bool duration = has(ini, section, "IronCurtain.Duration"), cap = has(ini, section, "IronCurtain.Cap");
    if (!duration && !cap) return;
    WarheadCurtain &c = *warheads.find_or_make(&warhead);
    if (duration) c.duration = ini.Get_Int(section, "IronCurtain.Duration", c.duration);
    if (cap) c.cap = ini.Get_Int(section, "IronCurtain.Cap", c.cap);
}

void curtain_warhead_removed(WarheadTypeClass const *warhead) { warheads.remove(warhead); }

// TechnoClass::IronCurtain: the duration for the techno's type (Iron Curtain or Force Shield).
int curtain_duration(TechnoClass const *techno, int duration, bool force_shield)
{
    TechnoTypeClass const *type = techno ? techno->Techno_Type_Class() : NULL;
    TypeCurtain const *c = type ? types.find(type) : NULL;
    int now = c ? (int)(duration * (force_shield ? c->force : c->iron)) : duration;
    static int told = 0;
    if (getenv("RA2_NATIVE_ARES_LOG") && told < 20) {
        ++told;
        fprintf(stderr, "ares: %s on %s: %d frames (asked %d)\n", force_shield ? "Force Shield" : "Iron Curtain", type ? type->Name() : "?", now, duration);
    }
    return now;
}

// BulletClass::Detonate: the warhead's Iron Curtain on what its hit reaches.
void curtain_detonate(WarheadTypeClass const *warhead, Coord const &coord, HouseClass *house, int damage)
{
    if (!warhead) return;
    WarheadCurtain const *wc = warheads.find(warhead);
    if (!wc || !wc->duration) return;
    int reach = (int)(warhead->SpreadFactor * 256.0f);
    if (reach < 128) reach = 128;
    int hit = 0;
    for (int i = Technos.Count() - 1; i >= 0; --i) {
        TechnoClass *techno = Technos[i];
        if (!techno || techno->IsInLimbo || !techno->IsActive || techno->Strength <= 0) continue;
        TechnoTypeClass const *type = techno->Techno_Type_Class();
        if (!type) continue;
        if (techno->Center_Coord().Distance_To(coord) > reach) continue;
        if (house && !warhead_can_affect(warhead, techno, house)) continue;
        int duration = wc->duration;
        if (duration > 0) duration = curtain_duration(techno, duration, false);
        double v = ARES_MODIFIER(warhead, type->Armor);
        if (v < 0.001 && v > -0.001) continue;
        int old = techno->IronCurtainTimer.Value();
        if (old < 0) old = 0;
        int now = capped(old, duration, wc->cap);
        if (old <= 0) {
            if (now > 0) {
                if (damage) {
                    int d = damage;
                    techno->Take_Damage(d, 0, warhead, NULL, true);
                }
                if (techno->IsActive && techno->Strength > 0) {
                    techno->IronCurtain(now, house, false);
                    techno->IronCurtainTimer = now;   // the type's modifier is in now already
                    ++hit;
                }
            }
        } else if (now > 0) {
            techno->IronCurtainTimer = now;
            techno->IronTintStage = 4;
            ++hit;
        } else {
            techno->IronCurtainTimer = 0;
        }
    }
    if (hit && getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20)
        fprintf(stderr, "ares: IronCurtain %s on %d for %d frames\n", warhead->Name(), hit, wc->duration);
}
}  // namespace ares
