// SPDX-License-Identifier: BSD-4-Clause
// Ares's Firestorm in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/SWTypes/Firewall.cpp/.h, Ext/Building/Hooks.Firewall.cpp, Ext/Building/Body.cpp
// GetFirewallFlags/IsActiveFirestormWall/buildLines/UpdateFirewall/UpdateFirewallLinks/ImmolateVictim(s),
// Ext/House/Body.cpp SetFirestormState/UpdateAnyFirestormActive, Ext/House/Hooks.Firewall.cpp,
// Ext/Bullet/Hooks.cpp BulletClass_SetMovement_Obstacle/BulletClass_Update_Ranged, Ext/Side/Hooks.cpp
// HouseClass_Update_BuildConst, Ext/Rules/Body.cpp), Copyright (c) 2008+, All Ares Contributors.
//   [BuildingType] Firestorm.Wall=yes: the building is a firestorm wall. It sets the game's own
//     BuildingTypeClass::IsFirestormWall, which the game still checks wherever Ares hooks the same test with
//     its own flag (passability of the cell, infantry/unit Can_Enter_Cell, Shape_Number, Can_Demolish, the
//     placement preview and MapClass::Firestorm_On_Path); the rest Ares adds is here.
//   [SuperWeapon] Type=Firestorm: a charge-drain superweapon (UseChargeDrain forced on, Action forced to
//     none) that turns its owner's firestorm walls on while it drains (Ares SW_Firewall).
//   [AudioVisual] FirestormActiveAnim= (default GAFSDF_A if it exists), FirestormIdleAnim= (FSIDLE),
//     FirestormGroundAnim= (FSGRND), FirestormAirAnim= (FSAIR); [CombatDamage] FirestormWarhead= (default
//     [CombatDamage] C4Warhead); [General] DamageToFirestormDamageCoefficient= (0.0): damage an active wall
//     takes shortens its superweapon's remaining drain by damage * coefficient.
// An active wall (owner's FirestormDefenseActivated) blocks movement, destroys a foot standing on it with
// FirestormWarhead (IgnoresFirestorm=yes types are spared by the wall's own sweep), stops enemy projectiles
// that cross it (the projectile's IgnoresFirestorm=yes passes), takes no damage and shows no health bar.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "map.h"
#include "object.h"
#include "objtype.h"
#include "scenario.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
ExtMap<AbstractTypeClass, bool> fs_supers;    // SuperWeaponTypes of Type=Firestorm
bool any_active = false;                      // HouseExt::IsAnyFirestormActive

// RulesExt (names resolved when used: the anims may be listed after [General] is read).
char active_anim[32] = "GAFSDF_A", idle_anim[32] = "FSIDLE", ground_anim[32] = "FSGRND", air_anim[32] = "FSAIR";
WarheadTypeClass *fs_warhead = nullptr;       // null: C4Warhead
double damage_coefficient = 0.0;

int logged = 0;
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 40; }
#define FSLOG(...) do { if (logging()) { ++logged; fprintf(stderr, __VA_ARGS__); } } while (0)

bool is_none(char const *text) { return !strcasecmp(text, "none") || !strcasecmp(text, "<none>"); }

// Valueable<AnimTypeClass*>::Read: an empty value leaves the default, none clears it.
void read_anim(CCINIClass &ini, char const *section, char const *key, char (&name)[32])
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return;
    if (is_none(text)) name[0] = 0;
    else { strncpy(name, text, sizeof name - 1); name[sizeof name - 1] = 0; }
}

AnimTypeClass const *anim_named(char const *name)
{
    if (!name[0]) return nullptr;
    int i = AnimTypeClass::From_Name(name);
    return (i >= 0 && i < AnimTypes.Count()) ? AnimTypes[i] : nullptr;
}

bool is_wall(BuildingClass const *b) { return b && b->Class && b->Class->IsFirestormWall; }

// BuildingExt::GetFirewallFlags: the four straight neighbours that are the same owner's live walls.
unsigned wall_flags(BuildingClass *b)
{
    CellClass &cell = Map[b->Get_Cell()];
    unsigned flags = 0;
    for (int direction = 0; direction < 8; direction += 2) {
        BuildingClass *n = cell.Adjacent_Cell(FacingType(direction)).Cell_Building();
        if (n && is_wall(n) && n->House == b->House && !n->IsInLimbo && n->IsActive) flags |= 1u << (direction >> 1);
    }
    return flags;
}

