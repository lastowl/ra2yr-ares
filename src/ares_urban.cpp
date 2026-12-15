// SPDX-License-Identifier: BSD-4-Clause
// Ares's urban combat additions in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Building/Hooks.Trenches.cpp, Ext/Building/Body.cpp PlaceRubble/KickOutOfRubble/
// evalRaidStatus, Ext/BuildingType/Body.cpp CanBeOccupiedBy and the keys below, Ext/Infantry/Hooks.cpp
// EngineerOverFriendlyBuilding/EngineerRepairsFriendly/InfantryClass_Remove), Copyright (c) 2008+, All Ares
// Contributors.
//   [BuildingType] CanBeOccupiedBy= (infantry types): only these may garrison it; a list makes the building
//     garrisonable (CanBeOccupied=yes) (0x457D58).
//   Bunker.Raidable= (no): an empty garrisonable building of another player may be entered by an enemy
//     occupier; the first one in takes the building over until the last occupant leaves or dies, when it goes
//     back to its owner (unless that owner is defeated), and it cannot be sold meanwhile (0x52297F, 0x4581CD,
//     0x4586CA, 0x458729, 0x4494D2). In a campaign two houses the player drives do not raid each other.
//   Rubble.Destroyed= (building type, same foundation): the building turns into it when destroyed, before its
//     survivors come out; the units on its cells are moved off (0x441F12, 0x441F2C). Rubble.Destroyed.Owner=
//     (default: the building's owner; civilian, special, neutral, random), .Strength= (0: full; -1..-100: that
//     percentage of its Strength=; more: that much), .Anim= (played on the spot), .Remove=yes (nothing is put
//     there).
//   Rubble.Intact= (set on the rubble): an engineer of an ally that enters the rubble rebuilds it into that type;
//     the engineer comes back out (0x519FAF); the engineer's cursor over allied rubble is the repair cursor
//     (0x51E635). Rubble.Intact.Owner= (.Strength= default -1: 1%), .Anim=, .Remove= as above.
//   IsTrench= (a name): a selected occupied segment shows the enter cursor over a neighbouring segment of the same
//     kind with room; the click moves its occupants over (as many as fit) through Ares's own network event,
//     TrenchRedirectClick (0x60, the clicked cell and the source building), so every machine moves them.
// UC.FatalRate= is ares_occupants.cpp's. The raided buildings' owners are kept in a saved game (urban_save).
#include "always.h"
#include <math.h>
#include "ccini.h"
#include "globals.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "map.h"
#include "scenario.h"
#include "session.h"
#include "side.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum { RUBBLE_DESTROYED, RUBBLE_INTACT };
enum { OWNER_DEFAULT, OWNER_CIVILIAN, OWNER_SPECIAL, OWNER_NEUTRAL, OWNER_RANDOM };

struct Rubble {
    BuildingTypeClass *type = nullptr;
    AnimTypeClass *anim = nullptr;
    int owner = OWNER_DEFAULT;
    int strength = 0;
    bool remove = false;
};

struct UrbanType {
    InfantryTypeClass const *occupiers[32];
    int occupier_count = 0;
    bool raidable = false;
    int trench = -1;
    Rubble rubble[2];
    UrbanType() { rubble[RUBBLE_INTACT].strength = -1; }
};
ExtMap<TechnoTypeClass, UrbanType> types;

// BuildingExt OwnerBeforeRaid
ExtMap<BuildingClass, HouseClass *> raids;

char trench_kinds[16][32];
int trench_count = 0;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

UrbanType const *urban_of(BuildingTypeClass const *type) { return type ? types.find(type) : nullptr; }

HouseClass *house_named(char const *id)
{
    for (int i = 0; i < Houses.Count(); ++i) {
        HouseClass *house = Houses[i];
        if (house && house->Class && !strcasecmp(((AbstractTypeClass const *)house->Class)->Name(), id)) return house;
    }
    return nullptr;
}

