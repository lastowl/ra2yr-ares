// SPDX-License-Identifier: BSD-4-Clause
// Ares's Hunter Seeker in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/SWTypes/HunterSeeker.cpp SW_HunterSeeker; Ext/Techno/Body.cpp
// AcquireHunterSeekerTarget; Ext/Techno/Hooks.HunterSeeker.cpp
// FlyLocomotionClass_ILocomotion_AcquireHunterSeekerTarget 0x4CFE80; Ext/TechnoType/Body.cpp
// HunterSeeker.Ignore), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] HunterSeeker.Ignore=yes: a hunter seeker never picks the type as its target (Mental Omega:
//   20 types).
//   [SuperWeaponType] Type=HunterSeeker (Yuri's Revenge has no such type: an Ares one): each of the owner's
//   HunterSeeker.Buildings= (up to SW.MaxCount=, default 1, negative: all) sends out a HunterSeeker.Type=
//   vehicle from the nearest free cell, which picks its own target; HunterSeeker.RandomOnly=yes: a human
//   player's seeker does not prefer non-civilian targets in skirmish. SW.AffectsHouse= (default enemies)
//   says whose technos it may pick. The superweapon takes no target (Ares hardcodes Action=None), whatever
//   Action= says. Mental Omega: [HunterSeekerSpecial], and Nanocharge, Gear Change and Crate Drop, which
//   use it to put a spawner unit next to a building.
// Not ported: the side's HunterSeeker= and [General] HunterSeekerBuildings= fallbacks (every Mental Omega
// one names its own), SW.AffectsTarget/SW.RequiresTarget filters (Ares IsTechnoAffected). Which superweapon a
// seeker came from is kept in a saved game (hunter_save/hunter_load, ares_save.cpp).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "scenario.h"
#include "session.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum { TYPE_NAME_MAX = 32, BUILDINGS_MAX = 16 };
enum { AFFECTS_OWNER = 1, AFFECTS_ALLIES = 2, AFFECTS_ENEMIES = 4 };
struct TypeHunter { bool ignore = false; };
struct SuperHunter {
    char type[TYPE_NAME_MAX];   // HunterSeeker.Type (looked up at the launch)
    bool random_only = false;
    char buildings[BUILDINGS_MAX][TYPE_NAME_MAX];
    int building_count = 0;
    int max_count = 1;
    int affects = AFFECTS_ENEMIES;
    SuperHunter() { type[0] = 0; }
};
// A seeker a superweapon sent out (Antares TechnoExt SuperWeapon).
struct Seeker {
    SuperWeaponTypeClass const *super;
    HouseClass *house;
};
ExtMap<TechnoTypeClass, TypeHunter> types;
ExtMap<SuperWeaponTypeClass, SuperHunter> supers;
ExtMap<TechnoClass, Seeker> seekers;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

int affects_from(char const *text, int fallback)
{
    static struct { char const *name; int bits; } const names[] = {
        {"none", 0}, {"owner", AFFECTS_OWNER}, {"allies", AFFECTS_ALLIES}, {"enemies", AFFECTS_ENEMIES},
        {"team", AFFECTS_OWNER | AFFECTS_ALLIES}, {"others", AFFECTS_ALLIES | AFFECTS_ENEMIES},
        {"all", AFFECTS_OWNER | AFFECTS_ALLIES | AFFECTS_ENEMIES},
    };
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
        if (!strcmpi(text, names[i].name)) return names[i].bits;
    return fallback;
}

// Antares SWTypeExt::IsHouseAffected.
bool house_affected(int affects, HouseClass const *firer, HouseClass const *house)
{
    if (!house) return false;
    if (firer == house) return (affects & AFFECTS_OWNER) != 0;
    if (firer->Is_Ally(house)) return (affects & AFFECTS_ALLIES) != 0;
    return (affects & AFFECTS_ENEMIES) != 0;
}

bool launch_site(SuperHunter const &h, BuildingClass const *b)
{
    char const *name = b->Class->Name();
    for (int i = 0; i < h.building_count; ++i)
        if (!strcmpi(h.buildings[i], name)) return true;
    return false;
}
}  // namespace

