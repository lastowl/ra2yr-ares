// SPDX-License-Identifier: BSD-4-Clause
// Ares's [WeaponTypes] list in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Rules/Body.cpp RulesExt::ExtData::LoadBeforeTypeData), Copyright (c) 2008+,
// All Ares Contributors.
// The game reads weapons before projectiles (RulesClass::Objects), so a weapon a projectile first names
// (AirburstWeapon=, ShrapnelWeapon=) is made too late to be read: no projectile, no warhead (Ares's
// "WEEDGUY hack" note). Ares makes each weapon [WeaponTypes] lists first. Mental Omega lists them all.
#include "always.h"
#include "ccini.h"
#include "weapon.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
// RulesClass::Objects's start.
void weapon_types_read_list(CCINIClass &ini)
{
    char const *section = "WeaponTypes";
    int count = ini.Entry_Count(section);
    char name[128];
    for (int i = 0; i < count; ++i) {
        char const *entry = ini.Get_Entry(section, i);
        if (entry && ini.Get_String(section, entry, "", name, sizeof name) && name[0]) WeaponTypeClass::Find_Or_Make(name);
    }
    if (count && getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: [WeaponTypes] %d weapons made\n", count);
}
}  // namespace ares
