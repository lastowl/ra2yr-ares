// SPDX-License-Identifier: BSD-4-Clause
// Ares's Chronosphere building keys in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/SWTypes/ChronoSphere.cpp, ChronoWarp.cpp (SW_ChronoWarp::Activate's Chronoport,
// ChronoWarpStateMachine::Update), Misc/SWTypes.h ChronoWarpContainer, Ext/SWType/Body.cpp IsHouseAffected /
// IsTechnoAffected, Ext/TechnoType/Body.cpp, Ext/Rules/Body.cpp, Misc/Locomotors.cpp
// TeleportLocomotionClass_MakeRoom), Copyright (c) 2008+, All Ares Contributors.
//   [SuperWeapon] of Type=ChronoSphere: SW.AffectsTarget= including buildings makes the warp chronoshift
//     buildings (Chronosphere_AffectBuildings) in the sphere's SW.Range= rectangle (default 3,3), for the
//     houses SW.AffectsHouse= names (default all); the game's own warp still moves the infantry and units,
//     but only those SW.AffectsTarget/SW.AffectsHouse allow.
//     Chronosphere.ReconsiderBuildings= (yes): a building whose type has Chronoshift.IsVehicle=yes counts as
//       a vehicle (moved only if SW.AffectsTarget has units; placed on the nearest free cell within 10).
//     Chronosphere.BlowUnplaceable= (yes): a building that cannot be put at its destination (and goes back
//       where it was) is destroyed; vehicles-as-buildings always are.
//     Chronosphere.KillOrganic= (yes) / Chronosphere.KillTeleporters= (no): organic technos are killed rather
//       than moved, Teleporter=yes ones only with KillTeleporters; Chronosphere.AffectsIronCurtain= (no) and
//       Chronosphere.AffectsUnwarpable= (yes): iron-curtained and Warpable=no technos are moved (or killed)
//       too; Chronosphere.AffectsUndeployable= (no): a building with UndeploysInto= is moved like a vehicle
//       even if SW.AffectsTarget leaves out buildings; Chronosphere.BlastSrc= / Chronosphere.BlastDest=
//       (default [General] ChronoBlast / ChronoBlastDest): the animations at both ends of the warp.
//       (Chronosphere.KillCargo= is read by Antares and never used.)
//   [TechnoType] Chronoshift.IsVehicle= (no): see above.
//   [General] ChronoInfantryCrush= (yes): no: infantry chronoshifted onto a cell with anything that is not
//     infantry dies itself instead of crushing it.
// The building chronoshift (ChronoWarpStateMachine) runs over [General] ChronoDelay + 1 frames: the buildings
// are marked warping, taken off the map all at once a frame before the end, then put back at the
// destination. A saved game keeps the moves under way and each house's last sphere (chronosphere_save/_load,
// ares_save.cpp); a save without them loads with none, and a building it shows mid-warp is let go where it
// stands (chronosphere_unstick).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "light.h"
#include "anim.h"
#include "map.h"
#include "object.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum { T_INFANTRY = 1, T_UNIT = 2, T_BUILDING = 4 };          // SuperWeaponTarget bits used here
enum { H_OWNER = 1, H_ALLIES = 2, H_ENEMIES = 4 };            // SuperWeaponAffectedHouse
struct SphereExt {
    bool reconsider = true;          // Chronosphere.ReconsiderBuildings
    bool blow = true;                // Chronosphere.BlowUnplaceable
    int targets = T_INFANTRY | T_UNIT;   // SW.AffectsTarget (infantry, units, buildings)
    int houses = H_OWNER | H_ALLIES | H_ENEMIES;   // SW.AffectsHouse
    int width = 3, height = 3;       // SW.Range
    bool kill_organic = true, kill_teleporters = false;   // Chronosphere.KillOrganic / KillTeleporters
    bool affect_curtain = false, affect_unwarpable = true, affect_undeployable = false;
    AnimTypeClass const *blast_src = nullptr, *blast_dest = nullptr; bool blast_src_set = false, blast_dest_set = false;
};
ExtMap<AbstractTypeClass, SphereExt> spheres;
ExtMap<AbstractTypeClass, bool> vehicles;   // Chronoshift.IsVehicle=yes
bool infantry_crush = true;                 // [General] ChronoInfantryCrush