// HouseExt::GetHouseKind (random allowed), for Rubble.*.Owner.
HouseClass *house_kind(int kind, HouseClass *fallback)
{
    HouseClass *house = nullptr;
    switch (kind) {
    case OWNER_CIVILIAN:
        for (int i = 0; i < Houses.Count() && !house; ++i) {
            HouseClass *h = Houses[i];
            int side = h && h->Class ? h->Class->Side : -1;
            if (side >= 0 && side < Sides.Count() && !strcasecmp(Sides[side]->Name(), "Civilian")) house = h;
        }
        break;
    case OWNER_SPECIAL: house = house_named("Special"); break;
    case OWNER_NEUTRAL: house = house_named("Neutral"); break;
    case OWNER_RANDOM: if (Houses.Count() > 0) house = Houses[Scen->RandomNumber(0, Houses.Count() - 1)]; break;
    default: break;
    }
    return house ? house : fallback;
}

void read_rubble(CCINIClass &ini, char const *section, char const *base, Rubble &r)
{
    char key[48], text[64];
    if (ini.Get_String(section, base, "", text, sizeof text) && text[0] && strcasecmp(text, "none"))
        r.type = BuildingTypeClass::Find_Or_Make(text);
    snprintf(key, sizeof key, "%s.Anim", base);
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0] && strcasecmp(text, "none"))
        r.anim = AnimTypeClass::Find_Or_Make(text);
    snprintf(key, sizeof key, "%s.Owner", base);
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0]) {
        if (!strcasecmp(text, "civilian")) r.owner = OWNER_CIVILIAN;
        else if (!strcasecmp(text, "special")) r.owner = OWNER_SPECIAL;
        else if (!strcasecmp(text, "neutral")) r.owner = OWNER_NEUTRAL;
        else if (!strcasecmp(text, "random")) r.owner = OWNER_RANDOM;
        else r.owner = OWNER_DEFAULT;   // default, invoker, killer, victim: the building's owner
    }
    snprintf(key, sizeof key, "%s.Strength", base);
    r.strength = ini.Get_Int(section, key, r.strength);
    snprintf(key, sizeof key, "%s.Remove", base);
    r.remove = ini.Get_Bool(section, key, r.remove);
}

bool has_any(CCINIClass &ini, char const *s)
{
    static char const *const keys[] = {"CanBeOccupiedBy", "Bunker.Raidable", "IsTrench", "Rubble.Destroyed",
        "Rubble.Intact", "Rubble.Destroyed.Remove", "Rubble.Intact.Remove"};
    char text[8];
    for (char const *key : keys) if (ini.Get_String(s, key, "", text, sizeof text) && text[0]) return true;
    return false;
}

// BuildingExt::ExtData::PlaceRubble: the building leaves the map and the rubble (or nothing) takes its place.
BuildingClass *place_rubble(BuildingClass *building, Rubble const &r)
{
    building->Limbo();
    for (int i = 0; i < BANIM_COUNT; ++i) building->End_Anim((BAnimType)i);
    BuildingClass *made = nullptr;
    if (!r.remove && r.type) {
        HouseClass *owner = house_kind(r.owner, building->House);
        made = (BuildingClass *)r.type->Create_One_Of(owner);
        if (made) {
            int full = r.type->MaxStrength;
            if (r.strength <= -1 && r.strength >= -100) {
                int s = (-r.strength * full) / 100;
                made->Strength = s > 1 ? s : 1;
            } else if (r.strength > 0) {
                made->Strength = r.strength < full ? r.strength : full;
            }
            ++ScenarioInit;
            bool put = made->Unlimbo(building->PositionCoord, building->PrimaryFacing.Current().As_Dir256());
            --ScenarioInit;
            if (!put) {
                made->Delete_Me();
                made = nullptr;
            }
        }
    }
    if (r.anim) new AnimClass(r.anim, building->Center_Coord());
    return made;
}

