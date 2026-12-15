// SPDX-License-Identifier: BSD-4-Clause
// Ares's smaller game-wide changes in the native Yuri's Revenge (ares/README.md), ported from Antares,
// Copyright (c) 2008+, All Ares Contributors:
//   Ext/Terrain/Hooks.cpp (0x5F4FF9, 0x71C5D2, 0x71C7C2, 0x71B99E): [TerrainType] IsFlammable=yes trees burn
//     (no others; SpawnsTiberium trees never), a Sparky warhead's hit sets one alight, and a burning tree
//     spreads the fire to its neighbours ([General] TreeFlammability= per neighbour, a 1 in 100 roll a frame).
//   Ext/Rules/Hooks.cpp (0x518744, 0x48A2D9, 0x679CAF) and Ext/Rules/Body.cpp LoadAfterTypeData:
//     [AudioVisual] InfantryElectrocuted= (the electrocution death anim, else ELECTRO, else the second anim),
//     [General] OverlayExplodeThreshold= (an explosive overlay goes off only from that much damage), and every
//     weapon read a second time once all types exist (a weapon first named by a projectile or warhead).
//   Misc/Actions.cpp (0x653CA6, 0x6929FC, 0x4ABFBE): on the radar, an action with an Ares cursor is allowed
//     there if that cursor has a MiniFrame (else not); in sell mode any vehicle or aircraft shows SellUnit
//     (whether the click sells it is ares_buildings.cpp's UnitSell); power toggling only on a human player's
//     building.
//   Misc/Bugfixes.Pointers.cpp (0x707A47, 0x707B09): a dying object leaves no last target or mind controller
//     behind (techno.cpp rows only).
//   Misc/Bugfixes.Safeguards.cpp (0x547043): a terrain tileset whose file is missing (or whose name is longer
//     than 9 characters) stops the game with a message instead of reading nothing.
//   Misc/Savegame.cpp (0x67D04E, 0x559F31, 0x483BF1): a save records the mod ([VersionInfo] in UIMD.INI) and
//     the load list marks one made with Ares for another mod as old; crates stay on the map after a load.
//   Ares.cpp (0x6AD0ED) and Misc/Skirmish.cpp (0x6AD8A4, 0x699043, 0x69801A): a skirmish may start with no
//     computer player and with everyone on one team; multi-engineer in skirmish follows the saved
//     [Skirmish] MultiEngineer= (default [General] MultiEngineer=) when UIMD.INI [UISettings]
//     AllowMultiEngineer=yes, else it is off.
//   Misc/Status.cpp (0x531413, 0x52CA37): the splash says Ares is active and its version; it no longer waits
//     out its five seconds.
//   Misc/MoviesList.cpp (0x52C939, 0x5FAFFB, and 0x5FBF80/0x5FC000 that belong with them): MOVIEMD.INI
//     [Movies] lists the movies the Movies dialog offers ([<movie>] Description=, DiskRequired=, Unlockable=;
//     an unlockable one shows once played, remembered in RA2MD.INI [UnlockedMovies]).
//   Misc/Invalidators.cpp (0x687C16): once a scenario's INIs are read, a building type without BuildCat=
//     gets Combat (superweapon, base defense or wall) or Infrastructure; the other checks only log.
//   Ext/TEvent/Hooks.cpp (0x4368C9): a spotlight that finds an enemy also raises Ares event 66
//     (EnemyInSpotlightNow) on the building's tag.
//   Misc/CopyProtection.cpp (0x55CFDF): no base self-destruct when the copy protection check fails.
#include "always.h"
// IsOnFire is private to TerrainClass; Antares reads it directly (IsBurning).
#define private public
#include "terrain.h"
#undef private
#include "ccini.h"
#include "ccfile.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "_map.h"
#include "_weapon.h"
#include "action.hh"
#include "animtype.h"
#include "builtype.h"
#include "cell.h"
#include "crc.h"
#include "dialog.h"
#include "dsurface.h"
#include "house.h"
#include "movieunlock.h"
#include "object.h"
#include "overtype.h"
#include "scenario.h"
#include "stringtable.h"
#include "terrtype.h"
#include "warhead.h"
#include "weapon.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

extern CCINIClass INI_RA2MD;

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

