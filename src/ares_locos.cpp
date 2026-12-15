// SPDX-License-Identifier: BSD-4-Clause
// Ares's locomotor changes in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Locomotors.cpp), Copyright (c) 2008+, All Ares Contributors.
//   Hover units with DeployToLand=yes (HoverLocomotionClass_UpdateHover_DeployToLand 0x513EAA,
//     _ILocomotion_Process_DeployToLand 0x514A21, _ILocomotion_MoveTo_DeployToLand 0x514DFE): one told to
//     deploy in the air stops, turns to its deploy facing and comes down (on water or a beach it gives up
//     and guards); told to move it takes off again.
//   A hover unit without a destination stops (HoverLocomotionClass_ILocomotion_MoveTo 0x514E97/0x514F60,
//     HoverLocomotionClass_sub_515ED0 0x516305) instead of drifting on at its last speed.
//   [TechnoType] DeployDir= (0-7; [General] DeployDir=, 0-255): the facing a unit with a DeployingAnim= turns
//     to before it deploys, on the ground (UnitClass_SimpleDeploy_Facing 0x739B8A) and as a jumpjet
//     (JumpjetLocomotionClass_State4_54C550_DeployDir 0x54C767; the game: any simple deployer, the rules'
//     facing).
//   [TechnoType] DigInSound= / DigOutSound=, DigInAnim= / DigOutAnim= ([AudioVisual] DigSound=, Dig=): a
//     tunneller's sounds and animations going under and coming up (TunnelLocomotionClass_*_Dig 0x728EF0,
//     0x7292CF, 0x7293DA, 0x7297C4, 0x7299A9).
// Antares's SimpleDeploy hook skips the game's deploy for good once a DeployingAnim= unit faces the right
// way; here the unit deploys then, as the game does.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "face.h"
#include "facing.h"
#include "foot.h"
#include "loco.h"
#include "hover.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

struct LocoType {
    int deploy_dir = -1;  // 0-7, -1 unset
    int dig_in_sound = -2, dig_out_sound = -2;  // -2 unset
    bool dig_in_anim_set = false, dig_out_anim_set = false;
    AnimTypeClass const *dig_in_anim = nullptr, *dig_out_anim = nullptr;
};
ExtMap<TechnoTypeClass, LocoType> types;

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[32];
    return ini.Get_String(section, key, "", text, sizeof text) > 0;
}

void read_anim(CCINIClass &ini, char const *s, char const *key, bool &set, AnimTypeClass const *&anim)
{
    char text[64];
    if (!ini.Get_String(s, key, "", text, sizeof text)) return;
    set = true;
    anim = (!text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>")) ? nullptr : AnimTypeClass::Find_Or_Make(text);
}

void read_sound(CCINIClass &ini, char const *s, char const *key, int &value)
{
    char text[128];
    if (!ini.Get_String(s, key, "", text, sizeof text)) return;
    if (!text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>")) { value = -1; return; }
    int index = VocClass::FindIndex(text);
    if (index != -1) value = index;
}

LocoType const *of(TechnoTypeClass const *type) { return type ? types.find(type) : nullptr; }

// GetDeployDir: the raw facing (0-65535) to deploy at.
int deploy_raw(TechnoTypeClass const *type)
{
    LocoType const *e = of(type);
    if (e && e->deploy_dir >= 0) return (e->deploy_dir * 0x2000) & 0xFFFF;
    return (Rule->DeployDir * 0x100) & 0xFFFF;
}

void say(char const *what, TechnoTypeClass const *type)
{
    static int told = 0;
    if (logging() && told < 20) {
        ++told;
        fprintf(stderr, "ares: %s %s\n", type ? type->Name() : "?", what);
    }
}
}  // namespace

void locos_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    bool any = has(ini, s, "DeployDir") || has(ini, s, "DigInSound") || has(ini, s, "DigOutSound")
               || has(ini, s, "DigInAnim") || has(ini, s, "DigOutAnim");
    if (!any && !types.find(&type)) return;
    LocoType &e = *types.find_or_make(&type);
    if (has(ini, s, "DeployDir")) e.deploy_dir = ini.Get_Int(s, "DeployDir", 0) & 7;
    read_sound(ini, s, "DigInSound", e.dig_in_sound);
    read_sound(ini, s, "DigOutSound", e.dig_out_sound);
    read_anim(ini, s, "DigInAnim", e.dig_in_anim_set, e.dig_in_anim);
    read_anim(ini, s, "DigOutAnim", e.dig_out_anim_set, e.dig_out_anim);
}

