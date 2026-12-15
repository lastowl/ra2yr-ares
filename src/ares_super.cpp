// SPDX-License-Identifier: BSD-4-Clause
// Ares's new superweapon types in the native Yuri's Revenge (ares/README.md), a first part: ported from
// Antares (vendor/antares/src/Misc/SWTypes/UnitDelivery.cpp, GenericWarhead.cpp, Ext/SWType/Body.cpp),
// Copyright (c) 2008+, All Ares Contributors.
//   Type=UnitDelivery: Deliver.Types= placed around the target (Deliver.Owner not yet);
//   Deliver.BaseNormal= (yes): no: a delivered building is no base to build off (ares_small.cpp);
//   Deliver.Buildups= (yes): a delivered building plays its buildup;
//   Type=GenericWarhead: SW.Warhead= and SW.Damage= at the target;
//   Action=Custom: the superweapon takes a target (the nuke's action; Cursor=/NoCursor= in ares_cursor.cpp);
//   any type: Money.Amount= (paid or, if negative, charged at the launch; not enough money: no launch),
//   SW.Animation= (+ SW.AnimationHeight=) at the target, SW.Deferment= (frames from the launch to the effect,
//   UnitDelivery 20 by default).
// The other Ares types (EMPulse, DropPod, Battery, ...) are recognised and launch nothing yet; the AI does not
// fire any of these (vanilla AI picks by the vanilla types).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "action.hh"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "builtype.h"
#include <math.h>
#include "weapon.h"
#include "building.h"
#include "cell.h"
#include "combat.h"
#include "house.h"
#include "houstype.h"
#include "infatype.h"
#include "map.h"
#include "object.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "unittype.h"
#include "warhead.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ext_map.h"
#include "_rules.h"
#include "rules.h"
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum AresSuper { AS_NONE, AS_UNIT_DELIVERY, AS_GENERIC_WARHEAD, AS_EMPULSE, AS_OTHER };
struct Named { char const *name; AresSuper type; };
Named const ares_types[] = {
    {"UnitDelivery", AS_UNIT_DELIVERY}, {"GenericWarhead", AS_GENERIC_WARHEAD},
    {"EMPulse", AS_EMPULSE}, {"DropPod", AS_OTHER}, {"Battery", AS_OTHER}, {"Firestorm", AS_OTHER},
    {"SonarPulse", AS_OTHER}, {"HunterSeeker", AS_OTHER}, {"Protect", AS_OTHER}, {"Reveal", AS_OTHER},
    {"EMPField", AS_OTHER}, {"Dominator", AS_OTHER}, {"Nuke", AS_OTHER}, {"ParaDrop", AS_OTHER},
    {"ChronoSphere", AS_OTHER}, {"ChronoWarp", AS_OTHER},
};
enum { DELIVER_MAX = 32 };
struct SuperExt {
    AresSuper type = AS_NONE;
    int money = 0;
    AnimTypeClass *anim = nullptr;
    int anim_height = 0;
    int deferment = -1;
    WarheadTypeClass *warhead = nullptr;
    int damage = 0;
    TechnoTypeClass const *deliver[DELIVER_MAX];
    int deliver_count = 0;
    bool deliver_buildups = true;   // Deliver.Buildups=
    bool deliver_base_normal = true;   // Deliver.BaseNormal=
    // Availability (Antares SWTypeExt::IsAvailable): SW.AllowPlayer/AllowAI, SW.RequiredHouses/ForbiddenHouses,
    // SW.AuxBuildings (one owned), SW.NegBuildings (none owned).
    bool allow_player = true, allow_ai = true;
    unsigned long long required = ~0ull, forbidden = 0;
    BuildingTypeClass const *aux[16];
    int aux_count = 0;
    BuildingTypeClass const *neg[16];
    int neg_count = 0;
    // Type=EMPulse (Antares SW_EMPulse): the launch sites fire their primary weapon on the game's pulse mission.
    int max_count = 1;                  // SW.MaxCount: cannons to fire, negative: all
    double range_max = -1.0, range_min = 0.0;   // SW.RangeMaximum/Minimum in cells; negative: the weapon's
    bool linked = false, target_self = false;  // EMPulse.Linked: one in range fires them all
    bool ball_set = false;
    AnimTypeClass *ball = nullptr;      // EMPulse.PulseBall (default PULSBALL)
    int pulse_delay = 32;               // EMPulse.PulseDelay
    BuildingTypeClass const *cannons[16];   // EMPulse.Cannons: only these, whatever they grant
    int cannon_count = 0;
};
// A cannon's own shot (several superweapons may fire at once; the game keeps one target a house).
struct PulseShot { SuperWeaponTypeClass const *type; Cell cell; };
ExtMap<BuildingClass, PulseShot> shots;
ExtMap<AbstractTypeClass, SuperExt> types;

