// SPDX-License-Identifier: BSD-4-Clause
// Ares's mouse cursors in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Enum/CursorTypes.cpp, the MouseClass hooks 0x5BDB90/0x5BDBC4/0x5BDC1B/0x5BDC8C/
// 0x5BDDC8/0x5BE974/0x5BE994; Misc/Actions.cpp DisplayClass_SetAction_CustomCursor 0x4AB35A and
// MouseClass_Update_Reset 0x5BDDC0; Ext/Techno/Hooks.Cursor.cpp 0x6FFEC0/0x700600/0x7000CD/0x70055D/
// 0x700AA8/0x51E710/0x73FDBD; Ext/Infantry/Hooks.Saboteur.cpp 0x51EE6B; Ext/SWType/Body.cpp GetAction),
// Copyright (c) 2008+, All Ares Contributors.
//   [MouseCursors] Name=Frame,Count,Interval,MiniFrame,MiniCount,HotSpotX,HotSpotY (Left/Center/Right,
//   Top/Middle/Bottom), or Name=OtherName (a copy): the game's 86 cursors by Ares's names, Ares's nine
//   extras (Tote, EngineerDamage, TogglePower, NoTogglePower, InfantryHeal, UnitRepair, TakeVehicle,
//   Sabotage, RepairTrench: 86..94) and any new name (95 on). Redefining a game name changes that cursor.
//   Mental Omega defines ~110 (RULESMO.INI [MouseCursors]).
//   [TechnoType] Cursor.Move=, Cursor.NoMove=, Cursor.Deploy= (Self and AreaAttack), Cursor.NoDeploy=:
//   the selected unit's cursors; Cursor.Enter= (Enter and Repair), Cursor.NoEnter=: the target's.
//   [BuildingType] Cursor.Spy=: what a spy shows over the building.
//   [WeaponType] Cursor.Attack=, Cursor.AttackOutOfRange=: the weapon the single selected unit would use.
//   [SuperWeaponType] Cursor=, NoCursor=, SW.FireIntoShroud= (no: NoCursor over shroud, and no launch there).
//   Heal (infantry healers) and GRepair (vehicles mending units) show InfantryHeal/UnitRepair.
// An unset key leaves the game's cursor for the action. Indices past 85 go only through this table
// (the MouseClass rows in mouse.cpp), so nothing else indexes by them.
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "action.hh"
#include "building.h"
#include "builtype.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "_map.h"
#include "object.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "weapon.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { VANILLA = 86, EXTRA = 9, MOST = 512, HOT_CENTER = 12345, HOT_MAX = 54321, NAME_LEN = 32 };
enum { F_FRAME = 1, F_COUNT = 2, F_RATE = 4, F_MINI = 8, F_MINI_COUNT = 16, F_HOT_X = 32, F_HOT_Y = 64 };

// The layout of MouseClass::MouseStruct (mouse.h): the rows hand this table out in its place.
struct Shape { int frame, count, rate, mini, mini_count, x, y; };

struct Entry {
    char name[NAME_LEN];
    int alias;      // >= 0: a copy of that entry (Name=OtherName), before the own fields
    unsigned mask;  // the fields the INI gave
    Shape own;
};