// BuildingExt::ExtData::KickOutOfRubble: the feet on the foundation's cells leave through the new building
// (else they are gone).
void kick_out(BuildingClass *building, BuildingClass *rubble)
{
    FootClass *feet[64];
    bool selected[64];
    int count = 0;
    Cell origin = building->PositionCoord.As_Cell();
    for (Cell const *offset = building->Class->Occupy_List(); offset && *offset != REFRESH_EOL; ++offset) {
        CellClass &cell = Map[origin + *offset];
        for (ObjectClass *object = cell.Cell_Occupier(); object && count < 64;) {
            ObjectClass *next = object->Next;
            RTTIType rtti = object->Fetch_RTTI();
            if (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY) {
                FootClass *foot = (FootClass *)object;
                bool was = foot->IsSelected;
                if (foot->Limbo()) {
                    feet[count] = foot;
                    selected[count++] = was;
                }
            }
            object = next;
        }
    }
    int out = 0;
    for (int i = 0; i < count; ++i) {
        BuildingClass *via = rubble ? rubble : building;
        if (via->Exit_Object(feet[i], origin) == 2) {
            ++out;
            if (selected[i]) feet[i]->Select();
        } else {
            feet[i]->Delete_Me();
        }
    }
    if (count && logging()) fprintf(stderr, "ares: %d of %d units kicked out of the rubble of %s\n", out, count, building->Class->Name());
}
}  // namespace

void urban_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char const *s = type.Name();
    if (!has_any(ini, s) && !types.find(&type)) return;
    UrbanType &e = *types.find_or_make(&type);
    char text[512];
    if (ini.Get_String(s, "CanBeOccupiedBy", "", text, sizeof text) && text[0]) {
        e.occupier_count = 0;
        for (char *tok = strtok(text, ", \t"); tok && e.occupier_count < 32; tok = strtok(nullptr, ", \t")) {
            int i = InfantryTypeClass::From_Name(tok);
            if (i >= 0 && i < InfantryTypes.Count()) e.occupiers[e.occupier_count++] = InfantryTypes[i];
        }
        // having a specific occupier list implies that this building is supposed to be occupiable
        if (e.occupier_count) const_cast<BuildingTypeClass &>((BuildingTypeClass const &)type).CanBeOccupied = true;
    }
    e.raidable = ini.Get_Bool(s, "Bunker.Raidable", e.raidable);
    if (ini.Get_String(s, "IsTrench", "", text, sizeof text) && text[0]) {
        int i = 0;
        while (i < trench_count && strcasecmp(trench_kinds[i], text)) ++i;
        if (i == trench_count && trench_count < 16) {
            snprintf(trench_kinds[trench_count], sizeof trench_kinds[0], "%s", text);
            ++trench_count;
        }
        e.trench = i < 16 ? i : -1;
    }
    read_rubble(ini, s, "Rubble.Destroyed", e.rubble[RUBBLE_DESTROYED]);
    read_rubble(ini, s, "Rubble.Intact", e.rubble[RUBBLE_INTACT]);
}

void urban_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// 0x457D58: CanBeOccupiedBy= lets this infantry in.
bool urban_occupier_allowed(BuildingClass const *building, InfantryClass const *infantry)
{
    UrbanType const *e = urban_of(building->Class);
    if (!e || !e->occupier_count) return true;
    for (int i = 0; i < e->occupier_count; ++i) if (e->occupiers[i] == infantry->Class) return true;
    static int told = 0;
    if (logging() && told++ < 10)
        fprintf(stderr, "ares: %s may not occupy %s (CanBeOccupiedBy)\n", infantry->Class->Name(), building->Class->Name());
    return false;
}

// 0x457D58: Bunker.Raidable= and empty, so an enemy may come in.
bool urban_raidable(BuildingClass const *building)
{
    UrbanType const *e = urban_of(building->Class);
    return e && e->raidable && building->GetOccupantCount() == 0;
}

