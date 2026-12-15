// SPDX-License-Identifier: BSD-4-Clause
// Ares's weapons and turrets past the game's eighteen in the native Yuri's Revenge (ares/README.md):
// ported from Antares (vendor/antares/src/Ext/TechnoType/Hooks.Weapons.cpp, Ext/TechnoType/Body.cpp
// GetWeapon/GetWeaponTurretIndex/GetTurretVoxel/GetBarrelVoxel/LoadTurrets, Ext/Techno/
// Hooks.Turrets.cpp), Copyright (c) 2008+, All Ares Contributors.
//   WeaponCount/TurretCount past 18: Weapon<n>, EliteWeapon<n> and their art keys, the turret each
//   weapon uses (WeaponTurretIndex<n>, <name>TurretWeapon/<name>TurretIndex on any Gunner) and the
//   <image>TUR<n>/BARL<n> voxels. The first eighteen stay in the type; the rest live here, made the
//   first time one is asked for, room for 128 in all.
#include "always.h"
#include "ccini.h"
#include "objtype.h"
#include "techtype.h"
#include "unittype.h"
#include "voxlib.h"
#include "motlib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
enum { BUILT_IN = 18, MOST = 128, EXTRA = MOST - BUILT_IN };

struct TypeExt {
    YRWeaponDataStruct weapons[EXTRA];
    YRWeaponDataStruct elite[EXTRA];
    int turret_index[EXTRA];
    VoxelDataStruct turrets[EXTRA];
    VoxelDataStruct barrels[EXTRA];
    TypeExt()
    {
        memset(weapons, 0, sizeof weapons);
        memset(elite, 0, sizeof elite);
        for (int &i : turret_index) i = -1;
    }
};
ExtMap<ObjectTypeClass, TypeExt> type_exts;

TypeExt *ext_for(ObjectTypeClass const *type) { return type ? type_exts.find_or_make(type) : nullptr; }

bool log_on()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}
}  // namespace

YRWeaponDataStruct *techno_weapon(TechnoTypeClass const *type, int index, bool elite)
{
    static YRWeaponDataStruct none;
    TechnoTypeClass *t = const_cast<TechnoTypeClass *>(type);
    if (index >= 0 && index < BUILT_IN) return elite ? &t->EliteWeapons[index] : &t->Weapons[index];
    if (index < 0 || index >= MOST) { memset(&none, 0, sizeof none); return &none; }
    TypeExt *ext = ext_for(type);
    return elite ? &ext->elite[index - BUILT_IN] : &ext->weapons[index - BUILT_IN];
}

int *techno_turret_index(TechnoTypeClass const *type, int weapon)
{
    static int none;
    TechnoTypeClass *t = const_cast<TechnoTypeClass *>(type);
    if (weapon >= 0 && weapon < BUILT_IN) return &t->TurretWeapon[weapon];
    if (weapon < 0 || weapon >= MOST) { none = -1; return &none; }
    return &ext_for(type)->turret_index[weapon - BUILT_IN];
}

VoxelDataStruct &charger_turret(ObjectTypeClass const *type, int index)
{
    static VoxelDataStruct none;
    ObjectTypeClass *t = const_cast<ObjectTypeClass *>(type);
    if (index >= 0 && index < BUILT_IN) return t->ChargerTurrets[index];
    if (index < 0 || index >= MOST) { none = VoxelDataStruct(); return none; }
    return ext_for(type)->turrets[index - BUILT_IN];
}

VoxelDataStruct &charger_barrel(ObjectTypeClass const *type, int index)
{
    static VoxelDataStruct none;
    ObjectTypeClass *t = const_cast<ObjectTypeClass *>(type);
    if (index >= 0 && index < BUILT_IN) return t->ChargerBarrels[index];
    if (index < 0 || index >= MOST) { none = VoxelDataStruct(); return none; }
    return ext_for(type)->barrels[index - BUILT_IN];
}

// ObjectTypeClass::Free_Voxels (Antares ObjectTypeClass_UnloadTurretArt, 0x5F8084).
void free_charger_voxels(ObjectTypeClass const *type)
{
    TypeExt *ext = type_exts.find(type);
    if (!ext) return;
    for (int i = 0; i < EXTRA; ++i) {
        VoxelDataStruct *pair[2] = {&ext->turrets[i], &ext->barrels[i]};
        for (VoxelDataStruct *v : pair) {
            delete v->VoxLib;
            v->VoxLib = NULL;
            delete v->MotLib;
            v->MotLib = NULL;
        }
    }
}