// HouseExt SWLastIndex, for the warp: each house's last launched ChronoSphere.
enum { HOUSES_MAX = 64 };
struct Fired { HouseClass const *house; SuperClass *sphere; };
Fired fired[HOUSES_MAX];
int fired_count = 0;

struct Item { BuildingClass *building; Cell target; Coord origin; bool vehicle; };
enum { ITEMS_MAX = 128, MACHINES_MAX = 8 };
struct Machine {
    SuperClass *source;           // the ChronoSphere (its SphereExt)
    HouseClass *owner;            // the warp's house
    int start, duration;
    int count;
    Item items[ITEMS_MAX];
};
Machine machines[MACHINES_MAX];
int machine_count = 0;

int logged = 0;
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 40; }
#define CHLOG(...) do { if (logging()) { ++logged; fprintf(stderr, __VA_ARGS__); } } while (0)

int parse_targets(char *text)
{
    int bits = 0;
    for (char *t = strtok(text, ", \t"); t; t = strtok(NULL, ", \t")) {
        if (!strcasecmp(t, "infantry")) bits |= T_INFANTRY;
        else if (!strcasecmp(t, "units")) bits |= T_UNIT;
        else if (!strcasecmp(t, "buildings")) bits |= T_BUILDING;
        else if (!strcasecmp(t, "all")) bits |= T_INFANTRY | T_UNIT | T_BUILDING;
    }
    return bits;
}

int parse_houses(char *text)
{
    int bits = 0;
    for (char *t = strtok(text, ", \t"); t; t = strtok(NULL, ", \t")) {
        if (!strcasecmp(t, "owner")) bits |= H_OWNER;
        else if (!strcasecmp(t, "allies")) bits |= H_ALLIES;
        else if (!strcasecmp(t, "enemies")) bits |= H_ENEMIES;
        else if (!strcasecmp(t, "team")) bits |= H_OWNER | H_ALLIES;
        else if (!strcasecmp(t, "others")) bits |= H_ALLIES | H_ENEMIES;
        else if (!strcasecmp(t, "all")) bits |= H_OWNER | H_ALLIES | H_ENEMIES;
    }
    return bits;
}

// SWTypeExt::ExtData::IsHouseAffected.
bool house_affected(SphereExt const &e, HouseClass const *firer, HouseClass const *owner)
{
    if (firer == owner) return (e.houses & H_OWNER) != 0;
    if (firer && owner && firer->Is_Ally(owner)) return (e.houses & H_ALLIES) != 0;
    return (e.houses & H_ENEMIES) != 0;
}

SuperClass *source_of(HouseClass const *house)
{
    for (int i = 0; i < fired_count; ++i) if (fired[i].house == house) return fired[i].sphere;
    return nullptr;
}

SphereExt const &sphere_ext(SuperClass const *source)
{
    static SphereExt const defaults;
    SphereExt const *e = (source && source->Class) ? spheres.find(source->Class) : nullptr;
    return e ? *e : defaults;
}

bool building_alive(BuildingClass const *b)
{
    for (int i = 0; i < Buildings.Count(); ++i) if (Buildings[i] == b) return true;
    return false;
}

bool is_vehicle_type(TechnoTypeClass const *type) { return type && vehicles.find(type) != nullptr; }