bool straight(unsigned connections) { return connections == 5 || connections == 10; }

SuperClass *firestorm_super(HouseClass *house)
{
    if (!house) return nullptr;
    for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
        SuperClass *s = house->SuperWeapon[i];
        if (s && s->Class && fs_supers.find(s->Class)) return s;
    }
    return nullptr;
}

// BuildingExt::ExtData::ImmolateVictim.
bool immolate(BuildingClass *wall, ObjectClass *victim, bool destroy)
{
    if (!victim || victim->Strength <= 0) return false;
    if (destroy) {
        WarheadTypeClass const *warhead = fs_warhead ? fs_warhead : Rule->C4Warhead;
        int damage = victim->Strength;
        FSLOG("ares: firestorm wall %s burns %s\n", wall ? wall->Class->Name() : "?", victim->Class_Of() ? victim->Class_Of()->Name() : "?");
        victim->Take_Damage(damage, 0, warhead, NULL, true, true, wall ? wall->House : NULL);
    }
    if (AnimTypeClass const *type = anim_named(victim->Get_Height() < 100 ? ground_anim : air_anim))
        new AnimClass(type, victim->Center_Coord(), 0, 1, ShapeFlags_Type(0x600), -10, false);
    return true;
}

// BuildingExt::ExtData::ImmolateVictims: every foot on the wall's cell but the IgnoresFirestorm ones.
void immolate_all(BuildingClass *b)
{
    ObjectClass *object = Map[b->Get_Cell()].Cell_Occupier();
    while (object) {
        ObjectClass *next = object->Next;
        if (object->Is_Foot() && object->Class_Of() && !object->Class_Of()->IsIgnoresFirestorm) immolate(b, object, true);
        object = next;
    }
}

// BuildingExt::ExtData::UpdateFirewall.
void update_wall(BuildingClass *b, bool changed)
{
    if (!is_wall(b)) return;
    bool const active = b->House && b->House->FirestormDefenseActivated;
    if (!changed) {
        // only the idle anim
        AnimClass *&anim = b->Anims[BANIM_SPECIAL_TWO];
        unsigned const connections = b->FirestormWallFrame & 0xF;
        if (active && (Frame & 7) && !anim && !straight(connections) && Scen->RandomNumber(0, 15) == 0) {
            if (AnimTypeClass const *type = anim_named(idle_anim)) {
                Coord coord = b->Center_Coord() - Coord(740, 740, 0);
                anim = new AnimClass(type, coord, 0, 1, ShapeFlags_Type(0x604), -10, false);
                anim->IsBuildingAnim = true;
            }
        }
    } else {
        // the frame, the cell's passability and the active anim
        int const frame = (int)wall_flags(b) + (active ? 32 : 0);
        if (b->FirestormWallFrame != frame) {
            b->FirestormWallFrame = frame;
            Map[b->Get_Cell()].Recalc_Attributes(-1);
            b->Mark(MARK_CHANGE);
        }
        AnimClass *&anim = b->Anims[BANIM_SPECIAL_ONE];
        unsigned const connections = frame & 0xF;
        if (active && !straight(connections) && !anim) {
            if (AnimTypeClass const *type = anim_named(active_anim)) {
                Coord coord = b->Center_Coord() - Coord(128, 128, 0);
                anim = new AnimClass(type, coord, 1, 0, ShapeFlags_Type(0x600), -10, false);
                anim->IsFogged = b->IsFogged;
                anim->IsBuildingAnim = true;
            }
        } else if (anim) {
            delete anim;
            anim = nullptr;
        }
    }
    if (active) immolate_all(b);
}
}  // namespace

// ---- reading (dispatch: ares_techtype.cpp techno_type_read_ini, ares_super.cpp super_read_type, RulesClass)