void say(int &told, int cap, char const *format, ...)
{
    if (!logging() || told >= cap) return;
    ++told;
    va_list args;
    va_start(args, format);
    fprintf(stderr, "ares: ");
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
}

int told_fire = 0, told_spread = 0, told_electric = 0, told_threshold = 0, told_minimap = 0, told_save = 0,
    told_engineer = 0, told_movies = 0, told_validate = 0, told_rules = 0;

// ---- UIMD.INI's [UISettings] AllowMultiEngineer and [VersionInfo] (Antares Ares.UISettings.cpp) ----
struct UiSettings {
    bool loaded = false;
    bool allow_multi_engineer = false;
    char mod_name[64] = "";
    char mod_version[64] = "";
    int identifier = 0;
};
UiSettings ui;

UiSettings const &ui_settings()
{
    if (ui.loaded) return ui;
    ui.loaded = true;
    CCINIClass ini;
    CCFileClass file("UIMD.INI");
    bool have = file.Is_Available() && ini.Load(file, false, false);
    if (have) {
        ui.allow_multi_engineer = ini.Get_Bool("UISettings", "AllowMultiEngineer", false);
        ini.Get_String("VersionInfo", "Name", "", ui.mod_name, sizeof ui.mod_name);
        ini.Get_String("VersionInfo", "Version", "", ui.mod_version, sizeof ui.mod_version);
    }
    // Antares: a checksum of the name and the version, unless [VersionInfo] Identifier= says otherwise.
    char both[130];
    snprintf(both, sizeof both, "%s%s", ui.mod_name, ui.mod_version);
    ui.identifier = CRCEngine()(both, (int)strlen(both));
    if (have) ui.identifier = ini.Get_Int("VersionInfo", "Identifier", ui.identifier);
    if (logging())
        fprintf(stderr, "ares: UIMD.INI: AllowMultiEngineer=%s, mod %s (%s) %08X\n", ui.allow_multi_engineer ? "yes" : "no",
            ui.mod_name, ui.mod_version, (unsigned)ui.identifier);
    return ui;
}

// ---- rules ----
AnimTypeClass *electric_death = NULL;
int explode_threshold = 0;

// ---- movies ----
enum { MOVIES_MAX = 256, MOVIE_NAME = 32 };
struct Movie {
    MovieUnlockableInfo info;   // first: the Movies dialog's item data is read as a MovieUnlockableInfo
    char file[MOVIE_NAME];
    char description[MOVIE_NAME];
    bool unlockable;
    bool unlocked;
};
Movie movies[MOVIES_MAX];
int movie_count = 0;

Movie *find_movie(char const *name)
{
    if (!name) return NULL;
    for (int i = 0; i < movie_count; ++i)
        if (!strcasecmp(movies[i].file, name)) return &movies[i];
    return NULL;
}

// ---- skirmish ----
bool multi_engineer_pref = false;
}  // namespace

// ==== Terrain (Antares Ext/Terrain/Hooks.cpp) ====

// TerrainClass::AI before the stage logic (Antares TerrainClass_Update_ForestFire 0x71C7C2): a burning tree
// may set its neighbours alight.
void terrain_spread_fire(TerrainClass *terrain)
{
    double flammability = Rule->TreeFlammability;
    if (!(flammability > 0.0) || !terrain->IsOnFire) return;
    if (Scen->RandomNumber(0, 99) != 0) return;
    CellClass &cell = Map[terrain->Get_Cell()];
    for (int i = 0; i < 8; ++i) {
        CellClass &next = cell.Adjacent_Cell((FacingType)i);
        TerrainClass *tree = next.Cell_Terrain(false);
        if (tree && !tree->IsOnFire && Scen->RandomNumber(1, 0x7FFFFFFF) / 2147483648.0 < flammability) {
            if (tree->Catch_Fire()) say(told_spread, 4, "forest fire spreads to [%s]", tree->Class->Name());
        }
    }
}

// TerrainClass::Take_Damage after the damage (Antares TerrainClass_ReceiveDamage_ForestFire 0x71B99E): a
// Sparky warhead sets the tree alight.
void terrain_damage_ignite(TerrainClass *terrain, int damage, WarheadTypeClass const *warhead)
{
    if (!terrain->IsOnFire && damage > 0 && warhead && warhead->IsSparky) {
        if (terrain->Catch_Fire()) say(told_fire, 4, "[%s] set alight by %s", terrain->Class->Name(), warhead->Name());
    }
}