void locos_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// ---- hover ------------------------------------------------------------------------------------------

// HoverLocomotionClass::Process: the moving test, and a DeployToLand unit in the air coming down.
bool hover_deploy_to_land(HoverLocomotionClass *loco, FootClass *linked)
{
    bool moving = loco->Is_Moving_Now();
    if (!linked || !linked->InAir) return moving;
    TechnoTypeClass const *type = linked->Techno_Type_Class();
    if (!type || !type->DeployToLand) return moving;
    LandType land = linked->Get_Cell_Ptr()->Land_Type();
    if (land == LAND_WATER || land == LAND_BEACH) {
        linked->InAir = false;
        linked->QueueMission(MISSION_GUARD, true);
    }
    if (moving) {
        loco->Stop_Moving();
        linked->Assign_Destination(nullptr, true);
    }
    if (type->DeployingAnim) {
        DirType want((int)deploy_raw(type));
        if ((unsigned short)linked->PrimaryFacing.Current().Facing != (unsigned short)want.Facing)
            linked->PrimaryFacing.Set_Desired(want);
    }
    if (linked->Get_Height_AGL() <= 0) {
        linked->InAir = false;
        loco->Mark_All_Occupation_Bits(MARK_UP);
        say("lands to deploy (hover DeployToLand)", type);
    }
    return moving;
}

// HoverLocomotionClass::Move_To: a DeployToLand unit told to move is no longer landing.
void hover_move_to(FootClass *linked)
{
    TechnoTypeClass const *type = linked ? linked->Techno_Type_Class() : nullptr;
    if (type && type->DeployToLand) linked->InAir = false;
}

// ... and one with nowhere to go stops.
void hover_stop_if_idle(FootClass *linked)
{
    if (linked && !linked->NavCom) linked->Set_Speed(0.0);
}

// ---- deploy facing -----------------------------------------------------------------------------------

// UnitClass::Deploy: a unit with a DeployingAnim= turns to its DeployDir= first; true while it turns.
bool unit_deploy_turning(UnitClass *unit)
{
    if (!unit->Class->DeployingAnim) return false;
    LocoType const *e = of(unit->Class);
    int facing = e && e->deploy_dir >= 0 ? e->deploy_dir : ((((unsigned short)Rule->DeployDir >> 4) + 1) >> 1) & 7;
    int current = ((((unsigned short)unit->PrimaryFacing.Current().Facing) >> 12) + 1) >> 1 & 7;
    if (current == facing) return false;
    if (unit->Locomotion && !unit->Locomotion->Is_Moving_Now()) {
        DirStruct dir;
        dir.Raw = (unsigned short)(facing * 0x2000);
        unit->Locomotion->Do_Turn(dir);
        say("turns to its DeployDir before deploying", unit->Class);
    }
    return true;
}

// JumpjetLocomotionClass, landing to deploy: the facing of a unit with a DeployingAnim=.
void jumpjet_deploy_facing(FacingClass &facing, FootClass *linked)
{
    TechnoTypeClass const *type = linked ? linked->Techno_Type_Class() : nullptr;
    if (!type || !type->DeployingAnim) return;
    DirType want((int)deploy_raw(type));
    if ((unsigned short)facing.Current().Facing != (unsigned short)want.Facing) facing.Set_Desired(want);
}

// ---- tunnels -----------------------------------------------------------------------------------------

// TunnelLocomotionClass: the dig sound and animation of the unit (PlayDigEffects).
void tunnel_dig(FootClass *linked, bool dig_in, bool anim)
{
    TechnoTypeClass const *type = linked->Techno_Type_Class();
    LocoType const *e = of(type);
    int sound = (int)Rule->DigSound;
    if (e && (dig_in ? e->dig_in_sound : e->dig_out_sound) != -2) sound = dig_in ? e->dig_in_sound : e->dig_out_sound;
    VocClass::PlayAt((VocType)sound, linked->PositionCoord, nullptr);
    if (anim) {
        AnimTypeClass const *what = Rule->Dig;
        if (e && (dig_in ? e->dig_in_anim_set : e->dig_out_anim_set)) what = dig_in ? e->dig_in_anim : e->dig_out_anim;
        if (what) new AnimClass(what, linked->PositionCoord, 0, 1, ShapeFlags_Type(0x600), 0, false);
    }
    if (e) say(dig_in ? "digs in (DigInSound/DigInAnim)" : "digs out (DigOutSound/DigOutAnim)", type);
}
}  // namespace ares