// The ChronoWarp's Chronoport lambda, for a building. True: registered for the move.
bool chronoport(Machine &m, SphereExt const &e, BuildingClass *b, Cell const &source, Cell const &dest)
{
    if (!house_affected(e, m.owner, b->House)) return false;
    BuildingTypeClass const *type = b->Class;
    if (!chronoshift_allowed(type)) return false;
    if (type->IsBridgeRepairHut) return false;
    bool vehicle = false;
    if (e.reconsider) vehicle = is_vehicle_type(type);
    if (!e.affect_undeployable || !type->UndeploysInto) {
        if (!vehicle && !(e.targets & T_BUILDING)) return false;
        if (vehicle && !(e.targets & T_UNIT)) return false;
    } else {
        vehicle = true;   // force vehicle placement rules
    }
    if (b->IsImmobilized || b->In_Air() || b->IsBeingWarpedOut() || b->IsWarpingIn()) return false;
    if (!type->Warpable && !e.affect_unwarpable) return false;
    if (b->IsIronCurtained() && !e.affect_curtain) return false;
    if (type->Organic && e.kill_organic) {
        if (!type->Teleporter || e.kill_teleporters) {
            int strength = type->MaxStrength;
            b->Take_Damage(strength, 0, Rule->C4Warhead, NULL, true, false, m.owner);
            return false;
        }
    }
    // a bunker leaves empty
    if (b->BunkerLinkedItem) { b->UnloadBunker(); b->EmptyBunker(); }
    // everything linked gets off
    b->SendToEachLink(RADIO_REDRAW);
    b->SendToEachLink(RADIO_OVER_OUT);
    if (b->LightSource) {
        b->LightSource->Disable();
        delete b->LightSource;
        b->LightSource = NULL;
    }
    if (type->IsCloakGenerator && b->CurrentCloakRadius) {
        b->Disable_Cloak_Generator();
        b->CurrentCloakRadius = 1;
        b->Cloaking_AI(true);
    }
    Cell const at = b->Get_Cell();
    Cell const target(at.X - source.X + dest.X, at.Y - source.Y + dest.Y);
    // the building chronoshift begins
    b->BecomeUntargetable();
    for (int i = 0; i < Bullets.Count(); ++i) if (Bullets[i] && Bullets[i]->TarCom == b) Bullets[i]->LoseTarget();
    b->BeingWarpedOut = true;
    if (b->House) { b->House->IsRecalcNeeded = true; b->House->RecalcPower = true; }
    b->DisableTemporal();
    b->Mark(MARK_CHANGE);
    if (m.count >= ITEMS_MAX) return false;
    Item &item = m.items[m.count++];
    item.building = b;
    item.target = target;
    item.origin = b->PositionCoord;
    item.vehicle = vehicle;
    return true;
}

Coord cell_coord(Cell const &cell)
{
    CellClass &c = Map[cell];
    Coord coord = c.Center_Coord();
    if (c.IsUnderBridge) coord.Z += BRIDGE_LEPTON_HEIGHT;
    return coord;
}

// ChronoWarpStateMachine::Update at Duration - 1: every building off the map, then each put down.
void land(Machine &m)
{
    SphereExt const &e = sphere_ext(m.source);
    int count = 0;
    for (int i = 0; i < m.count; ++i) {
        if (!building_alive(m.items[i].building)) { m.items[i].building = nullptr; continue; }
        m.items[i].building->Limbo();
        m.items[i].building->ActuallyPlacedOnMap = false;
    }
    for (int i = 0; i < m.count; ++i) {
        BuildingClass *b = m.items[i].building;
        if (!b || b->TemporalTargetingMe) continue;
        Item const &item = m.items[i];
        bool success = false;
        // CellSpreadEnumerator(vehicle ? 10 : 0): the target, then the cells around it out to 10
        int const reach = item.vehicle ? 10 : 0;
        for (int r = 0; r <= reach && !success; ++r) {
            for (int dy = -r; dy <= r && !success; ++dy) {
                for (int dx = -r; dx <= r && !success; ++dx) {
                    if (abs(dx) != r && abs(dy) != r) continue;   // this ring only
                    Cell const cell(item.target.X + dx, item.target.Y + dy);
                    if (!Map.In_Radar(cell)) continue;
                    if (b->Class->Legal_Placement(cell, NULL) && b->Unlimbo(cell_coord(cell), DIR_N)) success = true;
                }
            }
        }
        if (!success) {
            // back where it was
            ++ScenarioInit;
            b->Unlimbo(item.origin, DIR_N);
            b->Grand_Opening(false);
            --ScenarioInit;
        }
        // the chronoshift ends
        b->BeingWarpedOut = false;
        if (b->House) { b->House->RecalcPower = true; b->House->IsRecalcNeeded = true; }
        b->EnableTemporal();
        b->Mark(MARK_CHANGE);
        ++count;
        if (!success) {
            CHLOG("ares: chronoshift: %s cannot be placed at %d,%d (%s)\n", b->Class->Name(), item.target.X, item.target.Y,
                (item.vehicle || e.blow) ? "destroyed" : "left where it was");
            if (item.vehicle || e.blow) {
                int damage = b->Class->MaxStrength;
                b->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, true, m.owner);
            }
        }
    }
    CHLOG("ares: chronoshift: %d building(s) landed\n", count);
}
}  // namespace