char const *const vanilla_names[VANILLA] = {
    "Default", "MoveN", "MoveNE", "MoveE", "MoveSE", "MoveS", "MoveSW", "MoveW", "MoveNW", "NoMoveN",
    "NoMoveNE", "NoMoveE", "NoMoveSE", "NoMoveS", "NoMoveSW", "NoMoveW", "NoMoveNW", "Select", "Move",
    "NoMove", "Attack", "AttackOutOfRange", "CUR_16", "DesolatorDeploy", "CUR_18", "Enter", "NoEnter",
    "Deploy", "NoDeploy", "CUR_1D", "Sell", "SellUnit", "NoSell", "Repair", "EngineerRepair", "NoRepair",
    "CUR_24", "Disguise", "IvanBomb", "MindControl", "RemoveSquid", "Crush", "SpyTech", "SpyPower",
    "CUR_2C", "GIDeploy", "CUR_2E", "Paradrop", "CUR_30", "CUR_31", "LightningStorm", "Detonate",
    "Demolish", "Nuke", "CUR_36", "Power", "CUR_38", "IronCurtain", "Chronosphere", "Disarm", "CUR_3C",
    "Scroll", "ScrollESW", "ScrollSW", "ScrollNSW", "ScrollNW", "ScrollNEW", "ScrollNE", "ScrollNES",
    "ScrollES", "CUR_46", "AttackMove", "CUR_48", "InfantryAbsorb", "NoMindControl", "CUR_4B", "CUR_4C",
    "CUR_4D", "Beacon", "ForceShield", "NoForceShield", "GeneticMutator", "AirStrike", "PsychicDominator",
    "PsychicReveal", "SpyPlane",
};
// Ares's extras after the game's table: the entry each copies (-1: the infantry heal cross, frame 355).
struct Extra { char const *name; int source; };
Extra const extras[EXTRA] = {
    {"Tote", 54}, {"EngineerDamage", 51}, {"TogglePower", 55}, {"NoTogglePower", 60}, {"InfantryHeal", -1},
    {"UnitRepair", 33}, {"TakeVehicle", 25}, {"Sabotage", 25}, {"RepairTrench", 33},
};
enum { INFANTRY_HEAL = VANILLA + 4, UNIT_REPAIR = VANILLA + 5, DISALLOWED = 60 };

Entry entries[MOST];
Shape shapes[MOST];  // the shape handed out per index, made again at each ask
int count = 0;
bool rules_read = false;
Shape const *vanilla = nullptr;  // MouseClass::MouseControl, handed in by the mouse.cpp rows
int logged = 0;

bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") != nullptr; }

void defaults()
{
    memset(entries, 0, sizeof entries);
    count = 0;
    for (int i = 0; i < VANILLA; ++i) {
        strncpy(entries[count].name, vanilla_names[i], NAME_LEN - 1);
        entries[count++].alias = -1;
    }
    for (int i = 0; i < EXTRA; ++i) {
        strncpy(entries[count].name, extras[i].name, NAME_LEN - 1);
        entries[count++].alias = -1;
    }
}

int find(char const *name)
{
    if (!count) defaults();
    for (int i = 0; i < count; ++i)
        if (!strcasecmp(entries[i].name, name)) return i;
    return -1;
}

// The cursor before the INI's own fields: its alias, the game's, an extra's source, or Ares's blank.
Shape base(int i, int depth);

Shape resolved(int i, int depth)
{
    Shape s = base(i, depth);
    Entry const &e = entries[i];
    if (e.mask & F_FRAME) s.frame = e.own.frame;
    // MouseClass::AI takes the frame modulo the counts: none below one from the INI.
    if (e.mask & F_COUNT) s.count = e.own.count < 1 ? 1 : e.own.count;
    if (e.mask & F_RATE) s.rate = e.own.rate;
    if (e.mask & F_MINI) s.mini = e.own.mini;
    if (e.mask & F_MINI_COUNT) s.mini_count = e.own.mini_count < 1 ? 1 : e.own.mini_count;
    if (e.mask & F_HOT_X) s.x = e.own.x;
    if (e.mask & F_HOT_Y) s.y = e.own.y;
    return s;
}

Shape base(int i, int depth)
{
    Entry const &e = entries[i];
    if (e.alias >= 0 && e.alias != i && depth < 8) return resolved(e.alias, depth + 1);
    if (i < VANILLA) {
        if (vanilla) {
            Shape s = vanilla[i];
            s.rate = residual_cursor_rate(i, s.rate);   // ares_residual.cpp
            return s;
        }
        Shape s = {0, 1, 0, -1, 1, 0, 0};
        return s;
    }
    if (i < VANILLA + EXTRA) {
        int source = extras[i - VANILLA].source;
        if (source >= 0) return base(source, depth + 1);
        Shape heal = {355, 1, 0, -1, -1, HOT_CENTER, HOT_CENTER};
        return heal;
    }
    Shape blank = {0, 1, 0, -1, -1, 0, 0};
    return blank;
}

