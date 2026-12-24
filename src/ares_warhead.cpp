// SPDX-License-Identifier: BSD-4-Clause
// Ares's warhead keys in the native Yuri's Revenge (ares/README.md), beyond the armour ones
// (ares_armor.cpp): ported from Antares (vendor/antares/src/Ext/WarheadType/Body.cpp CanAffectTarget,
// Ext/Techno/Hooks.Abilities.cpp, Ext/Techno/Hooks.cpp PreventScatter, Ext/Infantry/Hooks.MakeInf.cpp),
// Copyright (c) 2008+, All Ares Contributors.
//   AffectsEnemies=no: enemies are not hurt (as AffectsAllies=no spares allies); AffectsOwner= (default:
//   AffectsAllies): the firer's own; PreventScatter=yes (default [CombatDamage] Warhead.PreventScatter):
//   a hit does not scatter the victim; InfDeathAnim=: the animation a human infantry dies in;
//   BridgeAbsoluteDestroyer= (default: the [CombatDamage] IonCannonWarhead only): a Wall=yes hit always damages
//   a bridge (and retries a failed one, Ext/WarheadType/Hooks.Damage.cpp DamageArea_BridgeAbsoluteDestroyer*).
#include <stdio.h>
#include <stdlib.h>
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "animtype.h"
#include "house.h"
#include "techno.h"
#include "warhead.h"
#include "rules.h"
#include "_rules.h"
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct WarheadMore {
    bool affects_enemies = true;
    int affects_owner = -1;    // -1: AffectsAllies
    int prevent_scatter = -1;  // -1: [CombatDamage] Warhead.PreventScatter
    AnimTypeClass *inf_death_anim = nullptr;
    int bridge_destroyer = -1; // -1: the IonCannonWarhead
};
ExtMap<WarheadTypeClass, WarheadMore> exts;
bool prevent_scatter_default = false;

int read_tristate(CCINIClass &ini, char const *section, char const *key, int value)
{
    char text[8];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return value;
    return ini.Get_Bool(section, key, false) ? 1 : 0;
}
}  // namespace

void warhead_read_more(WarheadTypeClass &warhead, CCINIClass &ini)
{
    char const *section = warhead.Name();
    WarheadMore &ext = *exts.find_or_make(&warhead);
    ext.affects_enemies = ini.Get_Bool(section, "AffectsEnemies", ext.affects_enemies);
    ext.affects_owner = read_tristate(ini, section, "AffectsOwner", ext.affects_owner);
    ext.prevent_scatter = read_tristate(ini, section, "PreventScatter", ext.prevent_scatter);
    char text[64];
    if (ini.Get_String(section, "InfDeathAnim", "", text, sizeof text) && text[0])
        ext.inf_death_anim = AnimTypeClass::Find_Or_Make(text);
    ext.bridge_destroyer = read_tristate(ini, section, "BridgeAbsoluteDestroyer", ext.bridge_destroyer);
}

// Explosion_Damage's bridge damage: whether the hit destroys bridges regardless of [General] BridgeStrength.
bool warhead_bridge_absolute(WarheadTypeClass const *warhead)
{
    WarheadMore *ext = warhead ? exts.find(warhead) : nullptr;
    bool absolute = ext && ext->bridge_destroyer >= 0 ? ext->bridge_destroyer != 0 : warhead == Rule->IonCannonWarhead;
    static int logged = 0;
    if (absolute && warhead != Rule->IonCannonWarhead && logged < 4 && getenv("RA2_NATIVE_ARES_LOG")) {
        ++logged;
        fprintf(stderr, "ares: %s BridgeAbsoluteDestroyer\n", warhead->Name());
    }
    return absolute;
}

void warhead_more_removed(WarheadTypeClass const *warhead) { exts.remove(warhead); }

void warhead_read_rules(CCINIClass &ini)
{
    prevent_scatter_default = ini.Get_Bool("CombatDamage", "Warhead.PreventScatter", false);
    weapons_read_rules(ini);
}

// TechnoClass::Take_Damage's AffectsAllies test, as Antares WarheadTypeExt::CanAffectTarget replaces it. The attacking
// house is used only when it is one of the game's houses: gamemd.exe never reads it on some damage paths (a particle
// system's gas hands its OwnerHouse on, which a loaded save left stale until partsys.cpp's fixup), so a pointer that is
// not a house reads as no attacker, as the original test does without a source.
static bool is_house(HouseClass const *house)
{
    for (int i = 0; i < Houses.Count(); ++i)
        if (Houses[i] == house) return true;
    return false;
}

bool warhead_can_affect(WarheadTypeClass const *warhead, TechnoClass const *target, HouseClass *source)
{
    if (!warhead || !target || !source || !is_house(source)) return true;
    WarheadMore *ext = exts.find(warhead);
    if (source == target->House) return ext && ext->affects_owner >= 0 ? ext->affects_owner != 0 : warhead->AffectsAllies;
    if (target->House && source->Is_Ally(target->House)) return warhead->AffectsAllies;
    return !ext || ext->affects_enemies;
}

bool warhead_prevents_scatter(WarheadTypeClass const *warhead)
{
    WarheadMore *ext = warhead ? exts.find(warhead) : nullptr;
    return ext && ext->prevent_scatter >= 0 ? ext->prevent_scatter != 0 : prevent_scatter_default;
}

AnimTypeClass const *warhead_inf_death_anim(WarheadTypeClass const *warhead)
{
    WarheadMore *ext = warhead ? exts.find(warhead) : nullptr;
    return ext ? ext->inf_death_anim : nullptr;
}
}  // namespace ares