struct Pending {
    SuperWeaponTypeClass const *type;
    HouseClass *house;
    Cell cell;
    int at;
};
enum { PENDING_MAX = 64 };
Pending pending[PENDING_MAX];
int pending_count = 0;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

TechnoTypeClass const *techno_type_named(char const *name)
{
    int i;
    if ((i = UnitTypeClass::From_Name(name)) >= 0 && i < UnitTypes.Count()) return UnitTypes[i];
    if ((i = InfantryTypeClass::From_Name(name)) >= 0 && i < InfantryTypes.Count()) return InfantryTypes[i];
    if ((i = AircraftTypeClass::From_Name(name)) >= 0 && i < AircraftTypes.Count()) return AircraftTypes[i];
    if ((i = BuildingTypeClass::From_Name(name)) >= 0 && i < BuildingTypes.Count()) return BuildingTypes[i];
    return nullptr;
}

// Antares UnitDeliveryStateMachine::PlaceUnits: each type centred on the target, moved to the nearest place
// it fits (a building: on buildable ground for its whole foundation, unless PlaceAnywhere=yes).
void deliver(SuperExt const &ext, HouseClass *house, Cell const &cell)
{
    for (int i = 0; i < ext.deliver_count; ++i) {
        TechnoTypeClass const *type = ext.deliver[i];
        ObjectClass *object = type->Create_One_Of(house);
        if (!object) continue;
        bool building = type->Fetch_RTTI() == RTTI_BUILDINGTYPE;
        int ex = 1, ey = 1;
        SpeedType speed = SPEED_TRACK;
        MZoneType zone = MZONE_NORMAL;
        bool buildable = false, anywhere = false;
        if (building) {
            BuildingTypeClass const *bt = (BuildingTypeClass const *)type;
            ex = bt->Width();
            ey = bt->Height(true);
            anywhere = bt->IsCanPlaceAnywhere;
            if (type->Speed == SPEED_FLOAT) speed = SPEED_FLOAT;
            else buildable = true;
        } else if (type->Fetch_RTTI() != RTTI_AIRCRAFTTYPE) {
            speed = type->Speed;
            zone = type->MZone;
        }
        Cell place(cell.X - ex / 2, cell.Y - ey / 2);
        if (!anywhere)
            place = Map.Nearby_Location(place, speed, -1, zone, false, Point2D(ex, ey), true, false, false, false, Cell(0, 0), false, buildable);
        // the mission before placing: a building builds up (Deliver.Buildups=yes) or guards; anything else
        // guards for a human player and hunts for the computer.
        if (building && ext.deliver_buildups) object->Assign_Mission(MISSION_CONSTRUCTION);
        else object->Assign_Mission((building || (house && house->IsHuman)) ? MISSION_GUARD : MISSION_HUNT);
        bool placed = false;
        if (place != CELL_NONE && Map.In_Radar(place)) {
            Coord at = Map[place].Cell_Coord();
            if (!building) at = Map[place].Center_Coord();
            // Deliver.BaseNormal=no: set before it is placed (Antares UnitDelivery SkipBaseNormal)
            if (building && !ext.deliver_base_normal) skip_base_normal((BuildingClass *)object);
            placed = object->Unlimbo(at, building ? DIR_N : (Dir256)((((int)place.X + (int)place.Y * 512) & 7) << 5));
        }
        if (placed && building && ext.deliver_buildups) {
            ((BuildingClass *)object)->Revealed(house);
            ((BuildingClass *)object)->IsReadyToCommence = true;
        }
        if (!placed) delete object;
        if (logging()) fprintf(stderr, "ares: delivered %s %s%s\n", type->Name(), placed ? "placed" : "refused",
            placed && building ? (ext.deliver_buildups ? " (buildup)" : " (no buildup)") : "");
    }
}

