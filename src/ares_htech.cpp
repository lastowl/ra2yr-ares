// SPDX-License-Identifier: BSD-4-Clause
// Ares's techno hooks for cloaking, alpha lights, spotlights, deactivated objects and healers in the
// native Yuri's Revenge (ares/README.md): ported from Antares (vendor/antares/src/Ext/Techno/Hooks.Cloak.cpp,
// Hooks.Alpha.cpp, Hooks.Spotlights.cpp, Hooks.Deactivated.cpp, Hooks.HealTarget.cpp, Ext/Techno/Body.cpp
// IsCloakable/CloakAllowed/CloakDisallowed/CanSelfCloakNow/IsPowered/AlphaFrame/DrawVisualFX/GetBombOverObject,
// Ext/TechnoType/Body.cpp, Ext/Rules/Body.cpp), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] CloakSound=<sound>   played on cloaking (default [AudioVisual] CloakSound=; none: silent).
//   [TechnoType] Cloakable.Allowed=no the object never cloaks, not even under a cloak generator.
//   [TechnoType] Cloakable.Powered=yes a building cloaks itself only while powered.
//   [TechnoType] Cloakable.Deployed=yes infantry cloaks itself only while deployed.
//   [General] CloakHeight=<leptons>   cloak generators do not hide objects above this (default HoverHeight).
//   [AudioVisual] DeactivateDimEMP= (0.8), DeactivateDimPowered= (0.5), DeactivateDimOperator= (0.65):
//                                     how much a vehicle under EMP / without its power / without operator darkens.
// Behaviour without keys (Ares's rewrites):
//   - cloaking: Ares's IsCloakable/CloakAllowed/CloakDisallowed replace the game's three cloak tests
//     (paralysed, deactivated, driverless, parachuting or EMP'd objects do not cloak; hover units are hidden by cloak
//     generators up to CloakHeight; CloakStop uses the locomotor's Is_Moving, not Is_Moving_Now);
//   - a sensed submerged unit shows its health bar; a parasite stays on its victim when the victim cloaks;
//   - AlphaImage lights follow moving objects and animations, go out while the object is in limbo, deactivated
//     or an unpowered building, are hidden for cloaked or disguised technos, and use the frame for the
//     techno's facing; none are drawn in tile redraws at low frame rates;
//   - a spotlight is not drawn while its owner is cloaked, deactivated, warped out or underground, and it
//     stays with an owner that only cloaks;
//   - deactivated objects take no orders (allies can still be selected, the own bomb detonated), do not
//     panic or scatter, unloaded deactivated passengers stay where they are put, units spark only while
//     unpowered, vehicles dim by DeactivateDim*; Reactivate does nothing under EMP or without power;
//     (de)activation sounds are silent while the scenario sets up;
//   - healers (negative damage) heal any damaged techno their weapon allows: infantry no longer only
//     infantry, vehicles no longer only vehicles; the threat scan for healers covers all allied kinds; a
//     computer player's healer keeps allied targets and drops enemy ones (others: the opposite).
// Not ported: Operator= (not in this port: everything counts as operated, so the operator dim never
// applies), spotlights on non-buildings (HasSpotlight on units/infantry/aircraft, Spotlight.AttachedTo,
// Spotlight.Disable*: Mental Omega has spotlights only on buildings), the factory queue update and spotlight
// re-creation on (de)activation, the teleport locomotor's alpha dirty area (0x71944E: no Mental Omega
// techno with an AlphaImage teleports).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "abstract.h"
#include "object.h"
#include "objtype.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "unit.h"
#include "unittype.h"
#include "infantry.h"
#include "infatype.h"
#include "aircraft.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "anim.h"
#include "animtype.h"
#include "bomb.h"
#include "cell.h"
#include "map.h"
#include "alphashp.h"
#include "msanim.h"
#include "tactical.h"
#include "_tactica.h"
#include "voc.h"
#include "ext_map.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace FPSCounter { extern unsigned CurrentFrameRate; }
namespace Detail { unsigned GetMinFrameRate(void); }

