// SPDX-License-Identifier: BSD-4-Clause
// Ares's laser waves in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/WeaponType/Body.cpp Wave_IsLaser / Wave_IsBigLaser; Hooks.Wave.cpp
// TechnoClass_Fire_OtherWaves 0x6FF5F5), Copyright (c) 2008+, All Ares Contributors.
//   [Weapon] Wave.IsLaser=yes / Wave.IsBigLaser=yes: a weapon that is no other beam fires one of the game's
//   two laser waves (the Tiberian Sun Nod laser). As in shipped Ares 3.0p1, Wave.IsBigLaser picks the
//   engine's smaller wave (type 2) and Wave.IsLaser the larger one (type 1): see the note in Hooks.Wave.cpp.
//   On an IsMagBeam weapon neither does anything (Ares draws the magnetron beam regardless). Mental
//   Omega's only use, [MagneticBeam] Wave.IsBigLaser=yes, is such a weapon: it changes nothing there.
// The wave's tint keys (Wave.Color etc.) are ares_weapons.cpp's; on a laser wave they are not applied
// (Antares WaveClass_Draw2/3 0x760BC2/0x760DE2 not ported: no Mental Omega laser wave).
#include "always.h"
#include "ccini.h"
#include "weapon.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct WaveLaser { bool laser = false; bool big = false; };
ExtMap<WeaponTypeClass, WaveLaser> lasers;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}
}  // namespace

// WeaponTypeClass::Read_INI's end (Antares WeaponTypeExt::LoadFromINIFile).
void wavelaser_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    char const *s = weapon.Name();
    if (!lasers.find(&weapon) && !ini.Is_Present(s, "Wave.IsLaser") && !ini.Is_Present(s, "Wave.IsBigLaser")) return;
    WaveLaser &w = *lasers.find_or_make(&weapon);
    w.laser = ini.Get_Bool(s, "Wave.IsLaser", w.laser);
    w.big = ini.Get_Bool(s, "Wave.IsBigLaser", w.big);
    static int told = 0;
    if (logging() && told < 10 && (w.laser || w.big)) {
        ++told;
        fprintf(stderr, "ares: weapon %s Wave.IsLaser=%d Wave.IsBigLaser=%d%s\n", s, w.laser, w.big,
                weapon.IsMagBeam ? " (a magnetron beam: no effect, as Ares)" : "");
    }
}

void wavelaser_weapon_removed(WeaponTypeClass const *weapon) { lasers.remove(weapon); }

// TechnoClass::Fire_At (Antares TechnoClass_Fire_OtherWaves 0x6FF5F5): the WaveType a non-magnetron weapon
// fires, 0 none. Wave.IsBigLaser: 2, else Wave.IsLaser: 1 (sic, Ares 3.0p1).
int wave_laser_type(WeaponTypeClass const *weapon)
{
    WaveLaser const *w = lasers.find(weapon);
    if (!w || weapon->IsMagBeam || (!w->laser && !w->big)) return 0;
    static int told = 0;
    if (logging() && told < 5) {
        ++told;
        fprintf(stderr, "ares: %s fires a laser wave (type %d)\n", weapon->Name(), w->big ? 2 : 1);
    }
    return w->big ? 2 : 1;
}
}  // namespace ares