// Antares SW_GenericWarhead::Activate, the damage part (the warhead's Ares effects with the warhead keys).
void detonate(SuperExt const &ext, HouseClass *house, Cell const &cell)
{
    if (!ext.warhead) return;
    Coord coord = Map[cell].Center_Coord();
    Explosion_Damage(coord, ext.damage, NULL, ext.warhead, true, house);
    emp_detonate(ext.warhead, coord, NULL);
    if (AnimTypeClass const *anim = Combat_Anim(ext.damage, ext.warhead, Map[cell].Land_Type(), coord))
        new AnimClass(anim, coord);
    Combat_Lighting(coord, ext.damage, ext.warhead);
    if (logging()) fprintf(stderr, "ares: warhead %s %d at %d,%d\n", ext.warhead->Name(), ext.damage, cell.X, cell.Y);
}

bool grants(BuildingClass const *b, int index)
{
    if (b->FirstActiveSWIdx() == index || b->SecondActiveSWIdx() == index || building_has_super(b, index)) return true;
    for (int k = 0; k < 3; ++k) {
        BuildingTypeClass const *u = b->Upgrades[k];
        if (u && (u->SuperWeapon == index || u->SuperWeapon2 == index || building_type_has_super(u, index))) return true;
    }
    return false;
}

void pulse(SuperExt const &ext, SuperWeaponTypeClass const *type, HouseClass *house, Cell const &cell)
{
    int index = SuperWeaponTypeClass::From_Name(type->Name());
    int fired = 0;
    for (int i = 0; i < Buildings.Count(); ++i) {
        if (ext.max_count >= 0 && fired >= ext.max_count) break;
        BuildingClass *b = Buildings[i];
        if (!b || b->House != house || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || !b->IsPowerOnline()) continue;
        bool site = false;
        if (ext.cannon_count) {
            for (int c = 0; c < ext.cannon_count && !site; ++c) site = b->Class == ext.cannons[c];
        } else {
            site = b->Class->IsEMPulseCannon && grants(b, index);
        }
        if (!site) continue;
        WeaponTypeClass const *weapon = b->PrimaryWeapon;
        if (!ext.linked && !ext.target_self) {
            double max = ext.range_max >= 0.0 ? ext.range_max : (weapon ? weapon->Range / 256.0 : -1.0);
            double min = ext.range_min >= 0.0 ? ext.range_min : (weapon ? weapon->MinimumRange / 256.0 : -1.0);
            Cell center = b->Center_Coord().As_Cell();
            int dx = center.X - cell.X, dy = center.Y - cell.Y;
            double distance = sqrt((double)(dx * dx + dy * dy));
            if ((min >= 0.0 && distance < min) || (max >= 0.0 && distance > max)) continue;
        }
        ++fired;
        if (ext.target_self) {
            if (!weapon || !weapon->WarheadPtr) continue;
            Coord coord = b->Center_Coord();
            Explosion_Damage(coord, weapon->Attack, b, (WarheadTypeClass *)weapon->WarheadPtr, true, house);
            emp_detonate(weapon->WarheadPtr, coord, b);
            if (AnimTypeClass const *anim = Combat_Anim(weapon->Attack, weapon->WarheadPtr, Map[coord.As_Cell()].Land_Type(), coord))
                new AnimClass(anim, coord);
            continue;
        }
        PulseShot &shot = *shots.find_or_make(b);
        shot.type = type;
        shot.cell = cell;
        house->EMPDest = cell;
        b->QueueMission(MISSION_MISSILE, true);
    }
    if (logging()) fprintf(stderr, "ares: EMPulse %s fired %d cannon(s) at %d,%d\n", type->Name(), fired, cell.X, cell.Y);
}

void effect(SuperWeaponTypeClass const *type, HouseClass *house, Cell const &cell)
{
    SuperExt *ext = types.find(type);
    if (!ext) return;
    if (ext->type == AS_UNIT_DELIVERY) { deliver(*ext, swtypes_deliver_owner(type, house), cell); super_delivered(type, house, cell); }
    else if (ext->type == AS_GENERIC_WARHEAD) detonate(*ext, house, cell);
    else if (ext->type == AS_EMPULSE) pulse(*ext, type, house, cell);
    else if (ext->type == AS_OTHER) { if (!swtypes_effect(type, house, cell)) hunter_launch(type, house); }
}
}  // namespace