int hot_spot(char const *word, int fallback)
{
    while (*word == ' ' || *word == '\t') ++word;
    if (!strncasecmp(word, "left", 4) || !strncasecmp(word, "top", 3)) return 0;
    if (!strncasecmp(word, "center", 6) || !strncasecmp(word, "middle", 6)) return HOT_CENTER;
    if (!strncasecmp(word, "right", 5) || !strncasecmp(word, "bottom", 6)) return HOT_MAX;
    return fallback;
}

void read_entry(Entry &e, char *text)
{
    while (*text == ' ' || *text == '\t') ++text;
    int other = find(text);
    if (other >= 0) {
        e.alias = other;
        e.mask = 0;
        return;
    }
    int *fields[5] = {&e.own.frame, &e.own.count, &e.own.rate, &e.own.mini, &e.own.mini_count};
    unsigned bits[7] = {F_FRAME, F_COUNT, F_RATE, F_MINI, F_MINI_COUNT, F_HOT_X, F_HOT_Y};
    int n = 0;
    for (char *part = strtok(text, ","); part && n < 7; part = strtok(NULL, ","), ++n) {
        if (n < 5) {
            char *end = NULL;
            long v = strtol(part, &end, 10);
            if (end == part) continue;
            *fields[n] = (int)v;
        } else if (n == 5) {
            int v = hot_spot(part, -1);
            if (v < 0) continue;
            e.own.x = v;
        } else {
            int v = hot_spot(part, -1);
            if (v < 0) continue;
            e.own.y = v;
        }
        e.mask |= bits[n];
    }
}

// A cursor key: the named cursor's index, -1 left unset (blank), or the earlier value (no such cursor).
int read_cursor(CCINIClass &ini, char const *section, char const *key, int value)
{
    char text[NAME_LEN + 32];
    if (!ini.Get_String(section, key, "", text, sizeof text)) return value;
    char *name = text;
    while (*name == ' ' || *name == '\t') ++name;
    if (!*name) return -1;
    int index = find(name);
    if (index >= 0) return index;
    if (rules_read && log_on()) fprintf(stderr, "ares: [%s] %s=%s: no such cursor in [MouseCursors]\n", section, key, name);
    return value;
}

struct TypeCursors { int move = -1, no_move = -1, deploy = -1, no_deploy = -1, enter = -1, no_enter = -1, spy = -1; };
struct WeaponCursors { int attack = -1, out_of_range = -1; };
struct SuperCursors { int cursor = -1, no_cursor = -1; bool into_shroud = true; };
ExtMap<TechnoTypeClass, TypeCursors> types;
ExtMap<WeaponTypeClass, WeaponCursors> weapons;
ExtMap<SuperWeaponTypeClass, SuperCursors> supers;

// The cursor per action the selected unit's What_Action set this frame (Antares CursorType::ActionCursors);
// -1 the game's.
int overrides[ACTION_COUNT];
bool overrides_ready = false;

void set_override(int action, int index)
{
    if (action >= 0 && action < ACTION_COUNT) overrides[action] = index;
}

int override_for(int action)
{
    if (!overrides_ready || action < 0 || action >= ACTION_COUNT) return -1;
    return overrides[action];
}

int heal_cursor(ObjectClass const *target)
{
    TechnoTypeClass const *type = target->Techno_Type_Class();
    return ((type && type->Organic) || target->Fetch_RTTI() == RTTI_INFANTRY) ? INFANTRY_HEAL : UNIT_REPAIR;
}

int note(int action, int index, char const *why)
{
    if (index >= 0 && logged < 12 && log_on()) {
        ++logged;
        fprintf(stderr, "ares: cursor for action %d: %s (%d, %s)\n", action, index < count ? entries[index].name : "?", index, why);
    }
    return index;
}
}  // namespace