namespace ares {
namespace {
struct TypeExt {
    char cloak_sound[32] = "";
    bool cloak_allowed = true, cloak_powered = false, cloak_deployed = false;
};
ExtMap<TechnoTypeClass, TypeExt> types;

struct Rules {
    int cloak_height = -1;           // unset: HoverHeight
    double dim_powered = 0.5, dim_emp = 0.8, dim_operator = 0.65;
} rules;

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

bool text(CCINIClass &ini, char const *section, char const *key, char *out, int size)
{
    return ini.Get_String(section, key, "", out, size) && out[0];
}

void read_bool(CCINIClass &ini, char const *s, char const *key, bool &value)
{
    char buffer[32];
    if (text(ini, s, key, buffer, sizeof buffer)) value = ini.Get_Bool(s, key, value);
}

void read_double(CCINIClass &ini, char const *s, char const *key, double &value)
{
    char buffer[32];
    if (text(ini, s, key, buffer, sizeof buffer)) value = ini.Get_Float(s, key, value);
}

// A sound name as Ares reads one (ValueableIdx<VocClass>): none is no sound, an unknown name is unset.
bool sound_index(char const *name, int &index)
{
    if (!name[0]) return false;
    if (!stricmp(name, "none") || !stricmp(name, "<none>")) { index = -1; return true; }
    int found = VocClass::FindIndex(name);
    if (found < 0) return false;
    index = found;
    return true;
}

TypeExt const *ext(TechnoClass const *techno)
{
    return techno ? types.find(techno->TClass) : nullptr;
}

// TechnoExt::ExtData::CanSelfCloakNow: cloaked driverless or deactivated units are hard to find otherwise.
bool can_self_cloak_now(TechnoClass const *t)
{
    if (t->Deactivated || htmisca_driver_killed(t)) return false;
    TypeExt const *e = ext(t);
    if (!e) return true;
    RTTIType rtti = t->Fetch_RTTI();
    if (rtti == RTTI_BUILDING && e->cloak_powered && !t->IsPowerOnline()) return false;
    if (rtti == RTTI_INFANTRY && e->cloak_deployed && !((InfantryClass const *)t)->IsDeployed()) return false;
    return true;
}

// TechnoExt::ExtData::IsCloakable.
bool is_cloakable(TechnoClass const *t, bool passive)
{
    TypeExt const *e = ext(t);
    if (e && !e->cloak_allowed) return false;
    if (t->Parachute) return false;
    if (t->Is_Allowed_To_Recloak() || t->Has_Ability(ABILITY_CLOAK)) {
        if (can_self_cloak_now(t)) return true;
    }
    if (passive) {
        int height = rules.cloak_height >= 0 ? rules.cloak_height : Rule->HoverHeight;
        if (t->Get_Height_AGL() > height) return false;
        return Map[t->Center_Coord()].Is_Cloaked(t->House->HeapID);
    }
    return false;
}

AlphaShapeClass *alpha_of(ObjectClass const *owner)
{
    for (int i = 0; i < AlphaShapes.Count(); ++i)
        if (AlphaShapes[i] && AlphaShapes[i]->Owner == owner) return AlphaShapes[i];
    return nullptr;
}

void alpha_delete_all(ObjectClass const *owner)
{
    for (int i = AlphaShapes.Count() - 1; i >= 0; --i) {
        if (i >= AlphaShapes.Count()) continue;
        AlphaShapeClass *alpha = AlphaShapes[i];
        if (alpha && alpha->Owner == owner) delete alpha;   // the destructor takes it off AlphaShapes
    }
}

// Conversions::Int2Highest: floor(log2(v)).
unsigned highest_bit(unsigned v)
{
    unsigned r = 0;
    while (v >>= 1) ++r;
    return r;
}
}  // namespace

// ---- type and rules keys --------------------------------------------------------------------------

void htech_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    char buffer[32];
    bool any = text(ini, s, "CloakSound", buffer, sizeof buffer) || text(ini, s, "Cloakable.Allowed", buffer, sizeof buffer)
               || text(ini, s, "Cloakable.Powered", buffer, sizeof buffer)
               || text(ini, s, "Cloakable.Deployed", buffer, sizeof buffer);
    if (!any && !types.find(&type)) return;
    TypeExt &e = *types.find_or_make(&type);
    if (text(ini, s, "CloakSound", buffer, sizeof buffer)) strncpy(e.cloak_sound, buffer, sizeof e.cloak_sound - 1);
    read_bool(ini, s, "Cloakable.Allowed", e.cloak_allowed);
    read_bool(ini, s, "Cloakable.Powered", e.cloak_powered);
    read_bool(ini, s, "Cloakable.Deployed", e.cloak_deployed);
}

void htech_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

void htech_read_rules(CCINIClass &ini)
{
    char buffer[32];
    if (text(ini, "General", "CloakHeight", buffer, sizeof buffer)) rules.cloak_height = ini.Get_Int("General", "CloakHeight", 0);
    read_double(ini, "AudioVisual", "DeactivateDimPowered", rules.dim_powered);
    read_double(ini, "AudioVisual", "DeactivateDimEMP", rules.dim_emp);
    read_double(ini, "AudioVisual", "DeactivateDimOperator", rules.dim_operator);
}