unsigned long long house_bits(char *text)
{
    unsigned long long bits = 0;
    for (char *name = strtok(text, ", \t"); name; name = strtok(NULL, ", \t")) {
        int i = HouseTypeClass::From_Name(name);
        if (i >= 0 && i < 64) bits |= 1ull << i;
    }
    return bits;
}

int building_list(char *text, BuildingTypeClass const **list, int max)
{
    int count = 0;
    for (char *name = strtok(text, ", \t"); name && count < max; name = strtok(NULL, ", \t")) {
        int i = BuildingTypeClass::From_Name(name);
        if (i >= 0 && i < BuildingTypes.Count()) list[count++] = BuildingTypes[i];
    }
    return count;
}

// SuperWeaponTypeClass::Read_INI's end (Antares SWTypeExt::LoadFromINIFile).
void super_read_type(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[512];
    SuperExt &ext = *types.find_or_make(&type);
    if (ini.Get_String(section, "Type", "", text, sizeof text) && text[0]) {
        for (unsigned i = 0; i < sizeof ares_types / sizeof *ares_types; ++i)
            if (!strcmpi(text, ares_types[i].name) && type.Type == SUPER_NONE) ext.type = ares_types[i].type;
    }
    if (ini.Get_String(section, "Action", "", text, sizeof text) && !strcmpi(text, "Custom"))
        type.Action = ACTION_NUKE_BOMB;
    ext.money = ini.Get_Int(section, "Money.Amount", ext.money);
    if (ini.Get_String(section, "SW.Animation", "", text, sizeof text) && text[0])
        ext.anim = AnimTypeClass::Find_Or_Make(text);
    ext.anim_height = ini.Get_Int(section, "SW.AnimationHeight", ext.anim_height);
    ext.deferment = ini.Get_Int(section, "SW.Deferment", ext.deferment);
    if (ini.Get_String(section, "SW.Warhead", "", text, sizeof text) && text[0])
        ext.warhead = WarheadTypeClass::Find_Or_Make(text);
    ext.damage = ini.Get_Int(section, "SW.Damage", ext.damage);
    ext.allow_player = ini.Get_Bool(section, "SW.AllowPlayer", ext.allow_player);
    ext.allow_ai = ini.Get_Bool(section, "SW.AllowAI", ext.allow_ai);
    if (ini.Get_String(section, "SW.RequiredHouses", "", text, sizeof text) && text[0]) ext.required = house_bits(text);
    if (ini.Get_String(section, "SW.ForbiddenHouses", "", text, sizeof text) && text[0]) ext.forbidden = house_bits(text);
    if (ini.Get_String(section, "SW.AuxBuildings", "", text, sizeof text) && text[0]) ext.aux_count = building_list(text, ext.aux, 16);
    if (ini.Get_String(section, "SW.NegBuildings", "", text, sizeof text) && text[0]) ext.neg_count = building_list(text, ext.neg, 16);
    ext.max_count = ini.Get_Int(section, "SW.MaxCount", ext.max_count);
    ext.range_max = ini.Get_Float(section, "SW.RangeMaximum", ext.range_max);
    ext.range_min = ini.Get_Float(section, "SW.RangeMinimum", ext.range_min);
    ext.linked = ini.Get_Bool(section, "EMPulse.Linked", ext.linked);
    ext.target_self = ini.Get_Bool(section, "EMPulse.TargetSelf", ext.target_self);
    if (ext.target_self) type.Action = ACTION_NONE;
    ext.pulse_delay = ini.Get_Int(section, "EMPulse.PulseDelay", ext.pulse_delay);
    if (ini.Get_String(section, "EMPulse.PulseBall", "", text, sizeof text) && text[0]) {
        ext.ball_set = true;
        ext.ball = strcmpi(text, "none") ? AnimTypeClass::Find_Or_Make(text) : nullptr;
    }
    if (ini.Get_String(section, "EMPulse.Cannons", "", text, sizeof text) && text[0]) ext.cannon_count = building_list(text, ext.cannons, 16);
    ext.deliver_buildups = ini.Get_Bool(section, "Deliver.Buildups", ext.deliver_buildups);
    ext.deliver_base_normal = ini.Get_Bool(section, "Deliver.BaseNormal", ext.deliver_base_normal);
    if (ini.Get_String(section, "Deliver.Types", "", text, sizeof text) && text[0]) {
        ext.deliver_count = 0;
        for (char *name = strtok(text, ", \t"); name && ext.deliver_count < DELIVER_MAX; name = strtok(NULL, ", \t"))
            if (*name) {
                if (TechnoTypeClass const *t = techno_type_named(name)) ext.deliver[ext.deliver_count++] = t;
                else if (logging()) fprintf(stderr, "ares: [%s] Deliver.Types: no type %s\n", section, name);
            }
    }
    super_ai_read_type(type, ini);
    cursor_read_super(type, ini);
    supermsg_read_type(type, ini, ext.type != AS_NONE);
    hunter_read_super(type, ini);
    swtypes_read_super(type, ini);
    house_read_super(type, ini);
    cameo_read_super(type, ini);
    firestorm_read_super(type, ini);
    chronosphere_read_super(type, ini);
    buildings_read_super(type, ini);
}

