// SPDX-License-Identifier: BSD-4-Clause
// Ares's shots passing through a garrisoned building to its occupants in the native Yuri's Revenge
// (ares/README.md): ported from Antares (vendor/antares/src/Ext/Bullet/Body.cpp DamageOccupants, called
// from Ext/WarheadType/Hooks.cpp BulletClass_Detonate 0x46920B), Copyright (c) 2008+, All Ares Contributors.
//   [BuildingType] UC.PassThrough= the chance a shot at the building hits one of its occupants instead
//   (0 or unset: never), UC.DamageMultiplier= that occupant's share of the damage (1.0). Mental Omega: 1%
//   and 2% on its 176 garrisonable buildings.
//   [Projectile] SubjectToTrenches=no: its shots always pass through (ares_bullet.cpp reads it).
//   UC.FatalRate= the chance (0.0) that the occupant hit dies outright instead.
// The shot has to have reached its target (within 64 leptons of its edge, flat), as in Ares; the building then takes none of
// it. A raided building whose last occupant died goes back to its owner (ares_urban.cpp urban_eval_raid).
#include "always.h"
#include "building.h"
#include "bullet.h"
#include "ccini.h"
#include "globals.h"
#include "infantry.h"
#include "scenario.h"
#include "techtype.h"
#include "ext_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Garrison { double pass = 0.0, multiplier = 1.0, fatal = 0.0; };
ExtMap<TechnoTypeClass, Garrison> types;
int logged = 0;

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[32];
    return ini.Get_String(section, key, "", text, sizeof text) && text[0];
}
}  // namespace

void occupants_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char const *section = type.Name();
    bool pass = has(ini, section, "UC.PassThrough"), mult = has(ini, section, "UC.DamageMultiplier");
    bool fatal = has(ini, section, "UC.FatalRate");
    if (!pass && !mult && !fatal) return;
    Garrison &g = *types.find_or_make(&type);
    if (pass) g.pass = ini.Get_Float(section, "UC.PassThrough", g.pass);       // takes "1%" as 0.01
    if (mult) g.multiplier = ini.Get_Float(section, "UC.DamageMultiplier", g.multiplier);
    if (fatal) g.fatal = ini.Get_Float(section, "UC.FatalRate", g.fatal);
}

void occupants_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// BulletClass::Detonate: true when the shot hit one of the target building's occupants instead (the
// building then takes nothing).
bool occupants_detonate(BulletClass *bullet, TechnoClass *payback)
{
    if (!bullet || !bullet->TarCom || bullet->TarCom->Fetch_RTTI() != RTTI_BUILDING) return false;
    BuildingClass *building = (BuildingClass *)bullet->TarCom;
    int count = building->Occupants.Count();
    if (bullet->Planar_Distance(building) >= 64) return false;   // Ares's DistanceFrom, 0x5F6440
    if (count <= 0) return false;
    Garrison const *g = types.find(building->Class);
    if (!g || g->pass == 0.0) return false;
    if (bullet_subject_to_trenches(bullet->Class) && Scen->RandomNumber(0, 9999) >= (int)(g->pass * 10000.0)) return false;
    int which = Scen->RandomNumber(0, count - 1);
    InfantryClass *occupant = building->Occupants[which];
    if (!occupant) return false;
    int damage = 0;
    bool died;
    if (g->fatal > 0.0 && Scen->RandomNumber(0, 9999) < (int)(g->fatal * 10000.0)) {
        // fatal hit (Ares: Destroyed(owner), UnInit, then out of the list)
        if (payback) occupant->RegisterDestruction(payback);
        building->Occupants.Delete(occupant);
        occupant->Delete_Me();
        building->UpdateThreatInCell(building->Get_Cell_Ptr());
        died = true;
        damage = -1;
    } else {
        damage = (int)ceil(bullet->Strength * g->multiplier);
        HouseClass *house = payback ? payback->House : NULL;
        occupant->Take_Damage(damage, 0, bullet->Warhead, payback, false, true, house);
        died = !occupant->IsActive || occupant->Strength <= 0;
    }
    if (died && damage >= 0) {
        // Ares takes the dead out in its InfantryClass::Remove hook; the game itself leaves them listed.
        building->Occupants.Delete(occupant);
    }
    if (building->FiringOccupantIndex >= building->Occupants.Count()) building->FiringOccupantIndex = 0;
    if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20) {
        if (damage < 0) fprintf(stderr, "ares: shot at %s passed through to occupant %d of %d: fatal hit\n", building->Class->Name(), which + 1, count);
        else fprintf(stderr, "ares: shot at %s passed through to occupant %d of %d: %d damage%s\n",
            building->Class->Name(), which + 1, count, damage, died ? ", killed" : "");
    }
    urban_eval_raid(building);
    return true;
}
}  // namespace ares