// ---- cloaking (Hooks.Cloak.cpp) ---------------------------------------------------------------------

// TechnoClass::Do_Cloak's sound (Antares TechnoClass_Cloak_CloakSound 0x70380A).
int htech_cloak_sound(TechnoClass const *techno)
{
    int sound = Rule->CloakSound;
    TypeExt const *e = ext(techno);
    if (e) sound_index(e->cloak_sound, sound);
    static int told = 0;
    if (sound != Rule->CloakSound) say(told, 10, "CloakSound: %s cloaks with sound %d", techno->TClass->Name(), sound);
    return sound;
}

// TechnoExt::ExtData::CloakDisallowed: Cloaking_AI (0x6FB757, passive false) and Should_Uncloak (0x6FBC90,
// passive true). Includes the sonar timer the trigger port keeps (cloak_skip).
bool htech_cloak_disallowed(TechnoClass const *t, bool passive)
{
    if (is_cloakable(t, passive)) {
        return t->IsUnderEMP() || t->IsParalyzed() || t->IsBeingWarpedOut() || t->IsWarpingIn() || cloak_skip(t);
    }
    return true;
}

// TechnoExt::ExtData::CloakAllowed: Is_Ready_To_Cloak (Antares TechnoClass_ShouldBeCloaked 0x6FBDC0).
bool htech_cloak_allowed(TechnoClass const *t)
{
    if (htech_cloak_disallowed(t, true)) return false;
    if (t->Cloak == CLOAKED) return false;
    if (t->Arm != 0) return false;
    if (t->TarCom != NULL && t->IsCloseEnoughToAttack(t->TarCom)) return false;
    if (t->Fetch_RTTI() != RTTI_BUILDING && t->CloakingDevice.Fetch_Stage() != 0) return false;
    if (t->CloakDelay != 0) return false;
    if (t->LocomotorSource != NULL && t->Is_Foot() && ((FootClass const *)t)->IsAttackedByLocomotor) return false;
    static int told = 0;
    if (t->Get_Height_AGL() > 0) say(told, 5, "cloak: %s may cloak off the ground", t->TClass->Name());
    return true;
}

// TechnoClass::Draw_Post_Render (Antares TechnoClass_DrawExtras_Submerged 0x6F5388): the health bar also
// for a submerged unit the player's sensors see.
bool htech_draw_selected_extras(TechnoClass const *t)
{
    if (t->IsSelected) return true;
    if (t->Considered_Vehicle() || !PlayerPtr) return false;
    bool sensed = Map[t->Center_Coord()].Is_Sensed(PlayerPtr->HeapID);
    static int told = 0;
    if (sensed) say(told, 5, "submerged %s sensed: health bar shown", t->TClass->Name());
    return sensed;
}

// ---- AlphaImage lights (Hooks.Alpha.cpp) ------------------------------------------------------------

// AlphaShapeClass's constructor (Antares AlphaShapeClass_CTOR 0x420960): one light per object, the old goes.
void htech_alpha_replace(ObjectClass const *owner)
{
    alpha_delete_all(owner);
}

// ObjectClass's destructor (Antares ObjectClass_DTOR 0x5F3D65; the anim notification of 0x420A71/0x421798
// is covered: anims are objects).
void htech_alpha_object_gone(ObjectClass const *owner)
{
    if (AlphaShapes.Count()) alpha_delete_all(owner);
}

