// SPDX-License-Identifier: BSD-4-Clause
// Ares's tunnels in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Building/Hooks.Tunnels.cpp, Enum/TunnelTypes.cpp, Ext/House/Body.cpp TunnelData /
// FindTunnel, Ext/BuildingType/Body.cpp Tunnel=, Ext/Techno/Hooks.Pips.cpp's tunnel part), Copyright (c)
// 2008+, All Ares Contributors.
//   [TunnelTypes] 0=Name,...: the tunnel networks (rules or map); [Name] Passengers= how many units the
//     network holds per house (-1 unlimited), MaxSize= (read, unused by Ares as well).
//   [BuildingType] Tunnel=Name: every building of a house with the same Tunnel= is a door into one shared
//     hold. A unit entering one (Mission Enter) is put in limbo in the house's hold; unloading (deploy) any
//     door lets the last one in out first; selling the last door of the network lets them all out at once;
//     destroying or erasing (temporal) the last door kills those inside.
//   Who may enter (BuildingClass::Receive_Message RADIO_CAN_LOAD, Antares 0x43C326, for every building, not
//     only tunnels): Passengers.Allowed/Disallowed of the building, amphibious crushers/destroyers count as
//     amphibious, a mind controller or (into a tunnel) a mind-controlled unit may not enter, the network's
//     Passengers= cap, then SizeLimit.
//   Mental Omega: [TunnelTypes] FatalTunnel, BasicTunnel (6); NATUNE (Tunnel Entrance) and NATUNH (Tunnel
//     Hub) are Tunnel=BasicTunnel.
// Each house's holds are kept in a saved game (tunnel_save/tunnel_load, ares_save.cpp).
// Not ported: InfantryClass_GetActionOnObject_Tunnel's case of a Tunnel= building with Passengers=0 (the
// existing 0x51ED8E row needs Passengers>0; every Mental Omega tunnel has Passengers=6).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "capmgr.h"
#include "cargo.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "map.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"
#include "voc.h"
#include "ext_map.h"
#include <new>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

bool FUN_004722C0(CaptureManagerClass const * manager);   // CaptureManagerClass::IsControllingSomething