void firestorm_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char const *section = type.Name();
    if (!ini.Is_Present(section, "Firestorm.Wall")) return;
    BuildingTypeClass &b = (BuildingTypeClass &)const_cast<TechnoTypeClass &>(type);
    b.IsFirestormWall = ini.Get_Bool(section, "Firestorm.Wall", false);
}

void firestorm_read_super(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char text[64];
    if (!ini.Get_String(type.Name(), "Type", "", text, sizeof text) || !text[0]) return;
    if (strcasecmp(text, "Firestorm") || type.Type != SUPER_NONE) { fs_supers.remove(&type); return; }
    *fs_supers.find_or_make(&type) = true;
    // SW_Firewall::LoadFromINI
    type.Action = ACTION_NONE;
    type.UseChargeDrain = true;
}

void firestorm_super_removed(AbstractTypeClass const *type) { fs_supers.remove(type); }

void firestorm_read_rules(CCINIClass &ini)
{
    // RulesClass::Objects runs for the rules and again for a map: a key the map leaves out keeps its value
    read_anim(ini, "AudioVisual", "FirestormActiveAnim", active_anim);
    read_anim(ini, "AudioVisual", "FirestormIdleAnim", idle_anim);
    read_anim(ini, "AudioVisual", "FirestormGroundAnim", ground_anim);
    read_anim(ini, "AudioVisual", "FirestormAirAnim", air_anim);
    char text[64];
    if (ini.Get_String("CombatDamage", "FirestormWarhead", "", text, sizeof text) && text[0])
        fs_warhead = is_none(text) ? nullptr : WarheadTypeClass::Find_Or_Make(text);
    damage_coefficient = ini.Get_Float("General", "DamageToFirestormDamageCoefficient", damage_coefficient);
}

// A new game (from the rules read) or a loaded one: the rule values again, and whether any house's
// firestorm is on (a saved game keeps HouseClass::FirestormDefenseActivated and the walls' frames).
void firestorm_after_load()
{
    strcpy(active_anim, "GAFSDF_A"); strcpy(idle_anim, "FSIDLE"); strcpy(ground_anim, "FSGRND"); strcpy(air_anim, "FSAIR");
    fs_warhead = nullptr;
    damage_coefficient = 0.0;
    if (RuleINI) firestorm_read_rules(*RuleINI);
    any_active = false;
    for (int i = 0; i < Houses.Count(); ++i) if (Houses[i] && Houses[i]->FirestormDefenseActivated) any_active = true;
}

// A new game (super_clear, from RulesClass::Objects): no house's firestorm is on yet.
void firestorm_clear() { any_active = false; }

// ---- the house's state

// HouseExt::ExtData::SetFirestormState.
void firestorm_set_state(HouseClass *house, bool active)
{
    if (!house || house->FirestormDefenseActivated == active) return;
    house->FirestormDefenseActivated = active;
    // HouseExt::UpdateAnyFirestormActive
    any_active = active;
    if (!active) for (int i = 0; i < Houses.Count(); ++i) if (Houses[i] && Houses[i]->FirestormDefenseActivated) { any_active = true; break; }

    DynamicVectorClass<Cell> cells;
    int walls = 0;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass *b = house->Buildings[i];
        if (!is_wall(b)) continue;
        update_wall(b, true);
        cells.Add(b->Get_Cell());
        ++walls;
    }
    Map.Zone_Reset();                    // MapClass::Update_Pathfinding_1 (0x56C510)
    Map.Recalc_Cells_In_List(cells);     // MapClass::Update_Pathfinding_2 (0x586990)
    FSLOG("ares: firestorm %s for %s (%d walls)\n", active ? "on" : "off", house->Class ? ((AbstractTypeClass const *)house->Class)->Name() : "?", walls);
}

// swtypes_effect (SW_Firewall::Activate): a Type=Firestorm superweapon launched.
bool firestorm_effect(SuperWeaponTypeClass const *type, HouseClass *house)
{
    if (!type || !fs_supers.find(type)) return false;
    firestorm_set_state(house, true);
    if (house && house == PlayerPtr) house->IsRecalcNeeded = true;
    return true;
}

