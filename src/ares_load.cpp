// SPDX-License-Identifier: BSD-4-Clause
// Ares's type data after a saved game is loaded (ares/README.md). Antares saves its extension data in the
// game's save (Ext/*/Body.cpp Serialize); here the types' Ares data is read again from the rules and art
// instead, since the game's own Load_Game makes the types anew from the save without their INI reads.
// The custom foundations come back in BuildingTypeClass::Load already (ares_foundation.cpp). The rules are read
// again, then a skirmish or multiplayer game mode's INI over them (mode_rules_ini). A map's own rules for Ares
// keys are not read again (the game keeps its own keys from the save).
// The per-object and per-house state is cleared or inferred here; ares_save.cpp's load_state then puts back
// what the save's ARES stream has (a save without it keeps what is done here).
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "globals.h"
#include "airctype.h"
#include "animtype.h"
#include "builtype.h"
#include "infatype.h"
#include "suprtype.h"
#include "techtype.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"
#include "_warhead.h"
#include "session.h"
#include "multiplayer.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
// TechnoTypeClass::Read_INI's weapon lists, for the slots past the type's own 18 (TurretCount > 0).
void read_extra_weapons(TechnoTypeClass &type, CCINIClass &ini)
{
    if (type.TurretCount <= 0 || type.WeaponCount <= 18) return;
    char const *section = type.Name();
    char const *art = type.Graphic_Name();
    char key[64], name[64];
    for (int index = 18; index < type.WeaponCount; ++index) {
        for (int elite = 0; elite < 2; ++elite) {
            YRWeaponDataStruct &slot = *techno_weapon(&type, index, elite != 0);
            char const *prefix = elite ? "EliteWeapon" : "Weapon";
            snprintf(key, sizeof key, "%s%d", prefix, index + 1);
            if (ini.Get_String(section, key, "", name, sizeof name) && name[0])
                slot.Weapon = WeaponTypeClass::Find_Or_Make(name);
            YRWeaponDataStruct const &base = *techno_weapon(&type, index, false);
            snprintf(key, sizeof key, "%s%dFLH", prefix, index + 1);
            slot.FireFLH = ArtINI.Get_Point(art, key, base.FireFLH);
            snprintf(key, sizeof key, "%s%dBarrelLength", prefix, index + 1);
            slot.BarrelLength = ArtINI.Get_Int(art, key, base.BarrelLength);
            snprintf(key, sizeof key, "%s%dBarrelThickness", prefix, index + 1);
            slot.BarrelThickness = ArtINI.Get_Int(art, key, base.BarrelThickness);
            snprintf(key, sizeof key, "%s%dTurretLocked", prefix, index + 1);
            slot.TurretLocked = ArtINI.Get_Bool(art, key, base.TurretLocked);
        }
    }
}

template<class T> void techno_types(DynamicVectorClass<T *> &list, CCINIClass &ini)
{
    for (int i = 0; i < list.Count(); ++i) {
        T *type = list[i];
        if (!type) continue;
        read_extra_weapons(*type, ini);
        techno_type_read_ini(*type, ini);
    }
}
// The rules' Ares keys on the types, read as RulesClass::Process and Addition read them: the rules, then
// a multiplayer game mode's INI over them (RulesClass::Process's Addition(*Session.MPGameMode->GetINI()),
// whose keys reach the types through the same Read_INI hooks).
void read_rules_keys(CCINIClass &ini)
{
    armor_types_read_ini(ini);
    bounty_read_rules(ini);
    warhead_read_rules(ini); technobeh_read_rules(ini); buildbeh_read_rules(ini);
    hunterfly_read_rules(ini);
    htmiscb_read_rules(ini);
    tunnel_read_rules(ini);
    cursor_read_rules(ini);   // the cursor table first: the types' Cursor.* names are looked up in it
    for (int i = 0; i < Weapons.Count(); ++i)
        if (Weapons[i]) { visual_read_weapon(*Weapons[i], ini); cursor_read_weapon(*Weapons[i], ini); weapons_read_weapon(*Weapons[i], ini); abduct_read_weapon(*Weapons[i], ini); wavelaser_read_weapon(*Weapons[i], ini); rtechno_read_weapon(*Weapons[i], ini); }
    for (int i = 0; i < Warheads.Count(); ++i)
        if (Warheads[i]) warhead_read_ini(*Warheads[i], ini);
    techno_types(UnitTypes, ini);
    techno_types(InfantryTypes, ini);
    techno_types(AircraftTypes, ini);
    techno_types(BuildingTypes, ini);
}
}  // namespace

// The INI a multiplayer or skirmish game mode reads over the rules (RulesClass::Process's
// Addition(*Session.MPGameMode->GetINI())); NULL in a campaign or without a mode. Ares reads its country and
// side keys in HouseTypeClass/SideClass Read_INI, so they come from this INI too.
CCINIClass *mode_rules_ini()
{
    if (Session.Type == GAME_NORMAL || Session.MPGameMode == NULL) return NULL;
    return Session.MPGameMode->GetINI();
}

// Load_Game, after Post_Load_Game.
void after_load()
{
    attach_after_load();
    technoart_after_load();
    capture_after_load(); spy_clear(); sideui_reset(); countryui_reset(); rui_country_reset();
    hunter_after_load();
    htmiscb_after_load();
    prism_clear();
    combat_after_load();
    house_after_load();
    tunnel_clear(); bldfix_after_load(); urban_after_load(); technohooks_after_load(); bugfix2_after_load();
    fx_after_load();
    if (!RuleINI) return;
    generic_prereqs_after_load(*RuleINI);   // first: read_rules_keys below names groups by these codes
    super_clear();
    read_rules_keys(*RuleINI);
    // The game mode's INI (skirmish and multiplayer: KEYMODE.INI of the key tests, a mod's game modes) was read
    // over the rules when the game began; without it again its Ares keys were lost on load (a warhead's
    // AttachEffect from a mode INI did nothing after the load, tests/keymod/cases/save_attacheffect.ini).
    if (CCINIClass *mode = mode_rules_ini()) read_rules_keys(*mode);
    CCINIClass &ini = *RuleINI;
    payload_after_load();
    for (int i = 0; i < UnitTypes.Count(); ++i)
        if (UnitTypes[i] && UnitTypes[i]->Gunner) unit_load_turrets(*UnitTypes[i], ini);
    for (int i = 0; i < AnimTypes.Count(); ++i)
        if (AnimTypes[i]) { anim_type_read_ini(*AnimTypes[i], ArtINI); weapons_read_anim(*AnimTypes[i], ArtINI); }
    for (int i = 0; i < SuperWeaponTypes.Count(); ++i)
        if (SuperWeaponTypes[i]) super_read_type(*SuperWeaponTypes[i], ini);
    if (CCINIClass *mode = mode_rules_ini())
        for (int i = 0; i < SuperWeaponTypes.Count(); ++i)
            if (SuperWeaponTypes[i]) super_read_type(*SuperWeaponTypes[i], *mode);
    firestorm_after_load(); chronosphere_after_load();
    if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: types read again after the load\n");
}
}  // namespace ares