namespace ares {
namespace {
struct TunnelType {
    char name[32];
    int passengers;
    double max_size;
};
TunnelType *tunnel_types = nullptr;
int tunnel_count = 0, tunnel_room = 0;

struct TypeTunnel { int index = -1; };
ExtMap<BuildingTypeClass, TypeTunnel> types;

// The passengers inside one network of one house (Antares HouseExt::TunnelData).
struct Hold {
    FootClass **items = nullptr;
    int count = 0, room = 0;
    int max_cap = 0;
    void push(FootClass *foot)
    {
        if (count == room) {
            room = room ? room * 2 : 8;
            items = (FootClass **)realloc(items, sizeof *items * room);
        }
        items[count++] = foot;
    }
    FootClass *back() const { return items[count - 1]; }
    void pop() { --count; }
    bool remove(void const *object)
    {
        for (int i = 0; i < count; ++i) {
            if (items[i] == object) {
                memmove(items + i, items + i + 1, sizeof *items * (count - i - 1));
                --count;
                return true;
            }
        }
        return false;
    }
};
struct HouseHolds {
    Hold *holds = nullptr;
    int count = 0;
    ~HouseHolds()
    {
        for (int i = 0; i < count; ++i) free(holds[i].items);
        free(holds);
    }
    // Antares HouseExt::ExtData::FindTunnel: the house's holds grow to the number of tunnel types.
    Hold *find(int index)
    {
        if (count < tunnel_count) {
            holds = (Hold *)realloc(holds, sizeof *holds * tunnel_count);
            for (int i = count; i < tunnel_count; ++i) {
                new (&holds[i]) Hold();
                holds[i].max_cap = tunnel_types[i].passengers < -1 ? -1 : tunnel_types[i].passengers;
            }
            count = tunnel_count;
        }
        return &holds[index];
    }
};
ExtMap<HouseClass, HouseHolds> houses;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

void say(int &told, int most, char const *format, ...) __attribute__((format(printf, 3, 4)));
void say(int &told, int most, char const *format, ...)
{
    if (!logging() || told >= most) return;
    ++told;
    va_list args;
    va_start(args, format);
    fputs("ares: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}

int find_tunnel_type(char const *name)
{
    for (int i = 0; i < tunnel_count; ++i)
        if (!strcasecmp(tunnel_types[i].name, name)) return i;
    return -1;
}

int find_or_add_tunnel_type(char const *name)
{
    int found = find_tunnel_type(name);
    if (found >= 0) return found;
    if (tunnel_count == tunnel_room) {
        tunnel_room = tunnel_room ? tunnel_room * 2 : 8;
        tunnel_types = (TunnelType *)realloc(tunnel_types, sizeof *tunnel_types * tunnel_room);
    }
    TunnelType &t = tunnel_types[tunnel_count];
    strncpy(t.name, name, sizeof t.name - 1);
    t.name[sizeof t.name - 1] = 0;
    t.passengers = 0;
    t.max_size = 0.0;
    return tunnel_count++;
}

int tunnel_index(BuildingTypeClass const *type)
{
    TypeTunnel const *e = type ? types.find(type) : nullptr;
    return e ? e->index : -1;
}

// Antares GetTunnel: the hold of the building's house for the building's network, or none.
Hold *get_tunnel(BuildingClass const *building)
{
    int index = tunnel_index(building->Class);
    if (index < 0 || index >= tunnel_count || !building->House) return nullptr;
    return houses.find_or_make(building->House)->find(index);
}

// Antares IsLastTunnel: no other standing building of the house shares the network.
bool is_last_tunnel(BuildingClass const *building)
{
    int index = tunnel_index(building->Class);
    HouseClass *house = building->House;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass const *other = house->Buildings[i];
        if (other->Strength > 0 && !other->IsInLimbo && other->IsDown && other->Get_Mission() != MISSION_CONSTRUCTION &&
            other->Get_Mission() != MISSION_DECONSTRUCTION && other != building && tunnel_index(other->Class) == index)
            return false;
    }
    return true;
}

void enter_tunnel(Hold *hold, BuildingClass *building, FootClass *passenger)
{
    passenger->ArchiveTarget = NULL;
    passenger->IsOnBridge = false;
    passenger->MissionAccumulateTime = 0;
    passenger->sub_70DE00(0);
    passenger->SetCurrentWeaponStage(0);
    if (TechnoClass *controller = passenger->MindControlledBy) {
        if (controller->CaptureManager) controller->CaptureManager->FreeUnit(passenger);
    }
    int sound = building->Class->EnterTransportSound;
    if (sound >= 0) VocClass::PlayAt(sound, building->Center_Coord());
    passenger->Limbo();
    passenger->Hidden();
    if (passenger->Fetch_RTTI() == RTTI_INFANTRY) passenger->AbortMotion();
    hold->push(passenger);
    static int told = 0;
    say(told, 20, "Tunnel: %s entered %s (%d inside)", passenger->Techno_Type_Class()->Name(), building->Class->Name(),
        hold->count);
}

void kill_passengers(Hold *hold, BuildingClass *building, TechnoClass *killer)
{
    if (!hold->count || !is_last_tunnel(building)) return;
    static int told = 0;
    say(told, 10, "Tunnel: the last %s is gone, %d inside die", building->Class->Name(), hold->count);
    while (hold->count) {
        FootClass *passenger = hold->back();
        hold->pop();
        if (passenger->Team) passenger->Team->Remove(passenger);
        passenger->RegisterDestruction(killer);
        passenger->Delete_Me();
    }
}

void unlimbo_passenger(Hold *hold, BuildingClass *building)
{
    FootClass *passenger = hold->back();
    passenger->IsOnBridge = building->IsOnBridge;
    Coord coord = building->Get_Cell_Ptr()->Center_Coord();
    Dir256 facing = building->PrimaryFacing.Current().As_Dir256();
    ++ScenarioInit;
    passenger->Unlimbo(coord, facing);
    --ScenarioInit;
    passenger->Scatter(COORD_NONE, true, false);
    hold->pop();
}

bool unload_passenger(Hold *hold, BuildingClass *building)
{
    if (!hold->count) return false;
    FootClass *passenger = hold->back();
    DirType away(building->PrimaryFacing.Current().Facing + 0x8000);
    unsigned start = away.Round_To_8() & 7;
    Cell origin = building->Get_Cell();
    int level = building->Get_Cell_Height();

    bool both_clear = true, found = false;
    unsigned facing = 0;
    Cell target, far_cell;
    for (int step = 0; step < 16; ++step) {
        facing = (start + (unsigned)step) & 7u;
        target = Adjacent_Cell(origin, (FacingType)facing);
        far_cell = Adjacent_Cell(target, (FacingType)facing);
        bool near_clear = passenger->Can_Enter_Cell(&Map[target], (FacingType)facing, level, NULL, true) == MOVE_OK;
        bool far_clear = passenger->Can_Enter_Cell(&Map[far_cell], (FacingType)facing, level, NULL, true) == MOVE_OK;
        if (near_clear && (!both_clear || far_clear) && !Map[target].IsUnderBridge) {
            found = true;
            break;
        }
        if (step == 7) both_clear = false;
    }
    if (!found) return false;

    ++ScenarioInit;
    Coord coord(target);
    if (passenger->Fetch_RTTI() == RTTI_INFANTRY) {
        coord = Map.Closest_Free_Spot(coord);
    } else {
        Cell spot = Map.Nearby_Location(target, passenger->Techno_Type_Class()->Speed);
        coord = Coord(spot);
    }
    passenger->Unlimbo(coord, (Dir256)((facing & 0x3FFFFFFu) << 5));
    --ScenarioInit;

    int sound = building->Class->LeaveTransportSound;
    if (sound >= 0) VocClass::PlayAt(sound, building->Center_Coord());
    passenger->QueueMission(MISSION_MOVE, false);
    passenger->Assign_Destination(both_clear ? &Map[far_cell] : &Map[target], true);
    hold->pop();
    static int told = 0;
    say(told, 20, "Tunnel: %s left %s (%d inside)", passenger->Techno_Type_Class()->Name(), building->Class->Name(),
        hold->count);
    return true;
}
}  // namespace

// ---- INI ----------------------------------------------------------------------------------------------

// Antares TunnelTypeClass::LoadFromINIList (RulesExt::LoadBeforeTypeData): from RulesClass::Objects, before
// the types, for the rules and a map's own; and from after_load before the types are read again.
void tunnel_read_rules(CCINIClass &ini)
{
    char const *section = "TunnelTypes";
    int keys = ini.Entry_Count(section);
    char buffer[32];
    for (int i = 0; i < keys; ++i) {
        char const *key = ini.Get_Entry(section, i);
        if (key && ini.Get_String(section, key, "", buffer, sizeof buffer) && buffer[0]) find_or_add_tunnel_type(buffer);
    }
    for (int i = 0; i < tunnel_count; ++i) {
        TunnelType &t = tunnel_types[i];
        if (!ini.Is_Present(t.name)) continue;
        t.passengers = ini.Get_Int(t.name, "Passengers", t.passengers);
        t.max_size = ini.Get_Float(t.name, "MaxSize", t.max_size);
    }
    static int told = 0;
    if (keys > 0) say(told, 4, "Tunnel: %d tunnel types ([TunnelTypes])", tunnel_count);
}

void tunnel_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    BuildingTypeClass const *building = (BuildingTypeClass const *)&type;
    char buffer[32];
    if (!ini.Get_String(type.Name(), "Tunnel", "", buffer, sizeof buffer) || !buffer[0]) return;
    int index = find_tunnel_type(buffer);
    types.find_or_make(building)->index = index;
    static int told = 0;
    say(told, 10, "Tunnel: %s is a door of %s (%d)", type.Name(), buffer, index);
}

void tunnel_type_removed(AbstractTypeClass const *type) { types.remove((BuildingTypeClass const *)type); }

// ---- the hooks ----------------------------------------------------------------------------------------

bool tunnel_is(BuildingTypeClass const *type) { return tunnel_index(type) >= 0; }

bool tunnel_has_passengers(BuildingClass const *building)
{
    Hold *hold = get_tunnel(building);
    return hold && hold->count > 0;
}

// Antares BuildingClass_ReceivedRadioCommand_QueryCanEnter_Tunnel (0x43C326), after the ally check:
// 0 deny (RADIO_NEGATIVE), 1 accept (RADIO_ROGER), 2 the game's checks from Grinding= on.
int tunnel_query_can_enter(BuildingClass *building, TechnoClass *sender)
{
    MissionType mission = building->Get_Mission();
    if (building->BState == BSTATE_CONSTRUCTION || mission == MISSION_CONSTRUCTION || mission == MISSION_DECONSTRUCTION)
        return 0;
    BuildingTypeClass const *type = building->Class;
    TechnoTypeClass const *stype = sender->Techno_Type_Class();
    MZoneType zone = stype->MZone;
    bool amphibious = zone == MZONE_AMPHIBIOUS || zone == MZONE_AMPHIBIOUS_CRUSHER || zone == MZONE_AMPHIBIOUS_DESTROYER;
    if (!amphibious && type->Naval != stype->Naval) return 0;
    if (stype->BalloonHover || !building->IsOn) return 0;
    if (!passenger_allowed(type, stype)) return 0;

    bool absorbs = type->UnitAbsorb || type->InfantryAbsorb;
    bool tunnel = tunnel_is(type);
    if (!absorbs && !tunnel) {
        if (!building->HasFreeLink(sender) && !ScenarioInit) return 0;
        return 2;
    }
    if (sender->CaptureManager) {
        if (FUN_004722C0(sender->CaptureManager)) return 0;
        if (tunnel && sender->IsMindControlled()) return 0;
    }
    if (tunnel) {
        Hold *hold = get_tunnel(building);
        unsigned count = (unsigned)(hold ? hold->count : 0) + 1;
        // Passengers=-1 is unlimited, hence the unsigned comparison.
        if (!hold || count > (unsigned)hold->max_cap) return 2;
    } else {
        RTTIType what = sender->Fetch_RTTI();
        if ((what == RTTI_UNIT && !type->UnitAbsorb) || (what == RTTI_INFANTRY && !type->InfantryAbsorb)) return 0;
        if (building->Cargo.How_Many() >= type->MaxPassengers) return 2;
    }
    if (type->SizeLimit < stype->Size) return 2;
    return 1;
}

// Antares BuildingClass_Demolish_Tunnel (0x442DF2, BuildingClass::Drop_Debris).
void tunnel_demolished(BuildingClass *building, AbstractClass *source)
{
    Hold *hold = get_tunnel(building);
    if (!hold) return;
    TechnoClass *killer = (source && (source->AbstractFlags & 1)) ? (TechnoClass *)source : nullptr;
    kill_passengers(hold, building, killer);
}

// Antares TemporalClass_Update_Tunnel (0x71A995): an erased door.
void tunnel_erased(BuildingClass *building, TechnoClass *killer)
{
    if (Hold *hold = get_tunnel(building)) kill_passengers(hold, building, killer);
}

// Antares BuildingClass_Mi_Selling_Tunnel (0x44A37F): the last door sold lets everyone out.
void tunnel_sold(BuildingClass *building)
{
    Hold *hold = get_tunnel(building);
    if (!hold || !is_last_tunnel(building)) return;
    static int told = 0;
    if (hold->count) say(told, 10, "Tunnel: the last %s is sold, %d come out", building->Class->Name(), hold->count);
    while (hold->count) unlimbo_passenger(hold, building);
}

// Antares BuildingClass_Mi_Unload_Tunnel (0x44D8A7): true when the door had someone to let out (the mission
// then waits its delay whether or not one could be placed).
bool tunnel_unload(BuildingClass *building)
{
    Hold *hold = get_tunnel(building);
    if (!hold || !hold->count) return false;
    unload_passenger(hold, building);
    return true;
}

// Antares InfantryClass_UpdatePosition_Tunnel (0x51A2AD) / UnitClass_UpdatePosition_Tunnel (0x73A23F):
// -1 not a tunnel (the game goes on), 1 entered, 0 refused (the caller gives up as the game does).
int tunnel_try_enter(BuildingClass *building, FootClass *passenger)
{
    Hold *hold = get_tunnel(building);
    if (!hold) return -1;
    if (passenger->Transmit_Message(RADIO_CAN_LOAD, building) != RADIO_ROGER) return 0;
    enter_tunnel(hold, building, passenger);
    return 1;
}

// Antares TechnoClass_DrawPipscale_Passengers' tunnel case (0x709D38): -1 not a tunnel, else the number of
// pips to draw (min(network Passengers=, Max_Pips)), colors[] filled.
int tunnel_pips(BuildingClass const *building, int *colors, int max_pips)
{
    Hold *hold = get_tunnel(building);
    if (!hold) return -1;
    int cap = hold->max_cap < max_pips ? hold->max_cap : max_pips;
    if (cap < 0) cap = 0;
    for (int i = 0; i < cap; ++i) colors[i] = 0;
    int count = hold->count < cap ? hold->count : cap;
    for (int i = 0; i < count; ++i) {
        FootClass const *passenger = hold->items[i];
        int pip = 4;   // PipIndex::Red
        if (passenger && passenger->Fetch_RTTI() == RTTI_INFANTRY) pip = ((InfantryClass const *)passenger)->Class->Pip;
        colors[i] = pip;
    }
    return cap;
}

// Antares HouseExt::ExtData::InvalidatePointer (removed): a passenger that is gone leaves its hold.
void tunnel_techno_removed(TechnoClass const *techno)
{
    if (!techno || !houses.size()) return;
    houses.each([techno](HouseClass const *, HouseHolds *h) {
        for (int i = 0; i < h->count; ++i) h->holds[i].remove(techno);
    });
}

void tunnel_house_removed(HouseClass const *house) { houses.remove(house); }

void tunnel_clear() { houses.clear(); }

// ---- saved games (ares_save.cpp) -----------------------------------------------------------------------

namespace {
int used(HouseHolds const *h)
{
    int n = 0;
    for (int i = 0; i < h->count; ++i) n += h->holds[i].count;
    return n;
}
}  // namespace

int tunnel_save(SaveOut &out)
{
    int written = 0;
    houses.each([&](HouseClass const *, HouseHolds *h) { if (used(h)) ++written; });
    out.i32(written);
    houses.each([&](HouseClass const *house, HouseHolds *h) {
        if (!used(h)) return;
        out.house(house);
        out.i32(h->count);
        for (int i = 0; i < h->count; ++i) {
            Hold &hold = h->holds[i];
            out.str(i < tunnel_count ? tunnel_types[i].name : "");
            out.i32(hold.count);
            for (int k = 0; k < hold.count; ++k) out.techno(hold.items[k]);
        }
    });
    return written;
}

int tunnel_load(SaveIn &in)
{
    int read = 0;
    int count_houses = in.i32();
    for (int n = 0; n < count_houses && in.ok; ++n) {
        HouseClass *house = in.house();
        int holds = in.i32();
        for (int i = 0; i < holds && in.ok; ++i) {
            char name[32];
            in.str(name, sizeof name);
            int index = find_tunnel_type(name);
            int count = in.i32();
            for (int k = 0; k < count && in.ok; ++k) {
                TechnoClass *techno = in.techno();
                if (!house || index < 0 || !techno || !(techno->AbstractFlags & 4)) continue;
                houses.find_or_make(house)->find(index)->push((FootClass *)techno);
                ++read;
            }
        }
    }
    return read;
}
}  // namespace ares