// ---- reading (dispatch: ares_techtype.cpp techno_type_read_ini, ares_super.cpp super_read_type, RulesClass)

void chronosphere_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    if (!ini.Is_Present(section, "Chronoshift.IsVehicle")) return;
    if (ini.Get_Bool(section, "Chronoshift.IsVehicle", false)) *vehicles.find_or_make(&type) = true;
    else vehicles.remove(&type);
}

void chronosphere_type_removed(AbstractTypeClass const *type) { vehicles.remove(type); spheres.remove(type); }

void chronosphere_read_super(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    if (type.Type != SUPER_CHRONO_SPHERE) { spheres.remove(&type); return; }
    char const *section = type.Name();
    SphereExt &e = *spheres.find_or_make(&type);
    e.reconsider = ini.Get_Bool(section, "Chronosphere.ReconsiderBuildings", e.reconsider);
    e.blow = ini.Get_Bool(section, "Chronosphere.BlowUnplaceable", e.blow);
    e.kill_organic = ini.Get_Bool(section, "Chronosphere.KillOrganic", e.kill_organic);
    e.kill_teleporters = ini.Get_Bool(section, "Chronosphere.KillTeleporters", e.kill_teleporters);
    e.affect_curtain = ini.Get_Bool(section, "Chronosphere.AffectsIronCurtain", e.affect_curtain);
    e.affect_unwarpable = ini.Get_Bool(section, "Chronosphere.AffectsUnwarpable", e.affect_unwarpable);
    e.affect_undeployable = ini.Get_Bool(section, "Chronosphere.AffectsUndeployable", e.affect_undeployable);
    char text[128];
    if (ini.Get_String(section, "Chronosphere.BlastSrc", "", text, sizeof text) && text[0]) {
        e.blast_src = strcmpi(text, "none") ? AnimTypeClass::Find_Or_Make(text) : nullptr;
        e.blast_src_set = true;
    }
    if (ini.Get_String(section, "Chronosphere.BlastDest", "", text, sizeof text) && text[0]) {
        e.blast_dest = strcmpi(text, "none") ? AnimTypeClass::Find_Or_Make(text) : nullptr;
        e.blast_dest_set = true;
    }
    if (ini.Get_String(section, "SW.AffectsTarget", "", text, sizeof text) && text[0]) e.targets = parse_targets(text);
    if (ini.Get_String(section, "SW.AffectsHouse", "", text, sizeof text) && text[0]) e.houses = parse_houses(text);
    if (ini.Get_String(section, "SW.Range", "", text, sizeof text) && text[0]) {
        float w = 0; int h = 0;
        int n = sscanf(text, "%f , %d", &w, &h);
        if (n >= 1) { e.width = (int)w; e.height = n >= 2 ? h : 0; }
    }
}

void chronosphere_read_rules(CCINIClass &ini)
{
    // RulesClass::Objects runs for the rules and again for a map: a key the map leaves out keeps its value
    infantry_crush = ini.Get_Bool("General", "ChronoInfantryCrush", infantry_crush);
}

// A loaded game: the rule again, no pending moves, no remembered spheres.
void chronosphere_after_load()
{
    infantry_crush = true;
    if (RuleINI) chronosphere_read_rules(*RuleINI);
    machine_count = 0;
    fired_count = 0;
}

// A new game (super_clear, from RulesClass::Objects): no pending moves, no remembered spheres.
void chronosphere_clear() { machine_count = 0; fired_count = 0; }

// ---- the saved game (ares_save.cpp; Antares HouseExt SWLastIndex, SW_ChronoWarp's ChronoWarpContainer)

int chronosphere_save(SaveOut &out)
{
    out.i32(fired_count);
    for (int i = 0; i < fired_count; ++i) {
        out.house(fired[i].house);
        out.super(fired[i].sphere);
    }
    out.i32(machine_count);
    for (int k = 0; k < machine_count; ++k) {
        Machine const &m = machines[k];
        out.super(m.source);
        out.house(m.owner);
        out.i32(m.start);
        out.i32(m.duration);
        out.i32(m.count);
        for (int i = 0; i < m.count; ++i) {
            Item const &item = m.items[i];
            out.techno(item.building && building_alive(item.building) ? item.building : NULL);
            out.cell(item.target);
            out.coord(item.origin);
            out.flag(item.vehicle);
        }
    }
    return fired_count + machine_count;
}