// UpdateAlphaShape: ObjectClass::AI (0x5F3E70) and AnimClass::AI (0x423B0B, except flaming guys, which run
// ObjectClass::AI).
void htech_alpha_update(ObjectClass *source)
{
    ObjectTypeClass const *type = source->Class_Of();
    if (!type || !type->AlphaImageData) return;
    SHPStruct const *image = (SHPStruct const *)type->AlphaImageData;
    int const w = image->Get_Width(), h = image->Get_Height();
    int const tx = TacticalMap->TacPixelX, ty = TacticalMap->TacPixelY;
    int const offx = tx - w / 2, offy = ty - h / 2;

    // an animation attached to an object: the owner's move redraws the area.
    ObjectClass *owner = source;
    if (source->Fetch_RTTI() == RTTI_ANIM) {
        AnimClass *anim = (AnimClass *)source;
        if (anim->OwnerObject) owner = anim->OwnerObject;
    }
    if (owner->Is_Foot()) {
        FootClass *foot = (FootClass *)owner;
        if (!(foot->LastAdjacencyCell == foot->LastPathingCell)) {   // LastMapCoords != CurrentMapCoords
            Coord xyz = foot->LastAdjacencyCell.As_Coord();
            Point2D tl, br;
            TacticalMap->Coord_To_Pixel(xyz, tl);
            xyz.X += 256;
            xyz.Y += 256;
            TacticalMap->Coord_To_Pixel(xyz, br);
            int dx = br.X - tl.X, dy = br.Y - tl.Y;
            int x = tl.X + dx / 2 + offx, y = tl.Y + dy / 2 + offy;
            TacticalMap->Register_Dirty_Area(Rect(x - tx - dx, y - ty - dy, w + dx * 2, h + dy * 2), true);
        }
    }

    bool inactive = source->IsInLimbo;
    if (source->Is_Techno()) inactive = inactive || ((TechnoClass *)source)->Deactivated;
    if (source->Fetch_RTTI() == RTTI_BUILDING) {
        BuildingClass *b = (BuildingClass *)source;
        if (b->CurrentMission != MISSION_CONSTRUCTION) inactive = inactive || !b->IsPowerOnline();
    }
    if (inactive) {
        if (alpha_of(source)) {
            static int told = 0;
            say(told, 5, "AlphaImage: light of %s goes out", type->Name());
            alpha_delete_all(source);
        }
        return;
    }

    if (Frame % 2) {   // lag reduction: a new light every other frame
        Point2D xy;
        TacticalMap->Coord_To_Pixel(source->Center_Coord(), xy);
        int x = xy.X + offx, y = xy.Y + offy;
        ++ScenarioInit;
        new AlphaShapeClass(source, x, y);
        --ScenarioInit;
        TacticalMap->Register_Dirty_Area(Rect(x - tx, y - ty, w, h), true);
        static int told = 0;
        if (source->Fetch_RTTI() == RTTI_ANIM || source->Is_Foot()) say(told, 5, "AlphaImage: light of %s follows it", type->Name());
    }
}

// AlphaShapeClass::Draw_In_Area / Draw_All, whether this light is drawn (Antares 0x420F75, 0x421371):
// not when going, not for a techno that is not drawn normally or is disguised (DrawVisualFX).
bool htech_alpha_should_draw(AlphaShapeClass const *alpha)
{
    if (alpha->IsToDelete) return false;
    ObjectClass const *owner = alpha->Owner;
    if (owner && owner->Is_Techno()) {
        TechnoClass const *t = (TechnoClass const *)owner;
        if (t->Visual_Character(true, t->House) != VISUAL_NORMAL || t->Disguised) return false;
    }
    return true;
}

// The frame drawn (Antares 0x4210AC, 0x4211AC, 0x42146E, 0x42152C, TechnoExt AlphaFrame): a techno's facing
// picks among the image's 2^n frames; other objects use frame 0.
int htech_alpha_frame(AlphaShapeClass const *alpha, SHPStruct const *image)
{
    ObjectClass const *owner = alpha->Owner;
    if (!image || !owner || !owner->Is_Techno()) return 0;
    TechnoClass const *t = (TechnoClass const *)owner;
    unsigned bits = highest_bit((unsigned)(image->Get_Count() > 0 ? image->Get_Count() : 1));
    unsigned raw = (unsigned short)t->PrimaryFacing.Current().Facing;
    return (int)(raw >> (16 - bits));
}

// AlphaShapeClass::Draw_In_Area at its start (Antares AlphaShapeClass_DrawAll_Details 0x420F40): nothing at
// a low frame rate (Detail::ReduceEffects).
bool htech_alpha_reduce_effects()
{
    return FPSCounter::CurrentFrameRate < Detail::GetMinFrameRate();
}

// ---- spotlights (Hooks.Spotlights.cpp) ----------------------------------------------------------------

// BuildingLightClass::Draw_It (Antares BuildingLightClass_Draw_Start 0x435BFA), replacing the game's
// building/alive/power/fog test of the owner.
bool htech_spotlight_hidden(TechnoClass const *owner)
{
    bool hidden = owner->Cloak >= CLOAKED || owner->Deactivated || owner->IsBeingWarpedOut() || owner->Get_Height_AGL() < -10;
    if (!hidden && owner->Fetch_RTTI() == RTTI_BUILDING) {
        BuildingClass const *b = (BuildingClass const *)owner;
        hidden = !b->IsPowerOnline() || b->IsFogged;
    }
    static int told = 0;
    if (hidden && (owner->Cloak >= CLOAKED || owner->Deactivated)) say(told, 5, "spotlight of %s hidden (cloaked/deactivated)", owner->TClass->Name());
    return hidden;
}

