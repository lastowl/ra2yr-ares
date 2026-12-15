// SPDX-License-Identifier: BSD-4-Clause
// Ares's building behaviour hooks in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Building/Hooks.cpp, Hooks.Sensor.cpp, Hooks.Anims.cpp's KillOccupiers,
// Hooks.Trenches.cpp's CanBeOccupied, Ext/Building/Body.cpp UpdateSensorArray, Ext/BuildingType/Hooks.cpp,
// Ext/BuildingType/Body.cpp UpdateBuildupFrames), Copyright (c) 2008+, All Ares Contributors.
//   Sensor arrays (SensorArray=yes; Mental Omega: 8 buildings): one activation per building at a time
//     (0x455828), the deactivation removes the SensorsSight= circle it added instead of CloakRadiusInCells=
//     (0x4556E1), they switch with power, EMP and power toggling every frame (0x43FE69, 0x4549F8, 0x454B5F,
//     0x4524A3), move with a capture (0x448B70, 0x448C3E) and end with the building (0x4416A2); revealed
//     enemy buildings are redrawn (0x4557BC, 0x455923); the radial indicator shows SensorsSight= (0x4566F9).
//     [TechnoType] SensorArray.Warn= (yes): a sensed cloaked / subterranean unit is announced
//     (EVA_CloakedUnitDetected / EVA_SubterraneanUnitDetected) with its radar event; no: neither (0x70DA95).
//   [BuildingType] BuildupTime= (minutes; default [General] BuildupTime=): the buildup's frame delay
//     (0x45EAA5, 0x45F2B4, 0x465A48). Mental Omega: 28 buildings.
//   LaserFencePost=yes: the fence is rebuilt when the post's power comes back (0x43FB6D).
//   NeedsEngineer=yes buildings not yet taken by an engineer keep their Powered anims off (0x4467D6,
//     0x454BF7, 0x451A54). Mental Omega: 28 buildings.
//   A building toggled off stays off when a temporal weapon lets go of it (0x452287, 0x452393, 0x452210).
//   An EMP'd power plant gives no power (0x44E855).
//   [TechnoType] ReloadRate= (minutes; default [General] ReloadRate=): each docked aircraft on a reload pad
//     (UnitReload=yes) rearms on its own clock (0x44C844). Mental Omega: FORTRESS .4, DUST .15, BLIGHT .1,
//     LIONH .6.
//   A destroyed building of the player's (not DontScore=/Insignificant=) says its EVA.Lost= line (default
//     EVA_UnitLost; none: silent) (0x44D760).
//   An assaulter that clears a garrison kills the occupants (they no longer "kill" the assaulter, which gave
//     them the experience) (0x4586D6). Occupiers may enter a damaged (red) building unless it is TechLevel=-1
//     (0x457D58; CanBeOccupiedBy= and Bunker.Raidable= are ares_urban.cpp's).
//   Small fixes: a hospital or armory empties on Unload (0x44D8A1); an armory's trainee that is gone is not
//     promoted (0x44BB1B); infantry leaving an armory go to guard-area as from a hospital (0x444D26); a
//     missile building whose weapon has no Report= plays none (0x44D4CA); BSTATE_FULL's animation and the
//     voxel barrel's scale and offsets start set (0x45E416).
// The per-building sensor counts and toggled-off states are kept in a saved game (bldfix_save/bldfix_load).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "building.h"
#include "builtype.h"
#include "cargo.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "revent.h"
#include "shapeset.h"
#include "techno.h"
#include "techtype.h"
#include "vox.h"
#include "_convert.h"
#include "_map.h"
#include "_surface.h"
#include "_tactica.h"
#include "draw.h"
#include "goptions.h"
#include "map.h"
#include "tactical.h"
#include "ext_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

extern HouseClass *DAT_00AC1198;   // the observer's house (Antares HouseClass::Observer)