// RulesClass::Objects's start: [MouseCursors] (the rules start the table again; a map's or mod's add to it).
void cursor_read_rules(CCINIClass &ini)
{
    if (&ini == RuleINI || !count) defaults();
    char const *section = "MouseCursors";
    int n = ini.Entry_Count(section);
    char text[256];
    // Ares allocates every name in the section first, then reads each (so a copy may name a later one).
    for (int i = 0; i < n; ++i) {
        char const *name = ini.Get_Entry(section, i);
        if (!name || !*name || find(name) >= 0 || count >= MOST) continue;
        Entry &e = entries[count++];
        memset(&e, 0, sizeof e);
        strncpy(e.name, name, NAME_LEN - 1);
        e.alias = -1;
    }
    for (int i = 0; i < n; ++i) {
        char const *name = ini.Get_Entry(section, i);
        int index = name ? find(name) : -1;
        if (index < 0 || !ini.Get_String(section, name, "", text, sizeof text) || !text[0]) continue;
        read_entry(entries[index], text);
    }
    rules_read = true;
    if (n && log_on()) fprintf(stderr, "ares: [MouseCursors] %d read, %d cursors in all\n", n, count);
}

// MouseClass (mouse.cpp): the cursor's shape for an index, over the game's MouseControl (the game's own for
// an index the INI did not touch; Default for one out of range).
void const *mouse_control(int mouse, void const *game_table)
{
    if (game_table) vanilla = (Shape const *)game_table;
    if (!count) defaults();
    if (mouse < 0 || mouse >= count) mouse = 0;
    shapes[mouse] = resolved(mouse, 0);   // one slot per index: a caller may hold one while asking again
    return &shapes[mouse];
}

// TechnoTypeClass::Read_INI's end (Antares TechnoTypeExt / BuildingTypeExt LoadFromINIFile).
void cursor_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char probe[8];
    bool any = false;
    static char const *const keys[] = {"Cursor.Move", "Cursor.NoMove", "Cursor.Deploy", "Cursor.NoDeploy", "Cursor.Enter", "Cursor.NoEnter", "Cursor.Spy"};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys && !any; ++i)
        if (ini.Get_String(section, keys[i], "", probe, sizeof probe) && (i < 6 || type.Fetch_RTTI() == RTTI_BUILDINGTYPE)) any = true;
    TypeCursors *c = any ? types.find_or_make(&type) : types.find(&type);
    if (!c) return;
    c->move = read_cursor(ini, section, "Cursor.Move", c->move);
    c->no_move = read_cursor(ini, section, "Cursor.NoMove", c->no_move);
    c->deploy = read_cursor(ini, section, "Cursor.Deploy", c->deploy);
    c->no_deploy = read_cursor(ini, section, "Cursor.NoDeploy", c->no_deploy);
    c->enter = read_cursor(ini, section, "Cursor.Enter", c->enter);
    c->no_enter = read_cursor(ini, section, "Cursor.NoEnter", c->no_enter);
    if (type.Fetch_RTTI() == RTTI_BUILDINGTYPE) c->spy = read_cursor(ini, section, "Cursor.Spy", c->spy);
}

void cursor_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// WeaponTypeClass::Read_INI (Antares WeaponTypeExt::LoadFromINIFile).
void cursor_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    char const *section = weapon.Name();
    char probe[8];
    bool any = ini.Get_String(section, "Cursor.Attack", "", probe, sizeof probe) || ini.Get_String(section, "Cursor.AttackOutOfRange", "", probe, sizeof probe);
    WeaponCursors *c = any ? weapons.find_or_make(&weapon) : weapons.find(&weapon);
    if (!c) return;
    c->attack = read_cursor(ini, section, "Cursor.Attack", c->attack);
    c->out_of_range = read_cursor(ini, section, "Cursor.AttackOutOfRange", c->out_of_range);
}

void cursor_weapon_removed(WeaponTypeClass const *weapon) { weapons.remove(weapon); }