void hunter_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char text[32];
    if (!ini.Get_String(type.Name(), "HunterSeeker.Ignore", "", text, sizeof text) || !text[0]) return;
    TypeHunter &t = *types.find_or_make(&type);
    t.ignore = ini.Get_Bool(type.Name(), "HunterSeeker.Ignore", t.ignore);
}

void hunter_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// SuperWeaponTypeClass::Read_INI's end (Antares SW_HunterSeeker::Initialize and LoadFromINI), after the other
// Ares keys: only for Type=HunterSeeker.
void hunter_read_super(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[512];
    SuperHunter *found = supers.find(&type);
    bool is = ini.Get_String(section, "Type", "", text, sizeof text) && text[0]
              ? !strcmpi(text, "HunterSeeker") && type.Type == SUPER_NONE : found != NULL;
    if (!is) { supers.remove(&type); return; }
    SuperHunter &h = *supers.find_or_make(&type);
    if (ini.Get_String(section, "HunterSeeker.Type", "", text, sizeof text) && text[0]) {
        strncpy(h.type, text, TYPE_NAME_MAX - 1);
        h.type[TYPE_NAME_MAX - 1] = 0;
    }
    h.random_only = ini.Get_Bool(section, "HunterSeeker.RandomOnly", h.random_only);
    if (ini.Get_String(section, "HunterSeeker.Buildings", "", text, sizeof text) && text[0]) {
        h.building_count = 0;
        for (char *name = strtok(text, ", \t"); name && h.building_count < BUILDINGS_MAX; name = strtok(NULL, ", \t")) {
            strncpy(h.buildings[h.building_count], name, TYPE_NAME_MAX - 1);
            h.buildings[h.building_count++][TYPE_NAME_MAX - 1] = 0;
        }
    }
    h.max_count = ini.Get_Int(section, "SW.MaxCount", h.max_count);
    if (ini.Get_String(section, "SW.AffectsHouse", "", text, sizeof text) && text[0]) h.affects = affects_from(text, h.affects);
    type.Action = ACTION_NONE;   // hardcoded in Ares: it takes no target
}

void hunter_super_removed(AbstractTypeClass const *type) { supers.remove((SuperWeaponTypeClass const *)type); }

// The superweapon's effect (Antares SW_HunterSeeker::Activate): false when the type is not a Hunter Seeker.
bool hunter_launch(SuperWeaponTypeClass const *type, HouseClass *house)
{
    SuperHunter const *h = supers.find(type);
    if (!h || !house) return false;
    int i = h->type[0] ? UnitTypeClass::From_Name(h->type) : -1;
    UnitTypeClass const *utype = i >= 0 && i < UnitTypes.Count() ? UnitTypes[i] : NULL;
    if (!utype) {
        if (logging()) fprintf(stderr, "ares: HunterSeeker [%s]: no vehicle type %s\n", type->Name(), h->type);
        return true;
    }
    int launched = 0, sites = 0;
    for (int b = 0; b < Buildings.Count(); ++b) {
        if (h->max_count >= 0 && sites >= h->max_count) break;
        BuildingClass *building = Buildings[b];
        if (!building || building->House != house || building->IsInLimbo || !building->IsActive || building->Strength <= 0) continue;
        if (!launch_site(*h, building)) continue;
        ++sites;
        // Antares GetLaunchCell: the nearest cell infantry could stand on, inside the map.
        Cell at = building->Center_Coord().As_Cell();
        Cell cell = Map.Nearby_Location(at, SPEED_FOOT, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, false, true, Cell(0, 0), false, false);
        if (cell == CELL_NONE || !Map.In_Local_Radar(cell, true)) continue;
        ObjectClass *object = utype->Create_One_Of(house);
        if (!object) continue;
        TechnoClass *seeker = (TechnoClass *)object;
        Seeker &s = *seekers.find_or_make(seeker);
        s.super = type;
        s.house = house;
        if (object->Unlimbo(Map[cell].Center_Coord(), DIR_E)) {
            FootClass *foot = (FootClass *)object;
            foot->Locomotion->Acquire_Hunter_Seeker_Target();
            foot->QueueMission(MISSION_ATTACK, false);
            foot->Commence();
            ++launched;
        } else {
            delete object;   // ~TechnoClass drops its seeker entry
        }
    }
    if (logging())
        fprintf(stderr, "ares: HunterSeeker [%s] %s: %d sent from %d building(s)\n", type->Name(), utype->Name(), launched, sites);
    return true;
}