int chronosphere_load(SaveIn &in)
{
    int restored = 0;
    fired_count = 0;
    machine_count = 0;
    int count = in.i32();
    for (int i = 0; i < count && in.ok; ++i) {
        HouseClass *house = in.house();
        SuperClass *sphere = in.super();
        if (!house || !sphere || !in.ok || fired_count >= HOUSES_MAX) continue;
        fired[fired_count++] = {house, sphere};
        ++restored;
    }
    count = in.i32();
    for (int k = 0; k < count && in.ok; ++k) {
        Machine m;
        m.source = in.super();
        m.owner = in.house();
        m.start = in.i32();
        m.duration = in.i32();
        int items = in.i32();
        m.count = 0;
        for (int i = 0; i < items && in.ok; ++i) {
            TechnoClass *techno = in.techno();
            Item item;
            item.building = techno && techno->Fetch_RTTI() == RTTI_BUILDING ? (BuildingClass *)techno : NULL;
            item.target = in.cell();
            item.origin = in.coord();
            item.vehicle = in.flag();
            if (m.count < ITEMS_MAX) m.items[m.count++] = item;
        }
        if (!in.ok || machine_count >= MACHINES_MAX) continue;
        machines[machine_count++] = m;
        ++restored;
        CHLOG("ares: chronoshift of %d building(s) under way again (frame %d of %d)\n", m.count, Frame - m.start, m.duration);
    }
    return restored;
}

// A save without the moves (older, or its chunk unreadable): a building it shows warping out, that no
// temporal weapon holds, would stay so; it is let go where it stands.
void chronosphere_unstick()
{
    for (int i = 0; i < Buildings.Count(); ++i) {
        BuildingClass *b = Buildings[i];
        if (!b || !b->BeingWarpedOut || b->TemporalTargetingMe) continue;
        bool moving = false;
        for (int k = 0; k < machine_count && !moving; ++k)
            for (int n = 0; n < machines[k].count; ++n) if (machines[k].items[n].building == b) moving = true;
        if (moving) continue;
        b->BeingWarpedOut = false;
        if (b->House) { b->House->RecalcPower = true; b->House->IsRecalcNeeded = true; }
        b->EnableTemporal();
        b->Mark(MARK_CHANGE);
        CHLOG("ares: chronoshift: %s left mid-warp by the save, let go\n", b->Class->Name());
    }
}

bool chrono_infantry_crush() { return infantry_crush; }

// ---- the warp

// HouseClass::Place_Special_Blast (Antares HouseClass_SWFire_PreDependent 0x4FAE72): a PostClick
// superweapon's predependent is the ChronoSphere the house fired last, not the PreDependent= type's slot.
SuperClass *chrono_last_sphere(HouseClass const *house) { return source_of(house); }

// SuperClass::Launch's ChronoSphere (Ares's SWLastIndex): remember it for the house's warp.
void chrono_sphere_fired(SuperClass &sphere)
{
    for (int i = 0; i < fired_count; ++i)
        if (fired[i].house == sphere.House) { fired[i].sphere = &sphere; return; }
    if (fired_count < HOUSES_MAX) fired[fired_count++] = {sphere.House, &sphere};
}

// The game's warp loop: does the source sphere's SW.AffectsTarget / SW.AffectsHouse let this foot go?
bool chrono_warp_affects(SuperClass const &warp, TechnoClass const *techno)
{
    SphereExt const &e = sphere_ext(source_of(warp.House));
    if (!techno) return false;
    int const bit = techno->Fetch_RTTI() == RTTI_INFANTRY ? T_INFANTRY : techno->Fetch_RTTI() == RTTI_BUILDING ? T_BUILDING : T_UNIT;
    if (!(e.targets & bit)) return false;
    if (!house_affected(e, warp.House, techno->House)) return false;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (type && !type->Warpable && !e.affect_unwarpable) return false;
    if (techno->IsIronCurtained() && !e.affect_curtain) return false;
    return true;
}