void techno_type_removed(ObjectTypeClass const *type)
{
    cameo_removed(type);
    bounty_type_removed(type);
    emp_type_removed((TechnoTypeClass const *)type); attach_type_removed(type); curtain_type_removed(type); build_time_type_removed(type); occupants_type_removed(type); promote_type_removed(type); lost_type_removed(type); insignia_type_removed((TechnoTypeClass const *)type); chrono_type_removed(type); building_supers_removed(type); spy_type_removed(type); smoke_type_removed(type); survivor_type_removed(type); visual_type_removed(type); convert_type_removed(type); unitbeh_type_removed(type); hunter_type_removed(type); cursor_type_removed(type); super_ai_techno_removed(type); swtypes_techno_removed(type); technobeh_type_removed(type); buildbeh_type_removed(type); capture_type_removed(type); abduct_type_removed(type); techno2_type_removed(type); prism_type_removed(type); technoart_type_removed(type); missile_type_removed(type); chronosphere_type_removed(type); buildings_type_removed(type); trigger_type_removed(type); keys_type_removed(type); htech_type_removed(type); htmisca_type_removed(type); htmiscb_type_removed(type); tunnel_type_removed(type); bldfix_type_removed(type); urban_type_removed(type); storage_type_removed(type); harvester_type_removed(type); technohooks_type_removed(type); locos_type_removed(type); rui_type_removed(type); rtechno_type_removed(type); degrade_type_removed(type); carryall_type_removed(type);
    free_charger_voxels(type);
    type_exts.remove(type);
}

// UnitTypeClass::Read_INI (Antares UnitTypeClass_LoadFromINI_Turrets, 0x747BCF): on any Gunner (the
// game: only [FV]), <name>TurretWeapon/<name>TurretIndex and WeaponTurretIndex<n>.
void unit_load_turrets(TechnoTypeClass &type, CCINIClass &ini)
{
    static char const *const names[] = {"Normal", "Repair", "MachineGun", "Flak", "Pistol", "Sniper",
                                        "Shock", "Explode", "BrainBlast", "RadCannon", "Chrono",
                                        "TerroristExplode", "Cow", "Initiate", "Virus", "YuriPrime",
                                        "Guardian"};
    char const *section = type.Name();
    char key[0x40];
    for (int i = 0; i < (int)(sizeof names / sizeof names[0]); ++i) {
        snprintf(key, sizeof key, "%sTurretWeapon", names[i]);
        int weapon = ini.Get_Int(section, key, -1);
        if (weapon < 0) continue;
        snprintf(key, sizeof key, "%sTurretIndex", names[i]);
        int turret = ini.Get_Int(section, key, i < 4 ? i : 0);
        if (turret >= 0) *techno_turret_index(&type, weapon) = turret;
    }
    int count = type.WeaponCount > 0 ? type.WeaponCount : 0;
    for (int i = 0; i < count; ++i) {
        snprintf(key, sizeof key, "WeaponTurretIndex%u", i + 1);
        int *turret = techno_turret_index(&type, i);
        int value = ini.Get_Int(section, key, -1);
        if (value >= 0) *turret = value;
        if (log_on() && (*turret < 0 || *turret >= type.TurretCount))
            fprintf(stderr, "ares: weapon %d on [%s] has an invalid turret index of %d\n", i + 1, section, *turret);
    }
}
}  // namespace ares

namespace ares {
// TechnoTypeClass::Read_INI's end: each Ares area's keys for the type.
void techno_type_read_ini(TechnoTypeClass const &type, CCINIClass &ini)
{
    bounty_read_type(type, ini);
    chrono_read_type(type, ini); emp_read_type(type, ini); attach_read_type(type, ini); curtain_read_type(type, ini); build_time_read_type(type, ini); occupants_read_type(type, ini); promote_read_type(type, ini); lost_read_type(type, ini); insignia_read_type(type, ini); hijack_read_type(type, ini); protected_driver_read_type(type, ini); building_supers_read(type, ini); spy_read_type(type, ini); smoke_read_type(type, ini); survivor_read_type(type, ini); visual_read_type(type, ini); convert_read_type(type, ini); unitbeh_read_type(type, ini); hunter_read_type(type, ini); cursor_read_type(type, ini); super_ai_read_techno(type, ini); swtypes_read_techno(type, ini); technobeh_read_type(type, ini); buildbeh_read_type(type, ini); capture_read_type(type, ini); abduct_read_type(type, ini); techno2_read_type(type, ini); prism_read_type(type, ini); technoart_read_type(type, ini); missile_read_type(type, ini); firestorm_read_type(type, ini); chronosphere_read_type(type, ini); buildings_read_type(type, ini); trigger_read_type(type, ini); keys_read_type(type, ini); htech_read_type(type, ini); htmisca_read_type(type, ini); htmiscb_read_type(type, ini); tunnel_read_type(type, ini); bldfix_read_type(type, ini); urban_read_type(type, ini); storage_read_type(type, ini); harvester_read_type(type, ini); technohooks_read_type(type, ini); locos_read_type(type, ini); rui_read_type(type, ini); rtechno_read_type(type, ini); degrade_read_type(type, ini); carryall_read_type(type, ini);
}
}  // namespace ares
