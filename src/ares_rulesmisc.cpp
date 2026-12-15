// SPDX-License-Identifier: BSD-4-Clause
// Ares's smaller rules keys in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Rules/Body.cpp; Ext/Techno/Hooks.cpp TechnoClass_CanAutoTargetObject_CivilianEnemy
// 0x6F826E), Copyright (c) 2008+, All Ares Contributors.
//   [CombatDamage] AutoRepel= (AI houses) / PlayerAutoRepel= (human houses): a techno auto-targets a
//   civilian or other passive object as an enemy while that object attacks something allied to its house.
//   [GlobalControls] DebugKeysEnabled= (yes): whether Ares's development commands work (ares_commands).
//   [General] CanMakeStuffUp= is read and has no effect (Ares uses it only to quieten its INI checks).
#include "always.h"
#include "ccini.h"
#include "house.h"
#include "techno.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
bool repel_ai = false, repel_player = false;
bool debug_keys = true;
}  // namespace

void rulesmisc_read_rules(CCINIClass &ini)
{
    repel_ai = ini.Get_Bool("CombatDamage", "AutoRepel", repel_ai);
    repel_player = ini.Get_Bool("CombatDamage", "PlayerAutoRepel", repel_player);
    debug_keys = ini.Get_Bool("GlobalControls", "DebugKeysEnabled", debug_keys);
}

bool debug_keys_enabled() { return debug_keys; }

// TechnoClass::Can_Auto_Target (Antares 0x6F826E): the target attacks something allied to the techno's house.
bool auto_repel(TechnoClass const *techno, TechnoClass const *target)
{
    if (!techno || !target || !techno->House || !target->TarCom) return false;
    AbstractClass const *aim = target->TarCom;
    if (!aim->Is_Techno()) return false;
    HouseClass const *owner = techno->House;
    if (!owner->Is_Ally(((TechnoClass const *)aim)->House)) return false;
    return owner->Is_Human_Player() ? repel_player : repel_ai;
}
}  // namespace ares