// SW_Firewall::Deactivate: SuperClass::Discharged switching the drain off, SuperClass::AI when the drain ran
// out (0x6CBD86), SuperClass::Lose (0x6CB7B0).
void firestorm_super_deactivated(SuperClass &super)
{
    swtypes_battery_off(super);
    if (!super.Class || !fs_supers.find(super.Class)) return;
    firestorm_set_state(super.House, false);
    if (super.House && super.House == PlayerPtr) super.House->IsRecalcNeeded = true;
}

// ---- the walls

bool firestorm_is_wall(TechnoClass const *techno)
{
    return techno && techno->Fetch_RTTI() == RTTI_BUILDING && is_wall((BuildingClass const *)techno);
}

// BuildingExt::IsActiveFirestormWall.
bool firestorm_active_wall(BuildingClass const *b, HouseClass const *ignore)
{
    if (!any_active || !b || b->House == ignore) return false;
    if (b->IsInLimbo || !b->IsActive) return false;
    return b->House && b->House->FirestormDefenseActivated && is_wall(b);
}

// BuildingClass::AI (0x440378): the idle anim and the wall's own sweep.
void firestorm_building_ai(BuildingClass *b) { if (is_wall(b)) update_wall(b, false); }

// BuildingClass::Unlimbo (0x440D01) and Limbo (0x445DF4): BuildingExt::ExtData::UpdateFirewallLinks.
void firestorm_wall_links(BuildingClass *b)
{
    if (!is_wall(b)) return;
    if (!b->IsInLimbo && b->IsActive) update_wall(b, true);
    CellClass &cell = Map[b->Get_Cell()];
    for (int i = 0; i < 8; i += 2) {
        BuildingClass *n = cell.Adjacent_Cell(FacingType(i)).Cell_Building();
        if (n && n != b) update_wall(n, true);
    }
}

// BuildingClass::Take_Damage (0x4423E7): an active wall takes no damage; the damage shortens its owner's
// firestorm drain instead. True: no damage.
bool firestorm_absorb_damage(BuildingClass *b, int damage)
{
    if (!firestorm_active_wall(b, nullptr)) return false;
    int const amount = (int)(damage * damage_coefficient);
    if (amount > 0) {
        if (SuperClass *super = firestorm_super(b->House)) {
            int left = super->Control.Value();
            super->Control = left - amount > 0 ? left - amount : 0;
        }
    }
    return true;
}

// FootClass::AI (0x4DA53E): a foot on an active wall burns (no IgnoresFirestorm check here, as in Ares).
void firestorm_foot_ai(FootClass *foot)
{
    if (!foot || !foot->IsActive || !any_active) return;
    BuildingClass *b = Map[foot->Get_Cell()].Cell_Building();
    if (b && firestorm_active_wall(b, nullptr)) immolate(b, foot, true);
}

// HouseClass placement (0x4FB257) and BuildingClass::Exit_Object (0x445355): BuildingExt::buildLines for a
// firestorm wall (the game's Place_Firestorm_Wall in its place): a new wall links to the nearest wall of the
// same or an allied house in each straight direction within GuardRange, the cells between filled.
void firestorm_build_lines(BuildingClass *wall, Cell const &center, HouseClass *owner)
{
    if (!is_wall(wall) || !owner) return;
    BuildingTypeClass *type = wall->Class;
    int const max_distance = type->ThreatRange / 256;
    static Cell const offsets[4] = {Cell(0, -1), Cell(1, 0), Cell(0, 1), Cell(-1, 0)};   // N E S W
    int placed = 0;
    for (int d = 0; d < 4; ++d) {
        int link = 0;
        Cell check = center;
        for (int distance = 1; distance <= max_distance; ++distance) {
            check = Cell(check.X + offsets[d].X, check.Y + offsets[d].Y);
            if (!Map.In_Radar(check)) break;
            CellClass &cell = Map[check];
            if (BuildingClass *other = cell.Cell_Building()) {
                // canLinkTo: same or allied owner, both walls
                if ((other->House == wall->House || wall->House->Is_Ally(other->House)) && is_wall(other)) link = distance - 1;
                break;
            }
            if (!cell.Is_Clear_To_Build(type->Speed, type, owner)) break;
        }
        Cell at = center;
        for (int distance = 1; distance <= link; ++distance) {
            at = Cell(at.X + offsets[d].X, at.Y + offsets[d].Y);
            ObjectClass *object = type->Create_One_Of(owner);
            if (!object || object->Fetch_RTTI() != RTTI_BUILDING) { if (object) delete object; continue; }
            BuildingClass *piece = (BuildingClass *)object;
            ++ScenarioInit;   // even where the normal rules would refuse (under units)
            bool const put = piece->Unlimbo(Coord(at), DIR_N);
            --ScenarioInit;
            if (put) {
                piece->QueueMission(MISSION_CONSTRUCTION, false);
                piece->Revealed(owner);
                piece->IsReadyToCommence = true;
                ++placed;
            } else {
                delete piece;
            }
        }
    }
    if (placed) FSLOG("ares: firestorm wall %s linked: %d pieces from %d,%d\n", type->Name(), placed, center.X, center.Y);
}