// SuperWeaponTypeClass::Read_INI's end, from super_read_type (Antares SWTypeExt LoadFromINIFile).
void cursor_read_super(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char probe[8];
    bool any = ini.Get_String(section, "Cursor", "", probe, sizeof probe) || ini.Get_String(section, "NoCursor", "", probe, sizeof probe) ||
               ini.Get_String(section, "SW.FireIntoShroud", "", probe, sizeof probe);
    SuperCursors *c = any ? supers.find_or_make(&type) : supers.find(&type);
    if (!c) return;
    c->cursor = read_cursor(ini, section, "Cursor", c->cursor);
    c->no_cursor = read_cursor(ini, section, "NoCursor", c->no_cursor);
    c->into_shroud = ini.Get_Bool(section, "SW.FireIntoShroud", c->into_shroud);
}

void cursor_super_removed(AbstractTypeClass const *type) { supers.remove((SuperWeaponTypeClass const *)type); }

// DisplayClass::Mouse_Left_Release: whether the superweapon may be fired at the cell (SW.FireIntoShroud=no:
// not into shroud; Antares SWTypeExt::GetAction / CanFireAt).
bool super_fire_allowed(SuperWeaponTypeClass const *type, Cell const &cell)
{
    if (type && !super_can_fire_at(type, PlayerPtr, cell)) return false;
    SuperCursors const *c = type ? supers.find(type) : nullptr;
    if (!c || c->into_shroud) return true;
    Coord coord = cell.As_Coord();
    coord.Z = Map.Get_Height_GL(coord);
    return !Map.Is_Shrouded(coord);
}

// MouseClass::AI's start (Antares MouseClass_Update_Reset 0x5BDDC0): last frame's per-action cursors go.
void cursor_clear_actions()
{
    for (int i = 0; i < ACTION_COUNT; ++i) overrides[i] = -1;
    overrides_ready = true;
}

// TechnoClass::What_Action(object)'s start (Antares 0x6FFEC0, 0x7000CD; the spy's 0x51EE6B; the healers'
// 0x51E710, 0x73FDBD): the cursors for what the selected unit would do to the object. The derived classes'
// What_Action call this one first, so it sets every action it knows (unset: the game's).
void cursor_techno_object(TechnoClass const *techno, ObjectClass const *object)
{
    cursor_clear_actions();
    if (!techno) return;
    TypeCursors const *mine = types.find(techno->Techno_Type_Class());
    if (mine) {
        set_override(ACTION_MOVE, mine->move);
        set_override(ACTION_NOMOVE, mine->no_move);
        set_override(ACTION_SELF, mine->deploy);
        set_override(ACTION_AREA_ATTACK, mine->deploy);
        set_override(ACTION_NO_DEPLOY, mine->no_deploy);
    }
    if (!object) return;
    TechnoTypeClass const *target_type = object->Is_Techno() ? object->Techno_Type_Class() : nullptr;
    TypeCursors const *theirs = target_type ? types.find(target_type) : nullptr;
    if (theirs) {
        set_override(ACTION_ENTER, theirs->enter);
        set_override(ACTION_REPAIR, theirs->enter);
        set_override(ACTION_NO_ENTER, theirs->no_enter);
    }
    RTTIType rtti = techno->Fetch_RTTI();
    if (rtti == RTTI_INFANTRY && object->Fetch_RTTI() == RTTI_BUILDING && theirs && theirs->spy >= 0) {
        InfantryClass const *spy = (InfantryClass const *)techno;
        BuildingClass const *building = (BuildingClass const *)object;
        HouseClass const *owner = building->Owner_HouseClass();
        if (spy->Class && spy->Class->IsAgent && ((BuildingTypeClass const *)target_type)->Spyable &&
            !(owner && techno->House && techno->House->Is_Ally(owner)))
            set_override(ACTION_CAPTURE, theirs->spy);
    }
    if (object->Is_Techno() && object != techno) {
        if (rtti == RTTI_INFANTRY) set_override(ACTION_HEAL, heal_cursor(object));
        else if (rtti == RTTI_UNIT && object->Fetch_RTTI() != RTTI_BUILDING) set_override(ACTION_GREPAIR, heal_cursor(object));
    }
}