// ==== Rules (Antares Ext/Rules/Hooks.cpp, Body.cpp) ====

// [AudioVisual] InfantryElectrocuted= and [General] OverlayExplodeThreshold= (Antares RulesExt
// LoadAfterTypeData / LoadBeforeTypeData).
void misc_rules_read(CCINIClass &ini)
{
    char name[64];
    if (ini.Get_String("AudioVisual", "InfantryElectrocuted", "", name, sizeof name) && name[0]
        && strcasecmp(name, "none") != 0) {
        electric_death = AnimTypeClass::Find_Or_Make(name);
    }
    explode_threshold = ini.Get_Int("General", "OverlayExplodeThreshold", explode_threshold);
    say(told_rules, 2, "InfantryElectrocuted=%s, OverlayExplodeThreshold=%d", electric_death ? electric_death->Name() : "(default)",
        explode_threshold);
}

// RulesClass::Objects's end (Antares RulesData_LoadAfterTypeData 0x679CAF): the keys above, then every
// weapon read again now that every type exists.
void misc_rules_after_types(CCINIClass &ini)
{
    misc_rules_read(ini);
    for (int i = 0; i < Weapons.Count(); ++i)
        if (Weapons[i]) Weapons[i]->Read_INI(ini);
}

// InfantryClass::Take_Damage's electrocution death (Antares InfantryClass_ReceiveDamage_ElectricDeath 0x518744).
AnimTypeClass *electric_death_anim()
{
    AnimTypeClass *anim = electric_death;
    if (!anim) {
        int index = (int)AnimTypeClass::From_Name("ELECTRO");
        if (index >= 0 && index < AnimTypes.Count()) anim = AnimTypes[index];
    }
    if (!anim && AnimTypes.Count() > 1) anim = AnimTypes[1];
    say(told_electric, 2, "electrocution death anim %s", anim ? anim->Name() : "(none)");
    return anim;
}

// Explosion_Damage's explosive overlay (Antares DamageArea_ExplodesThreshold 0x48A2D9).
bool overlay_explodes(int damage)
{
    bool goes = damage >= explode_threshold;
    if (!goes) say(told_threshold, 3, "overlay not exploded: %d damage under OverlayExplodeThreshold=%d", damage, explode_threshold);
    return goes;
}

// ==== Actions (Antares Misc/Actions.cpp) ====

// RadarClass::RTacticalClass::Action's allowed actions (Antares RadarClass_GetMouseAction_AllowMinimap 0x653CA6):
// 1 allowed, 0 not, -1 the game's own list (no Ares cursor for the action).
int misc_minimap_action(int action, ObjectClass *object)
{
    int index = cursor_for_action(action, false, (AbstractClass *)object, -1);
    if (index < 0) return -1;
    int const *shape = (int const *)mouse_control(index, NULL);   // MouseStruct: StartFrame, Count, Rate, SmallFrame..
    int allowed = (shape && shape[3] >= 0) ? 1 : 0;
    say(told_minimap, 4, "radar action %d with cursor %d: %s", action, index, allowed ? "allowed" : "not allowed");
    return allowed;
}

// ==== Safeguards (Antares Misc/Bugfixes.Safeguards.cpp) ====

// IsometricTileTypeClass::Load_Tile_Data, an empty tile file (Antares IsometricTileTypeClass_ReadFromFile 0x547043).
void misc_tile_missing(char const *filename, char const *name)
{
    char const *id = name ? name : "?";
    if (strlen(id) > 9) {
        fprintf(stderr, "ares: Maximum allowed length for tile names, excluding the extension, is 9 characters.\n"
            "The tileset using filename '%s' exceeds this limit - the game cannot proceed.\n", filename ? filename : id);
    } else {
        fprintf(stderr, "ares: The tileset '%s' contains a file that could not be loaded for some reason - make sure the "
            "file exists (%s).\n", id, filename ? filename : "?");
    }
    abort();
}

// ==== Saved games (Antares Misc/Savegame.cpp) ====