// ---- projectiles

// BulletClass::AI after the move (0x467B94; payback: the bullet's firer): an enemy active wall on the projectile's new cell stops it.
// True: the projectile is gone.
bool firestorm_bullet_blocked(BulletClass *bullet, TechnoClass *payback)
{
    if (!any_active || !bullet || !bullet->Class || bullet->Class->IsIgnoresFirestorm) return false;
    BuildingClass *b = Map[bullet->PositionCoord].Cell_Building();
    HouseClass const *owner = payback ? payback->House : nullptr;
    if (!b || !firestorm_active_wall(b, owner)) return false;
    FSLOG("ares: firestorm wall %s stops a %s\n", b->Class->Name(), bullet->Class->Name());
    immolate(b, bullet, false);
    bullet->Delete_Me();
    return true;
}

// BulletClass::Unlimbo's invisible projectile (0x4688BD): it stopped on an active wall (the game's
// Firestorm_On_Path); Ares burns it there and removes it.
void firestorm_bullet_stopped(BulletClass *bullet, Coord const &at)
{
    if (!bullet) return;
    BuildingClass *b = Map[at].Cell_Building();
    FSLOG("ares: firestorm wall stops an instant %s\n", bullet->Class ? bullet->Class->Name() : "?");
    immolate(b, bullet, false);
    bullet->Delete_Me();
}

// TechnoClass::Fire_At (0x6FF008 / 0x6FF860): a shot whose path crosses an enemy active wall is aimed at the
// wall, and the shooter drops its target.
void firestorm_fire_redirect(BulletClass *bullet, TechnoClass *firer, Coord const &from, Coord const &to)
{
    if (!any_active || !bullet || !bullet->Class || bullet->Class->IsIgnoresFirestorm || !firer) return;
    HouseClass *owner = firer->House;
    if (from == to) return;
    // MapClass::FindFirstFirestorm (0x5880A0, Ares's): the cells from the source to the target in sequence
    Cell const a = from.As_Cell(), b = to.As_Cell();
    int x = a.X, y = a.Y;
    int const dx = abs(b.X - a.X), dy = -abs(b.Y - a.Y);
    int const sx = a.X < b.X ? 1 : -1, sy = a.Y < b.Y ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        Cell const c(x, y);
        if (Map.In_Radar(c)) {
            BuildingClass *wall = Map[c].Cell_Building();
            if (wall && firestorm_active_wall(wall, owner)) {
                bullet->TarCom = Map[c].Cell_Occupier();
                firer->ShouldLoseTargetNow = true;
                FSLOG("ares: firestorm wall at %d,%d takes the shot of %s\n", x, y, firer->Techno_Type_Class()->Name());
                return;
            }
        }
        if (x == b.X && y == b.Y) break;
        int const e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
    }
}
// The index of the house's Type=Firestorm superweapon in its list, -1 for none (Antares
// HouseClass::FindSuperWeaponIndex(SW_Firewall::FirewallType), the trigger actions Activate/DeactivateFirestorm).
int firestorm_super_index(HouseClass *house)
{
    if (!house) return -1;
    for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
        SuperClass *s = house->SuperWeapon[i];
        if (s && s->Class && fs_supers.find(s->Class)) return i;
    }
    return -1;
}
}  // namespace ares