namespace ares {
namespace {
struct TypeFix {
    double buildup_time = -1.0;   // BuildupTime= (buildings)
    double reload_rate = -1.0;    // ReloadRate=
    bool sensor_warn = true;      // SensorArray.Warn=
};
ExtMap<TechnoTypeClass, TypeFix> types;

struct BuildingFix {
    int sensor_count = 0;         // Antares BuildingExt SensorArrayActiveCounter
    bool has_power = true;        // Antares BuildingExt TogglePower_HasPower
    int *dock_timers = nullptr;   // Antares BuildingExt DockReloadTimers
    int dock_count = 0;
    ~BuildingFix() { free(dock_timers); }
};
ExtMap<BuildingClass, BuildingFix> buildings;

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

bool present(CCINIClass &ini, char const *section, char const *key, char *out, int size)
{
    return ini.Get_String(section, key, "", out, size) && out[0];
}

TypeFix const *type_fix(TechnoTypeClass const *type) { return type ? types.find(type) : nullptr; }
}  // namespace

// ---- INI ----------------------------------------------------------------------------------------------

void bldfix_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    char buffer[32];
    bool building = type.Fetch_RTTI() == RTTI_BUILDINGTYPE;
    bool any = (building && present(ini, s, "BuildupTime", buffer, sizeof buffer)) ||
               present(ini, s, "ReloadRate", buffer, sizeof buffer) ||
               present(ini, s, "SensorArray.Warn", buffer, sizeof buffer);
    if (!any && !types.find(&type)) return;
    TypeFix &e = *types.find_or_make(&type);
    if (building && present(ini, s, "BuildupTime", buffer, sizeof buffer)) e.buildup_time = atof(buffer);
    if (present(ini, s, "ReloadRate", buffer, sizeof buffer)) e.reload_rate = atof(buffer);
    e.sensor_warn = ini.Get_Bool(s, "SensorArray.Warn", e.sensor_warn);
}

void bldfix_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// ---- BuildupTime (Antares BuildingTypeExt::ExtData::UpdateBuildupFrames) --------------------------------

void bldfix_buildup_frames(BuildingTypeClass const *type)
{
    if (!type || !type->BuildupData) return;
    int frames = type->IsGate ? type->GateStages + 1 : ((ShapeSet const *)type->BuildupData)->Get_Count() / 2;
    TypeFix const *e = type_fix(type);
    double buildup = e && e->buildup_time >= 0.0 ? e->buildup_time : Rule->BuildupTime;
    int duration = frames > 0 ? (int)(buildup / frames * 900.0) : 1;
    // BuildingTypeClass::Init_Anim (private): the construction state's start, count and rate.
    BuildingTypeClass::AnimControlType &anim = const_cast<BuildingTypeClass *>(type)->Anims[BSTATE_CONSTRUCTION];
    anim.Start = 0;
    anim.Count = frames;
    anim.Rate = duration;
    static int told = 0;
    if (e && e->buildup_time >= 0.0)
        say(told, 10, "BuildupTime: %s builds up in %d frames of %d ticks", type->Name(), frames, duration);
}

// ---- sensor arrays (Antares Hooks.Sensor.cpp, BuildingExt::ExtData::UpdateSensorArray) -----------------

// 0x455828: the activation runs only if the array is on and was not counted active yet.
bool bldfix_sensor_activate_ok(BuildingClass *building)
{
    if (!building->IsPowerOnline() || building->Deactivated) return false;
    BuildingFix &e = *buildings.find_or_make(building);
    bool first = !e.sensor_count++;
    static int told = 0;
    if (first) say(told, 10, "SensorArray: %s on (%d cells)", building->Class->Name(), building->Class->SensorsSight);
    return first;
}

// 0x4556E1: the deactivation runs once, over the SensorsSight= circle the activation covered.
bool bldfix_sensor_deactivate_ok(BuildingClass *building)
{
    BuildingFix *e = buildings.find(building);
    if (!e || e->sensor_count <= 0) return false;
    e->sensor_count = 0;
    static int told = 0;
    say(told, 10, "SensorArray: %s off", building->Class->Name());
    return true;
}

// 0x4557BC / 0x455923: an enemy building the array reveals or hides is drawn again.
void bldfix_sensor_cell(CellClass *cell)
{
    BuildingClass *building = cell->Cell_Building();
    if (building && building->House != PlayerPtr && building->Visual_Character(false, NULL) != VISUAL_NORMAL)
        building->IsToDisplay = true;
}

// 0x43FE69, 0x4549F8, 0x454B5F, 0x4524A3: the array follows the building's state.
void bldfix_sensor_update(BuildingClass *building)
{
    if (!building->Class->IsSensorArray) return;
    bool active = building->IsPowerOnline() && !building->Deactivated;
    BuildingFix const *e = buildings.find(building);
    bool was = e && e->sensor_count > 0;
    if (active == was) return;
    if (active) {
        building->DisguiseDetectorActivate(CELL_NONE);   // 0x455820, the game's SensorArrayActivate
    } else {
        building->SensorArrayDeactivate(CELL_NONE);      // 0x4556D0
    }
}