// UnitClass::What_Action, a bunkered unit's self-deploy (Antares 0x7400F0, ares_rtechno.cpp's row): the
// bunker's Cursor.Deploy.
void cursor_bunker_deploy(TechnoTypeClass const *bunker)
{
    TypeCursors const *c = bunker ? types.find(bunker) : nullptr;
    set_override(ACTION_SELF, c ? c->deploy : -1);
}

// TechnoClass::What_Action(cell)'s start (Antares 0x700600).
void cursor_techno_cell(TechnoClass const *techno)
{
    cursor_clear_actions();
    if (!techno) return;
    TypeCursors const *mine = types.find(techno->Techno_Type_Class());
    if (!mine) return;
    set_override(ACTION_MOVE, mine->move);
    set_override(ACTION_NOMOVE, mine->no_move);
    set_override(ACTION_SELF, mine->deploy);
    set_override(ACTION_AREA_ATTACK, mine->deploy);
    set_override(ACTION_NO_DEPLOY, mine->no_deploy);
}

// DisplayClass::Mouse_Left_Up, before the game's action-to-cursor switch (Antares 0x4AB35A): the cursor for the
// action, or -1 for the game's. shadow: the cell is shrouded; super: the superweapon being aimed (IsTargettingMode).
int cursor_for_action(int action, bool shadow, AbstractClass *target, int super)
{
    // A superweapon being aimed: its Cursor= / NoCursor= (Antares SWTypeExt::GetAction).
    if (super >= 0 && super < SuperWeaponTypes.Count() && SuperWeaponTypes[super] && (int)SuperWeaponTypes[super]->Action == action) {
        if (SuperCursors const *c = supers.find(SuperWeaponTypes[super])) {
            if (shadow && !c->into_shroud) return note(action, c->no_cursor >= 0 ? c->no_cursor : DISALLOWED, "superweapon, shroud");
            if (c->cursor >= 0) return note(action, c->cursor, "superweapon");
        }
        return -1;
    }
    if (shadow) {
        // Over shroud the game shows a move cursor for move, attack and (MoveToShroud) no-move; Ares remaps
        // the same way and then takes the remapped action's cursor (RemapShroudedAction).
        switch (action) {
        case ACTION_MOVE:
        case ACTION_ATTACK:
            return note(action, override_for(ACTION_MOVE), "shroud");
        case ACTION_NOMOVE:
            if (CurrentObject.Count() && CurrentObject[0]->Is_Techno() && ((TechnoClass *)CurrentObject[0])->Techno_Type_Class()->IsMoveToShroud)
                return note(action, override_for(ACTION_MOVE), "shroud");
            return note(action, override_for(ACTION_NOMOVE), "shroud");
        case ACTION_NO_ENTER:
        case ACTION_NO_ENTER_TUNNEL:
            return note(action, override_for(ACTION_NO_ENTER), "shroud");
        case ACTION_NO_DEPLOY:
            return note(action, override_for(ACTION_NO_DEPLOY), "shroud");
        default:
            return -1;
        }
    }
    if (action == ACTION_ATTACK) {
        // The weapon the one selected unit would use: Cursor.Attack in range, Cursor.AttackOutOfRange out of it
        // (Antares 0x70055D / 0x700AA8 and the out-of-range test in 0x4AB35A). More than one selected: the game's.
        if (!target || CurrentObject.Count() != 1 || !CurrentObject[0]->Is_Techno()) return -1;
        TechnoClass *techno = (TechnoClass *)CurrentObject[0];
        WeaponDataStruct const *data = techno->Get_Class_Weapon_Data(techno->What_Weapon_Should_I_Use(target));
        WeaponCursors const *c = (data && data->Weapon) ? weapons.find(data->Weapon) : nullptr;
        if (!c) return -1;
        bool close = techno->IsCloseEnoughToAttack(target);
        return note(action, close ? c->attack : c->out_of_range, close ? "weapon" : "weapon, out of range");
    }
    return note(action, override_for(action), "type");
}
}  // namespace ares