void super_type_removed(AbstractTypeClass const *type) { types.remove(type); supermsg_type_removed(type); hunter_super_removed(type); cursor_super_removed(type); super_ai_type_removed(type); swtypes_super_removed(type); firestorm_super_removed(type); chronosphere_type_removed(type); buildings_type_removed(type); house_super_removed(type); }

// BuildingClass::Do_MISSION_MISSILE's pulse cannon (Antares BuildingClass_Mi_Missile_GenericSW): the cannon's own
// target, set again each step.
void pulse_target(BuildingClass *building)
{
    if (PulseShot const *shot = shots.find(building)) building->House->EMPDest = shot->cell;
}

// Its pulse ball (Antares BuildingClass_Mi_Missile_Pulsball): EMPulse.PulseBall, EMPulse.PulseDelay.
void pulse_ball(BuildingClass const *building, AnimTypeClass const *&ball, int &delay)
{
    PulseShot const *shot = shots.find(building);
    if (!shot) return;
    SuperExt const *ext = types.find(shot->type);
    if (!ext) return;
    if (ext->ball_set) ball = ext->ball;
    delay = ext->pulse_delay;
}

void pulse_done(BuildingClass const *building) { shots.remove(building); }

// HouseClass::Update_Present_Super_Weapons and AISupers: whether the house may have superweapon index at all.
bool super_available(HouseClass const *house, int index)
{
    if (!house || index < 0 || index >= SuperWeaponTypes.Count()) return true;
    if (!super_can_shoot(house, SuperWeaponTypes[index])) return false;
    SuperExt const *ext = types.find(SuperWeaponTypes[index]);
    if (!ext) return true;
    if (house->IsHuman ? !ext->allow_player : !ext->allow_ai) return false;
    int country = house->Class ? HouseTypes.ID(house->Class) : -1;
    if (country >= 0 && country < 64) {
        unsigned long long bit = 1ull << country;
        if (!(ext->required & bit) || (ext->forbidden & bit)) return false;
    }
    if (ext->aux_count) {
        bool any = false;
        for (int i = 0; i < ext->aux_count && !any; ++i) any = house->ABQuantity.Value(ext->aux[i]->HeapID) > 0;
        if (!any) return false;
    }
    for (int i = 0; i < ext->neg_count; ++i) if (house->ABQuantity.Value(ext->neg[i]->HeapID) > 0) return false;
    return true;
}

// SuperClass::Discharged, before the launch: Money.Amount (Antares SWTypeExt::Launch); false: not enough money.
bool super_pay(SuperClass &super)
{
    SuperExt *ext = types.find(super.Class);
    if (!ext || !ext->money) return true;
    if (ext->money < 0 && super.House->Available_Money() < -ext->money) return false;
    if (ext->money < 0) super.House->Spend_Money(-ext->money);
    else super.House->Refund_Money(ext->money);
    return true;
}

// SW.AnimationHeight (the Chronosphere's warp animations, ares_chronosphere.cpp chrono_blasts).
int super_anim_height(SuperWeaponTypeClass const *type)
{
    SuperExt const *ext = type ? types.find(type) : nullptr;
    return ext ? ext->anim_height : 0;
}

// SuperClass::CreateChronoAnim: a ChronoSphere's placement marker (Antares SW_ChronoSphere::GetAnim, SW.Animation,
// default [General] ChronoPlacement).
AnimTypeClass const *super_chrono_anim(SuperWeaponTypeClass const *type)
{
    SuperExt const *ext = type ? types.find(type) : nullptr;
    return ext && ext->anim ? ext->anim : Rule->ChronoPlacement;
}