// The game's foot loop: is this one killed (Chronosphere.KillOrganic / KillTeleporters) rather than moved?
bool chrono_kill_organic(SuperClass const &warp, TechnoClass const *techno)
{
    SphereExt const &e = sphere_ext(source_of(warp.House));
    TechnoTypeClass const *type = techno ? techno->Techno_Type_Class() : nullptr;
    if (!type || !type->Organic || !e.kill_organic || techno->In_Air()) return false;
    return !type->Teleporter || e.kill_teleporters;
}

// The game's foot loop: may an iron-curtained one be moved (Chronosphere.AffectsIronCurtain)?
bool chrono_moves_curtained(SuperClass const &warp)
{
    return sphere_ext(source_of(warp.House)).affect_curtain;
}

// The warp's animations (Chronosphere.BlastSrc / BlastDest, SW.AnimationHeight; Antares SW_ChronoWarp::Activate).
void chrono_blasts(SuperClass const &warp, Coord const &from, Coord const &to)
{
    SuperClass *source = source_of(warp.House);
    SphereExt const &e = sphere_ext(source);
    AnimTypeClass const *src = e.blast_src_set ? e.blast_src : Rule->ChronoBlast;
    AnimTypeClass const *dest = e.blast_dest_set ? e.blast_dest : Rule->ChronoBlastDest;
    int height = source ? super_anim_height(source->Class) : 0;
    if (dest) new AnimClass(dest, to + Coord(0, 0, height));
    if (src) new AnimClass(src, from + Coord(0, 0, height));
}

// SuperClass::Launch's ChronoWarp, after the game's own foot loop: SW_ChronoWarp::Activate for buildings.
void chrono_warp_buildings(SuperClass &warp, Cell const &dest)
{
    SuperClass *source = source_of(warp.House);
    if (!source) return;
    SphereExt const &e = sphere_ext(source);
    if (!(e.targets & (T_BUILDING | T_UNIT))) return;
    Cell const center = source->ChronoMapCoords;
    if (center == CELL_NONE || e.width <= 0) return;
    if (machine_count >= MACHINES_MAX) return;
    Machine &m = machines[machine_count];
    m.source = source;
    m.owner = warp.House;
    m.count = 0;
    m.start = Frame;
    m.duration = Rule->ChronoDelay + 1;
    // for_each_in_rect_or_range: the SW.Range rectangle centred on the source (a range: a square around it)
    int const w = e.width, h = e.height > 0 ? e.height : 2 * e.width + 1;
    Cell const topleft(center.X - (e.height > 0 ? w / 2 : e.width), center.Y - (e.height > 0 ? h / 2 : e.width));
    int const ww = e.height > 0 ? w : 2 * e.width + 1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < ww; ++x) {
            Cell const cell(topleft.X + x, topleft.Y + y);
            if (!Map.In_Radar(cell)) continue;
            for (ObjectClass *o = Map[cell].Cell_Occupier(); o; o = o->Next) {
                if (o->Fetch_RTTI() != RTTI_BUILDING) continue;
                BuildingClass *b = (BuildingClass *)o;
                bool seen = false;
                for (int i = 0; i < m.count; ++i) if (m.items[i].building == b) seen = true;
                if (seen || b->BeingWarpedOut) continue;
                chronoport(m, e, b, center, dest);
            }
        }
    }
    if (m.count) {
        ++machine_count;
        CHLOG("ares: [%s] chronoshifts %d building(s) from %d,%d to %d,%d\n", source->Class->Name(), m.count, center.X, center.Y, dest.X, dest.Y);
    }
}

// Once a frame (SuperClass::AI): ChronoWarpStateMachine::Update.
void chrono_tick()
{
    static int last = -1;
    if (Frame == last || !machine_count) return;
    last = Frame;
    for (int k = 0; k < machine_count;) {
        Machine &m = machines[k];
        int const passed = Frame - m.start;
        if (passed == 1) {
            for (int i = 0; i < m.count; ++i)
                if (m.items[i].building && building_alive(m.items[i].building)) m.items[i].building->Mark(MARK_CHANGE);
        } else if (passed == m.duration - 1) {
            land(m);
            m.count = 0;
        } else if (passed >= m.duration) {
            if (m.owner) { m.owner->RecalcPower = true; m.owner->IsRecalcNeeded = true; m.owner->RecalcRadar = true; }
            machines[k] = machines[--machine_count];
            continue;
        }
        ++k;
    }
}
}  // namespace ares