// 0x70DA95: TechnoClass::Update_Radar_Position, a sensed cloaked or subterranean unit.
void bldfix_sensor_announce(TechnoClass *techno, int detected)
{
    TypeFix const *e = type_fix(techno->Techno_Type_Class());
    if (!detected || (e && !e->sensor_warn)) return;
    if (detected == DETECTED_CLOAKED) VoxClass::Play("EVA_CloakedUnitDetected");
    else if (detected == DETECTED_SUBTERRANEAN) VoxClass::Play("EVA_SubterraneanUnitDetected");
    Submit_Radar_Event(RADAREVENT_ENEMY_SENSED, techno->PositionCoord.As_Cell());
    static int told = 0;
    say(told, 10, "SensorArray.Warn: %s sensed (%d)", techno->Techno_Type_Class()->Name(), detected);
}

// ---- TogglePower and temporal weapons (0x452287, 0x452393, 0x452210) ----------------------------------

void bldfix_toggle_power(BuildingClass *building, bool on)
{
    BuildingFix *e = on ? buildings.find(building) : buildings.find_or_make(building);
    if (e) e->has_power = on;
}

bool bldfix_has_power(BuildingClass *building)
{
    BuildingFix const *e = buildings.find(building);
    bool on = !e || e->has_power;
    static int told = 0;
    if (!on) say(told, 10, "TogglePower: %s stays off after the temporal weapon", building->Class->Name());
    return on;
}

// TechnoClass::Draw_Post_Render (Antares TechnoClass_DrawExtras_PowerOff 0x6F526C): a building its player
// toggled off shows POWEROFF.SHP to that player (and observers); the repair wrench moves aside for it.
bool bldfix_power_off_shown(TechnoClass const *techno)
{
    if (!techno || techno->Fetch_RTTI() != RTTI_BUILDING || !BuildingTypeClass::PowerOffShapes) return false;
    BuildingFix const *e = buildings.find((BuildingClass const *)techno);
    if (!e || e->has_power) return false;
    return techno->House == PlayerPtr || (PlayerPtr && PlayerPtr == DAT_00AC1198);
}

void bldfix_draw_power_off(TechnoClass const *techno, Rect const &clip, bool wrench)
{
    if (!bldfix_power_off_shown(techno) || Map[techno->Get_Cell()].Is_Shrouded()) return;
    Point2D pixel;
    TacticalMap->Coord_To_Pixel(techno->Render_Coord(), pixel);
    if (wrench) { pixel.X += 18; pixel.Y += 18; }
    int speed = Options.Normalize_Delay(14) / 4;
    if (speed < 2) speed = 2;
    ShapeSet const *shape = (ShapeSet const *)BuildingTypeClass::PowerOffShapes;
    int frame = shape->Get_Count() * (Frame % speed) / speed;
    Draw_Shape(*LogicalSurface, *MouseDrawer, shape, frame, pixel, clip, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA));
    static int told = 0;
    say(told, 3, "TogglePower: %s shows the power-off marker", ((BuildingClass const *)techno)->Class->Name());
}

// ---- reloading aircraft (Antares BuildingClass_MissionRepair_Reload, 0x44C844) ------------------------

// BuildingClass::Do_MISSION_REPAIR for a UnitReload= building: the mission's delay.
int bldfix_repair_reload(BuildingClass *building)
{
    BuildingFix &e = *buildings.find_or_make(building);
    int links = building->RadioLinks.Length();
    if (e.dock_count < links) {
        e.dock_timers = (int *)realloc(e.dock_timers, sizeof *e.dock_timers * links);
        for (int i = e.dock_count; i < links; ++i) e.dock_timers[i] = 0;
        e.dock_count = links;
    }
    bool keep_reloading = false;
    for (int i = 0; i < links; ++i) {
        TechnoClass *link = building->FUN_0065AD30(i);
        if (!link) continue;
        TechnoTypeClass const *ltype = link->Techno_Type_Class();
        bool done = building->Transmit_Message(RADIO_PREPARED, link) == RADIO_ROGER && link->Strength == ltype->MaxStrength;
        if (!done) {
            MissionType mission = link->Get_Mission();
            if (mission == MISSION_ENTER || building->Transmit_Message(RADIO_NEED_TO_MOVE, link) != RADIO_ROGER) continue;
            keep_reloading = true;
            if (mission != MISSION_SLEEP) {
                link->QueueMission(MISSION_SLEEP, false);
                continue;
            }
            int last = e.dock_timers[i];
            if (last > Frame) continue;
            TypeFix const *t = type_fix(ltype);
            double rate = t && t->reload_rate >= 0.0 ? t->reload_rate : Rule->ReloadRate;
            e.dock_timers[i] = Frame + (int)(rate * 900);
            if (last != Frame) continue;
            static int told = 0;
            say(told, 20, "ReloadRate: %s rearms at %s (every %d frames)", ltype->Name(), building->Class->Name(),
                (int)(rate * 900));
            done = building->Transmit_Message(RADIO_RELOAD, link) != RADIO_ROGER &&
                   building->Transmit_Message(RADIO_REPAIR, link) != RADIO_ROGER;
        }
        if (done) {
            link->Enter_Idle_Mode(false, true);
            link->Set_Mission(MISSION_GUARD);
            link->Advance_Waypoint_Path();
            e.dock_timers[i] = -1;
        }
    }
    if (keep_reloading) return 1;
    building->QueueMission(MISSION_GUARD, false);
    return 3;
}