// ~TechnoClass.
void hunter_techno_removed(TechnoClass const *techno) { seekers.remove(techno); }

// A loaded game: its technos are new (hunter_load puts back the seekers its save has).
void hunter_after_load() { seekers.clear(); }

int hunter_save(SaveOut &out)
{
    int entries = 0;
    seekers.each([&](TechnoClass const *, Seeker *) { ++entries; });
    out.i32(entries);
    seekers.each([&](TechnoClass const *techno, Seeker *s) {
        out.techno(techno);
        out.type(ST_SUPER, s->super);
        out.house(s->house);
    });
    return entries;
}

int hunter_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        TechnoClass *techno = in.techno();
        SuperWeaponTypeClass const *super = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
        HouseClass *house = in.house();
        if (!techno || !in.ok) continue;
        Seeker &s = *seekers.find_or_make(techno);
        s.super = super;
        s.house = house ? house : techno->House;
        ++restored;
    }
    return restored;
}

// FlyLocomotionClass::Acquire_Hunter_Seeker_Target (Antares TechnoExt::AcquireHunterSeekerTarget): a random
// target among the technos the seeker may pick, those of the players preferred for a human's seeker in skirmish.
void hunter_acquire(TechnoClass *seeker)
{
    if (!seeker || seeker->TarCom) return;
    Seeker const *s = seekers.find(seeker);
    SuperHunter const *h = s ? supers.find(s->super) : NULL;
    HouseClass *owner = s ? s->house : seeker->House;
    if (!owner) return;
    bool can_prefer = h ? !h->random_only : true;
    bool human = owner->Is_Human_Player();
    bool skirmish = Session.Type != GAME_NORMAL;
    // The computer in skirmish only goes for its favourite enemy.
    HouseClass *favourite = owner->Enemy != HOUSE_NONE ? Houses[owner->Enemy] : NULL;
    bool favourite_only = skirmish && favourite && !human;

    DynamicVectorClass<TechnoClass *> preferred, random;
    for (int i = Technos.Count() - 1; i >= 0; --i) {
        TechnoClass *techno = Technos[i];
        if (!techno) continue;
        if (favourite_only) {
            if (techno->House != favourite) continue;
        } else if (!h) {
            if (owner->Is_Ally(techno->House)) continue;
        } else if (!house_affected(h->affects, owner, techno->House)) {
            continue;
        }
        if (techno->Strength <= 0 || techno->IsInLimbo || !techno->IsActive) continue;
        TechnoTypeClass const *type = techno->Techno_Type_Class();
        if (!type || type->IsInvisible || !type->IsLegalTarget) continue;
        TypeHunter const *t = types.find(type);
        if (t && t->ignore) continue;
        if (Scen->Special.IsHarvesterImmune && techno->Fetch_RTTI() == RTTI_UNIT && ((UnitClass *)techno)->Class->Harvester) continue;
        bool prefer = skirmish && human && techno->House && !techno->House->Class->IsMultiplayPassive && can_prefer;
        if (prefer) preferred.Add(techno);
        else random.Add(techno);
    }
    DynamicVectorClass<TechnoClass *> &targets = preferred.Count() > 0 ? preferred : random;
    if (targets.Count() > 0) {
        TechnoClass *target = targets[Scen->RandomNumber(0, targets.Count() - 1)];
        seeker->Assign_Target(target);
        static int told = 0;
        if (logging() && told < 20) {
            ++told;
            fprintf(stderr, "ares: HunterSeeker %s targets %s (%d preferred, %d other)\n", seeker->Techno_Type_Class()->Name(),
                target->Techno_Type_Class()->Name(), preferred.Count(), random.Count());
        }
    }
}
}  // namespace ares