// 0x52297F: the occupier went in; a building of another house is raided.
void urban_occupier_entered(InfantryClass *infantry, BuildingClass *building)
{
    HouseClass *was = building->House;
    if (!was || was == infantry->House) return;
    bool uc = was->Class->IsMultiplayPassive && building->Class->Level == -1;
    bool driven = Session.Type == GAME_NORMAL && (was->IsHuman || was->Is_Player_Control())
                  && (infantry->House->IsHuman || infantry->House->Is_Player_Control());
    HouseClass **before = raids.find(building);
    if (uc || driven || (before && *before)) return;
    *raids.find_or_make(building) = was;
    building->Captured(infantry->House, true);
    if (logging())
        fprintf(stderr, "ares: %s raided %s of h%d\n", infantry->Class->Name(), building->Class->Name(), was->HeapID);
}

// BuildingExt::ExtData::evalRaidStatus: an emptied raided building goes back to its owner.
void urban_eval_raid(BuildingClass *building)
{
    HouseClass **before = raids.find(building);
    if (!before || !*before || building->Occupants.Count()) return;
    HouseClass *owner = *before;
    raids.remove(building);
    if (!owner->IsDefeated) building->Captured(owner, true);
    if (logging())
        fprintf(stderr, "ares: raid of %s over, %s h%d\n", building->Class->Name(),
            owner->IsDefeated ? "owner defeated, stays with" : "back to", owner->IsDefeated ? building->House->HeapID : owner->HeapID);
}

// 0x4494D2: a raided building cannot be sold.
bool urban_raided(BuildingClass const *building)
{
    HouseClass *const *before = raids.find(building);
    return before && *before;
}

// 0x441F12: before the survivors come out, the building becomes its Rubble.Destroyed=; true when it did
// (then 0x441F2C moves the units off its cells).
bool urban_destroyed(BuildingClass *building)
{
    UrbanType const *e = urban_of(building->Class);
    if (!e) return false;
    Rubble const &r = e->rubble[RUBBLE_DESTROYED];
    if (!r.type && !r.remove) return false;
    BuildingClass *made = place_rubble(building, r);
    if (logging())
        fprintf(stderr, "ares: %s destroyed, %s\n", building->Class->Name(), made ? made->Class->Name() : r.remove ? "removed" : "no rubble placed");
    kick_out(building, made);
    return true;
}

// 0x51E635: an engineer's cursor over allied rubble.
bool urban_is_rubble(BuildingTypeClass const *type)
{
    UrbanType const *e = urban_of(type);
    return e && (e->rubble[RUBBLE_INTACT].type || e->rubble[RUBBLE_INTACT].remove);
}

// 0x519FAF: the engineer reached allied rubble: it is rebuilt (or removed); true when handled (the engineer
// then is not used up).
bool urban_rebuild(BuildingClass *target, InfantryClass *engineer)
{
    UrbanType const *e = urban_of(target->Class);
    if (!e) return false;
    Rubble const &r = e->rubble[RUBBLE_INTACT];
    if (!r.type && !r.remove) return false;
    Coord center = target->Center_Coord();
    BuildingClass *made = place_rubble(target, r);
    if (logging())
        fprintf(stderr, "ares: %s rebuilt %s into %s\n", engineer->Class->Name(), target->Class->Name(), made ? made->Class->Name() : "nothing");
    // the pile of rubble has served its purpose and is gone for good
    target->Delete_Me();
    if (!made) {
        engineer->Assign_Destination(NULL, true);
        engineer->Scatter(center, true, true);
        return true;
    }
    bool selected = engineer->IsSelected;
    Cell cell = engineer->Center_Coord().As_Cell();
    engineer->Limbo();
    made->Exit_Object(engineer, cell);
    if (selected) engineer->Select();
    return true;
}

// Runs from ~TechnoClass: by address only.
void urban_building_removed(TechnoClass const *techno)
{
    if (techno && raids.size()) raids.remove(static_cast<BuildingClass const *>(static_cast<void const *>(techno)));
}