// Save_Game's version information (Antares Game_Save_SavegameInformation 0x67D04E).
int misc_save_identifier() { return ui_settings().identifier; }

char const *misc_save_exe_name() { return "GAMEMD.EXE + Ares 3.0p1"; }

// LoadOptionsClass::Read_File (Antares LoadOptionsClass_GetFileInfo 0x559F31): a save Ares made for another mod
// is old. Unlike Antares, a save without Ares's mark (made before, or without Ares) is let through as before.
bool misc_save_compatible(int version, char const *exe)
{
    if (!exe || strncmp(exe, "GAMEMD.EXE + Ares", 17) != 0) return true;
    bool same = version == ui_settings().identifier;
    if (!same) say(told_save, 4, "save of another mod (%08X, this one %08X): old", (unsigned)version, (unsigned)ui.identifier);
    return same;
}

// ==== Skirmish (Antares Misc/Skirmish.cpp) ====

// SessionOptionsClass::Read (Antares Game_GetGameTypePrefs_MultiEngineer 0x69801A).
void misc_session_read(CCINIClass &ini, char const *section)
{
    if (!section || strcasecmp(section, "Skirmish") != 0) return;
    multi_engineer_pref = ini.Get_Bool(section, "MultiEngineer", Rule ? Rule->MultiEngineer : false);
}

// SessionOptionsClass::Write (Antares GameMode_SaveGameSettings_MultiEngineer 0x699043).
void misc_session_write(CCINIClass &ini, char const *section)
{
    if (!section || strcasecmp(section, "Skirmish") != 0) return;
    ini.Put_Bool(section, "MultiEngineer", multi_engineer_pref);
}

// The skirmish dialog's start (Antares Skirmish_DialogFunc_MultiEngineer 0x6AD8A4): this port's dialog has no
// MultiEngineer checkbox (Antares adds one), so the saved choice stands.
bool misc_skirmish_multi_engineer()
{
    bool on = ui_settings().allow_multi_engineer && multi_engineer_pref;
    say(told_engineer, 2, "skirmish multi-engineer %s", on ? "on" : "off");
    return on;
}

// ==== Status (Antares Misc/Status.cpp Game_Start 0x531413) ====

void misc_splash_status()
{
    Surface *surface = HiddenSurface;
    if (!surface) return;
    Rect bounds(0, 0, surface->Get_Width(), surface->Get_Height());
    struct Line {
        wchar_t const *text;
        int x, y, red, green;
    } const lines[] = {
        {L"Ares is active.", 10, 500, 0, 255},
        {L"Ares is © The Ares Contributors 2007 - 2021.", 10, 520, 0, 255},
        {L"Ares 3.0p1", 10, 540, 255, 255},
    };
    for (Line const &line : lines) {
        Point2D at(line.x, line.y);
        Simple_Text_Print_Wide(line.text, surface, &bounds, &at, (unsigned)DSurface::Build_Hicolor_Pixel(line.red, line.green, 0), 0,
            (TextPrintType)6, 1);
    }
}

// ==== Movies (Antares Misc/MoviesList.cpp) ====

// Init_Game, after the game's movie list (Antares InitGame_MoviesList 0x52C939): MOVIEMD.INI and the unlocked ones.
void movies_read_list()
{
    movie_count = 0;
    CCINIClass ini;
    CCFileClass file("MOVIEMD.INI");
    if (file.Is_Available() && ini.Load(file, false, false)) {
        int count = ini.Entry_Count("Movies");
        for (int i = 0; i < count && movie_count < MOVIES_MAX; ++i) {
            char const *key = ini.Get_Entry("Movies", i);
            char name[MOVIE_NAME];
            if (!key || !ini.Get_String("Movies", key, "", name, sizeof name) || !name[0] || find_movie(name)) continue;
            Movie &m = movies[movie_count++];
            memset(&m, 0, sizeof m);
            strcpy(m.file, name);
        }
        for (int i = 0; i < movie_count; ++i) {
            Movie &m = movies[i];
            ini.Get_String(m.file, "Description", "", m.description, sizeof m.description);
            m.info.DiskRequired = ini.Get_Int(m.file, "DiskRequired", m.info.DiskRequired);
            m.unlockable = ini.Get_Bool(m.file, "Unlockable", m.unlockable);
        }
    }
    for (int i = 0; i < movie_count; ++i) {
        Movie &m = movies[i];
        m.unlocked = INI_RA2MD.Get_Bool("UnlockedMovies", m.file, m.unlocked);
        m.info.Filename = m.file;
        m.info.Description = m.description;
    }
    say(told_movies, 3, "MOVIEMD.INI: %d movies", movie_count);
}