// SuperClass::Launch's start: true when Ares launched it (the new types); the animation for any type.
bool super_launch(SuperClass &super, Cell const &cell, bool)
{
    SuperExt *ext = types.find(super.Class);
    if (!ext) return false;
    // Antares SW_ChronoSphere / SW_ChronoWarp Flags(): NoAnim. A ChronoSphere's SW.Animation is its placement marker
    // instead (super_chrono_anim, SuperClass::CreateChronoAnim), which the warp clears; MO's Chronolift sets
    // SW.Animation=CHRONOLF, a looping anim that played here forever over the moved building.
    bool const chrono = super.Class->Type == SUPER_CHRONO_SPHERE || super.Class->Type == SUPER_CHRONO_WARP;
    if (ext->anim && cell != CELL_NONE && !chrono) {
        Coord coord = Map[cell].Center_Coord();
        coord.Z += ext->anim_height;
        AnimClass *anim = new AnimClass(ext->anim, coord);
        if (anim && !super_anim_visible(super.Class, super.House)) anim->Invisible = true;
    }
    if (ext->type == AS_NONE) return false;
    if (logging()) fprintf(stderr, "ares: [%s] launched at %d,%d\n", super.Class->Name(), cell.X, cell.Y);
    int defer = ext->deferment >= 0 ? ext->deferment : ext->type == AS_UNIT_DELIVERY ? 20 : 0;
    if (defer <= 0) {
        effect(super.Class, super.House, cell);
    } else if (pending_count < PENDING_MAX) {
        Pending &p = pending[pending_count++];
        p.type = super.Class;
        p.house = super.House;
        p.cell = cell;
        p.at = Frame + defer;
    }
    return true;
}

// Each game frame (SuperClass::AI is called for each house's superweapons; once a frame here): the deferred
// effects that are due.
void super_tick()
{
    static int last = -1;
    if (Frame == last) return;
    last = Frame;
    for (int i = 0; i < pending_count;) {
        if (Frame >= pending[i].at) {
            Pending p = pending[i];
            pending[i] = pending[--pending_count];
            effect(p.type, p.house, p.cell);
        } else {
            ++i;
        }
    }
}

// A new game or a loaded one: nothing deferred carries over (super_load puts back what a save has).
void super_clear() { pending_count = 0; super_ai_clear(); swtypes_clear(); firestorm_clear(); chronosphere_clear(); trigger_clear(); }

// ---- the saved game (ares_save.cpp): the deferred effects (SW.Deferment, UnitDelivery) and the pulse cannons'
// own targets.

int super_save(SaveOut &out)
{
    out.i32(pending_count);
    for (int i = 0; i < pending_count; ++i) {
        out.type(ST_SUPER, pending[i].type);
        out.house(pending[i].house);
        out.cell(pending[i].cell);
        out.i32(pending[i].at);
    }
    int count = 0;
    shots.each([&](BuildingClass const *, PulseShot *) { ++count; });
    out.i32(count);
    shots.each([&](BuildingClass const *building, PulseShot *shot) {
        out.techno((TechnoClass const *)building);
        out.type(ST_SUPER, shot->type);
        out.cell(shot->cell);
    });
    return pending_count + count;
}

int super_load(SaveIn &in)
{
    int restored = 0;
    pending_count = 0;
    int count = in.i32();
    for (int i = 0; i < count && in.ok; ++i) {
        Pending p;
        p.type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
        p.house = in.house();
        p.cell = in.cell();
        p.at = in.i32();
        if (!p.type || !p.house || !in.ok || pending_count >= PENDING_MAX) continue;
        pending[pending_count++] = p;
        ++restored;
        if (logging()) fprintf(stderr, "ares: [%s] deferred effect at %d,%d due in %d frames again\n", p.type->Name(), p.cell.X, p.cell.Y, p.at - (int)Frame);
    }
    count = in.i32();
    for (int i = 0; i < count && in.ok; ++i) {
        TechnoClass *techno = in.techno();
        SuperWeaponTypeClass const *type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
        Cell cell = in.cell();
        if (!techno || !type || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        PulseShot &shot = *shots.find_or_make((BuildingClass const *)techno);
        shot.type = type;
        shot.cell = cell;
        ++restored;
    }
    return restored;
}
}  // namespace ares