// A house going away: raided buildings it owned before stay with whoever holds them.
void urban_after_load() { raids.clear(); }

int urban_save(SaveOut &out)
{
    int count = 0;
    raids.each([&](BuildingClass const *, HouseClass **h) { if (*h) ++count; });
    out.i32(count);
    raids.each([&](BuildingClass const *b, HouseClass **h) {
        if (!*h) return;
        out.techno(b);
        out.house(*h);
    });
    return count;
}

int urban_load(SaveIn &in)
{
    int count = in.i32(), restored = 0;
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        HouseClass *house = in.house();
        if (!techno || !house || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        *raids.find_or_make((BuildingClass *)techno) = house;
        ++restored;
    }
    return restored;
}

// ---- IsTrench traversal (Antares BuildingExt sameTrench/canTraverseTo/doTraverseTo; Ext/Building/Hooks.Trenches.cpp
// 0x44725F, 0x443414; Misc/Network.cpp TrenchRedirectClick) ----

namespace {
bool same_trench(BuildingClass const *a, BuildingClass const *b)
{
    UrbanType const *ta = urban_of(a->Class), *tb = urban_of(b->Class);
    return ta && tb && ta->trench > -1 && ta->trench == tb->trench;
}
}  // namespace

// BuildingClass::What_Action: an occupied trench may move its occupants into a neighbouring segment of the same
// kind with room (the segments' top cells touch: 256 leptons apart at most).
bool urban_can_traverse(BuildingClass const *from, BuildingClass const *to)
{
    if (!from || !to || from == to || !trench_count || !from->Class || !to->Class) return false;
    if (to->Occupants.Count() >= to->Class->MaxNumberOccupants || !from->Occupants.Count() || !to->Class->CanBeOccupied)
        return false;
    if (!same_trench(from, to)) return false;
    double dx = from->PositionCoord.X - to->PositionCoord.X, dy = from->PositionCoord.Y - to->PositionCoord.Y,
           dz = from->PositionCoord.Z - to->PositionCoord.Z;
    return sqrt(dx * dx + dy * dy + dz * dz) <= 256.0;
}

// The occupants go over until the target is full or the source empty.
void urban_traverse(BuildingClass *from, BuildingClass *to)
{
    int moved = 0;
    while (from->Occupants.Count() && to->Occupants.Count() < to->Class->MaxNumberOccupants) {
        InfantryClass *occupant = from->Occupants[0];
        from->Occupants.Delete_Index(0);
        to->Occupants.Add(occupant);
        ++moved;
    }
    // the source's firing index may now be past its occupants
    if (from->FiringOccupantIndex >= from->Occupants.Count()) from->FiringOccupantIndex = 0;
    if (logging())
        fprintf(stderr, "ares: trench %s -> %s: %d occupants moved (%d left)\n", from->Class->Name(), to->Class->Name(),
            moved, from->Occupants.Count());
    urban_eval_raid(from);
}

// EventClass::Execute: Ares's own events (Antares Networking_RespondToEvent 0x4C6CCD). TrenchRedirectClick names the
// clicked cell, then the source trench; the click was checked when its cursor showed, and is checked again here
// since the trench may have changed while the event was on its way.
void event_execute(int type, CellClass *cell, BuildingClass *source)
{
    if (type != EVENT_TRENCH_REDIRECT || !cell || !source || !source->IsActive) return;
    BuildingClass *target = cell->Cell_Building();
    if (urban_can_traverse(source, target)) urban_traverse(source, target);
    else if (logging()) fprintf(stderr, "ares: trench click from %s refused\n", source->Class->Name());
}

// The payload bytes after an event's type on the wire (Antares AresNetEvent::GetPayloadSize).
int event_length(int type, unsigned char const *table, int count)
{
    if (type >= 0 && type < count) return table[type];
    if (type == EVENT_TRENCH_REDIRECT) return 10;   // two packed targets: the cell, the source building
    return 0;
}
}  // namespace ares