// ---- smaller hooks ------------------------------------------------------------------------------------

// 0x44D760: BuildingClass::Death_Announcement.
void bldfix_building_lost(BuildingClass const *building)
{
    BuildingTypeClass const *type = building->Class;
    if (type->DontScore || type->IsInsignificant || building->House != PlayerPtr) return;
    char const *line = unit_lost_eva(type);
    if (!line || unit_lost_suppressed(building)) return;
    VoxClass::Play(line, -1, -1);
    static int told = 0;
    say(told, 10, "EVA.Lost: %s destroyed, %s", type->Name(), line);
}

// 0x44D8A1: BuildingExt::KickOutHospitalArmory, at the start of an unload.
void bldfix_kick_out_hospital(BuildingClass *building)
{
    if (!building->Class->IsHospital && !building->Class->IsArmory) return;
    if (FootClass *passenger = building->Cargo.Detach_Object()) building->Exit_Object(passenger, CELL_NONE);
}

// 0x457D58: BuildingClass::CanBeOccupiedBy for an Occupier=yes infantry.
bool bldfix_can_be_occupied(BuildingClass const *building, InfantryClass *infantry)
{
    int count = building->GetOccupantCount();
    bool full = count == building->Class->MaxNumberOccupants;
    bool ineligible = (building->Is_Red_HP() && building->Class->Level == -1) || infantry->IsMindControlled();
    bool neutral = building->House->Class->IsMultiplayPassive;
    bool same = building->House == infantry->House;
    if (full || ineligible || !urban_occupier_allowed(building, infantry)) return false;
    // Bunker.Raidable=: an empty one may be entered by anybody (ares_urban.cpp)
    bool ok = same || neutral || urban_raidable(building);
    static int told = 0;
    if (ok && building->Is_Red_HP()) say(told, 10, "%s may enter the damaged %s", infantry->Class->Name(), building->Class->Name());
    return ok;
}

// ---- objects gone, saved games ------------------------------------------------------------------------

void bldfix_building_removed(TechnoClass const *techno)
{
    // Runs from ~TechnoClass, where virtual calls (Fetch_RTTI) are pure: remove by address only.
    if (techno && buildings.size()) buildings.remove(static_cast<BuildingClass const *>(static_cast<void const *>(techno)));
}

// after_load (before the saved chunk is read): the per-building data starts empty. The types' BuildupTime=
// frames need no redo: BuildingTypeClass::Anims[] is saved with the type.
void bldfix_after_load() { buildings.clear(); }

int bldfix_save(SaveOut &out)
{
    int count = 0;
    buildings.each([&](BuildingClass const *, BuildingFix *e) { if (e->sensor_count || !e->has_power) ++count; });
    out.i32(count);
    buildings.each([&](BuildingClass const *b, BuildingFix *e) {
        if (!e->sensor_count && e->has_power) return;
        out.techno(b);
        out.i32(e->sensor_count);
        out.flag(e->has_power);
    });
    return count;
}

int bldfix_load(SaveIn &in)
{
    int count = in.i32(), restored = 0;
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        int sensors = in.i32();
        bool power = in.flag();
        if (!techno || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        BuildingFix &e = *buildings.find_or_make((BuildingClass *)techno);
        e.sensor_count = sensors;
        e.has_power = power;
        ++restored;
    }
    return restored;
}
}  // namespace ares