// OptionsClass::Unlock_Movie's start (Antares GameOptionsClass_UnlockMovieIfNeeded_MoviesList 0x5FBF80).
void movies_unlock(char const *name)
{
    if (Movie *m = find_movie(name)) {
        if (!m->unlocked) say(told_movies, 6, "movie %s unlocked", m->file);
        m->unlocked = true;
    }
}

// OptionsClass::Fill_Movie_List's start (Antares GameOptionsClass_PopulateMovieList 0x5FC000): true when
// MOVIEMD.INI listed movies (the game's own list is then not used).
bool movies_fill(void *list)
{
    HWND window = (HWND)list;
    for (int i = 0; i < movie_count; ++i) {
        Movie &m = movies[i];
        if (m.unlockable && !m.unlocked) continue;
        if (!m.file[0] || !m.description[0]) continue;
        LRESULT item = SendMessage(window, 0x4cd, 0, (LPARAM)StringTable::LoadString(m.description, NULL, "", 0));
        if (item != -1) SendMessage(window, LB_SETITEMDATA, (WPARAM)item, (LPARAM)&m.info);
    }
    return movie_count > 0;
}

// OptionsClass::Save_Settings (Antares Options_SaveToINI_MoviesList 0x5FAFFB): only unlocked ones are written.
void movies_write()
{
    for (int i = 0; i < movie_count; ++i)
        if (movies[i].unlockable && movies[i].unlocked) INI_RA2MD.Put_Bool("UnlockedMovies", movies[i].file, true);
}

// ==== Validation (Antares Misc/Invalidators.cpp INIClass_ReadScenario_ValidateThings 0x687C16) ====

void misc_validate_scenario()
{
    for (int i = 0; i < BuildingTypes.Count(); ++i) {
        BuildingTypeClass *type = BuildingTypes[i];
        if (!type) continue;
        int level = type->Level;
        if (level < 0 || level > Rule->MPBuildLevel) continue;
        if (type->BuildCat == 0) {
            bool combat = type->SuperWeapon != SUPER_NONE || type->IsBaseDefense || type->IsWall;
            type->BuildCat = combat ? 5 : 4;
            say(told_validate, 10, "Building Type [%s] does not have a valid BuildCat set! It was reset to %s", type->Name(),
                combat ? "Combat" : "Infrastructure");
        }
    }
    if (!logging()) return;
    for (int i = 0; i < Weapons.Count(); ++i) {
        WeaponTypeClass const *weapon = Weapons[i];
        if (!weapon) continue;
        if (!weapon->WarheadPtr) say(told_validate, 20, "Weapon [%s] has no Warhead!", weapon->Name());
        if (!weapon->Bullet) say(told_validate, 20, "Weapon [%s] has no Projectile!", weapon->Name());
    }
    struct Limited {
        char const *name;
        int count;
    } const limited[] = {{"BuildingTypes", BuildingTypes.Count()}, {"VehicleTypes", UnitTypes.Count()},
        {"InfantryTypes", InfantryTypes.Count()}, {"AircraftTypes", AircraftTypes.Count()}};
    for (Limited const &l : limited)
        if (l.count > 512) say(told_validate, 24, "The [%s] list contains more than 512 entries (%d).", l.name, l.count);
    for (int i = 0; i < Rule->BuildConst.Count(); ++i)
        if (Rule->BuildConst[i] && !Rule->BuildConst[i]->CanAIBuildThis)
            say(told_validate, 26, "[AI]BuildConst= includes [%s], which doesn't have AIBuildThis=yes!", Rule->BuildConst[i]->Name());
    if (OverlayTypes.Count() > 255) say(told_validate, 28, "Only 255 OverlayTypes are supported (%d).", OverlayTypes.Count());
}
}  // namespace ares