// ---- deactivated objects (Hooks.Deactivated.cpp) ------------------------------------------------------

// TechnoExt::GetBombOverObject: what a deactivated object offers over an object.
int htech_deactivated_action(TechnoClass const *t, ObjectClass const *target)
{
    static int told = 0;
    say(told, 5, "deactivated %s takes no order", t->TClass->Name());
    if (target == (ObjectClass const *)t && CurrentObject.Count() == 1) {
        BombClass *bomb = t->AttachedBomb;
        if (bomb && bomb->OwnerHouse && bomb->OwnerHouse->Is_Player_Control()) {
            bool death = bomb->Is_Death_Bomb() != FALSE;
            if (bomb_can_detonate(bomb, death)) return ACTION_DETONATE;
        }
    }
    if (target && target->Is_Techno()) {
        HouseClass *owner = target->Owner_HouseClass();
        if (owner && t->House && t->House->Is_Ally(owner) && target->CanBeSelected()) return ACTION_SELECT;
    }
    return ACTION_NONE;
}

// TechnoExt::ExtData::IsPowered: PoweredUnit= (a live, registered, not EMP'd building of the house powers the
// type), else PoweredBy= (ares_technoart.cpp's answer), else powered.
bool htech_powered(TechnoClass const *t)
{
    TechnoTypeClass const *type = t->TClass;
    if (type && type->PoweredUnit) {
        HouseClass const *house = t->House;
        if (!house) return false;
        for (int i = 0; i < house->Buildings.Count(); ++i) {
            BuildingClass *b = house->Buildings[i];
            if (b && (void const *)b->Class->PowersUnit == (void const *)type && b->RegisteredAsPoweredUnitSource && !b->IsUnderEMP()) return true;
        }
        return false;
    }
    return technoart_powered(t);
}

// TechnoClass::Reactivate's abort (Antares TechnoClass_Activate 0x70FBE0): not under EMP, not unpowered
// (Operator= is not in this port).
bool htech_may_activate(TechnoClass const *t)
{
    bool ok = !t->IsUnderEMP() && htech_powered(t);
    static int told = 0;
    if (!ok) say(told, 5, "%s stays deactivated (EMP or no power)", t->TClass->Name());
    return ok;
}

// UnitClass::Unit_Draw_Voxel (Antares UnitClass_DrawVXL_Deactivated 0x73C143).
int htech_deactivate_dim(UnitClass const *u, int brightness)
{
    double factor = 1.0;
    if (u->IsUnderEMP()) {
        factor = rules.dim_emp;
    } else if (u->IsDeactivated()) {
        factor = rules.dim_powered;   // operated: Operator= is not in this port
    }
    return (int)(brightness * factor);
}

// UnitClass::Do_MISSION_UNLOAD (Antares UnitClass_Mi_Unload_Decactivated 0x73DBF9): true when the unloaded
// passenger is to stay on the cell it was put on (it is unpowered).
bool htech_unload_stays(FootClass *passenger)
{
    if (passenger->Deactivated) passenger->Locomotion->Power_Off();
    bool stays = !passenger->Locomotion->Is_Powered();
    static int told = 0;
    if (stays) say(told, 5, "unloaded %s is unpowered: stays put", passenger->TClass->Name());
    return stays;
}

// ---- healers (Hooks.HealTarget.cpp) ------------------------------------------------------------------

// IsDamagedTechno: a heal weapon has business only with a damaged techno.
bool htech_damaged_techno(AbstractClass const *target)
{
    if (!target || !target->Is_Techno()) return false;
    return ((ObjectClass const *)target)->HealthRatio < Rule->ConditionGreen;
}

// TechnoClass::AI (Antares TechnoClass_Update_LoseTarget 0x6FA361), replacing house->CanOverpower(TarCom):
// true when the target is to be dropped (an ally for a fighter, an enemy for a healer).
bool htech_lose_target(TechnoClass const *t, HouseClass const *house)
{
    bool ally = false;
    AbstractClass const *target = t->TarCom;
    if (target && (target->AbstractFlags & 2) && house) ally = house->Is_Ally(target->Owner_HouseClass());
    bool healer = t->Combat_Damage(-1) < 0;
    static int told = 0;
    if (healer && ally) say(told, 5, "computer healer %s keeps its allied target", t->TClass->Name());
    return ally != healer;
}
}  // namespace ares
