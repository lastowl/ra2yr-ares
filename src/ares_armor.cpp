// SPDX-License-Identifier: BSD-4-Clause
// Ares's custom armour types and warhead Versus in the native Yuri's Revenge (ares/README.md):
// ported from Antares (vendor/antares/src/Enum/ArmorTypes.cpp, Ext/WarheadType/Body.cpp,
// Ext/WarheadType/Hooks.Verses.cpp), Copyright (c) 2008+, All Ares Contributors.
//   [ArmorTypes] name=<base armour or a Verses value>: a new armour, after the game's eleven.
//   [<warhead>] Verses=..., Versus.<armour>=<value>, Versus.<armour>.ForceFire/.Retaliate/
//   .PassiveAcquire: what the warhead does to each armour, and whether it may be forced to fire,
//   retaliate or pick that armour as a target by itself.
#include "always.h"
#include "ccini.h"
#include "warhead.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct Armor {
    char name[32];
    int default_index;     // a base armour whose Verses a warhead copies, or -1
    Verses default_verses; // else this
};
Armor *armors = nullptr;
int armor_count = 0;
int armor_room = 0;

int find_armor(char const *name)
{
    if (!name) return -1;
    for (int i = 0; i < armor_count; ++i)
        if (!stricmp(armors[i].name, name)) return i;
    return -1;
}

int add_armor(char const *name)
{
    int found = find_armor(name);
    if (found != -1) return found;
    if (armor_count == armor_room) {
        armor_room = armor_room ? armor_room * 2 : 32;
        armors = (Armor *)realloc(armors, armor_room * sizeof(Armor));
    }
    Armor &a = armors[armor_count];
    memset(&a, 0, sizeof a);
    strncpy(a.name, name, sizeof a.name - 1);
    a.default_index = -1;
    a.default_verses = Verses();
    return armor_count++;
}

void add_defaults()
{
    static char const *const names[] = {"none", "flak", "plate", "light", "medium", "heavy",
                                        "wood", "steel", "concrete", "special_1", "special_2"};
    for (char const *n : names) add_armor(n);
}

// Conversions::Str2Armor: "<n>%" or a fraction; 0%/1%/2% (or <= 0, 0.01, 0.02) also turn off
// forced fire, retaliation and passive acquiring, each including the next.
Verses parse_verses(char const *text)
{
    Verses v;
    if (!text) { v.value = 0.0; return v; }
    if (strchr(text, '%')) {
        if (strlen(text) == 2) {
            switch (*text) {
            case '0': v.force_fire = false; // fall through
            case '1': v.retaliate = false;  // fall through
            case '2': v.passive_acquire = false; break;
            }
        }
        v.value = atoi(text) * 0.01;
    } else {
        v.value = atof(text);
        if (v.value <= 0.02 + 1e-6) v.passive_acquire = false;
        if (v.value <= 0.01 + 1e-6) v.retaliate = false;
        if (v.value <= 0.0 + 1e-6) v.force_fire = false;
    }
    return v;
}

struct WarheadExt {
    Verses *verses = nullptr;
    int count = 0;
    bool read = false;   // warhead_read_ini has run: the new armours' entries were seeded from its Verses
    WarheadExt()
    {
        verses = (Verses *)malloc(11 * sizeof(Verses));
        for (int i = 0; i < 11; ++i) verses[i] = Verses();
        count = 11;
    }
    ~WarheadExt() { free(verses); }
};
ExtMap<WarheadTypeClass, WarheadExt> warhead_exts;

// ArmorType::GrowForWarhead: one entry an armour, the new ones from their base armour or default.
void grow(WarheadExt &ext)
{
    if (ext.count >= armor_count) return;
    ext.verses = (Verses *)realloc(ext.verses, armor_count * sizeof(Verses));
    while (ext.count < armor_count) {
        Armor const &a = armors[ext.count];
        ext.verses[ext.count] = a.default_index == -1 || a.default_index >= ext.count
            ? a.default_verses : ext.verses[a.default_index];
        ++ext.count;
    }
}

WarheadExt &warhead_ext(WarheadTypeClass const *warhead)
{
    WarheadExt *ext = warhead_exts.find_or_make(warhead);
    grow(*ext);
    return *ext;
}

bool log_on()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}
}  // namespace

// RulesClass::Objects, first (Antares RulesData_LoadBeforeTypeData, 0x679A15): [ArmorTypes].
void armor_types_read_ini(CCINIClass &ini)
{
    if (!armor_count) add_defaults();
    static char const section[] = "ArmorTypes";
    int keys = ini.Entry_Count(section);
    for (int i = 0; i < keys; ++i) {
        char const *key = ini.Get_Entry(section, i);
        if (key) add_armor(key);
    }
    if (!keys) return;
    for (int i = 0; i < armor_count; ++i) {
        char buffer[0x40];
        if (!ini.Get_String(section, armors[i].name, "", buffer, sizeof buffer) && !ini.Is_Present(section, armors[i].name))
            continue;
        armors[i].default_index = find_armor(buffer);
        armors[i].default_verses = parse_verses(buffer);
    }
    if (log_on()) fprintf(stderr, "ares: %d armour types (%d from [ArmorTypes])\n", armor_count, armor_count - 11);
}

int armor_types_count() { return armor_count; }

// CCINIClass::Get_ArmorType (Antares ArmorType_FindIndex, 0x4753F0).
int armor_from_ini(CCINIClass const &ini, char const *section, char const *entry, int fallback)
{
    if (!armor_count) add_defaults();
    char buffer[0x20];
    char const *title = fallback >= 0 && fallback < armor_count ? armors[fallback].name : "none";
    ini.Get_String(section, entry, title, buffer, sizeof buffer);
    int index = find_armor(buffer);
    if (index == -1) {
        if (log_on()) fprintf(stderr, "ares: [%s] %s=%s is not an armour type\n", section, entry, buffer);
        return 0;
    }
    return index;
}

char const *armor_name(int armor)
{
    if (!armor_count) add_defaults();
    return armor >= 0 && armor < armor_count ? armors[armor].name : "none";
}

// WarheadTypeExt::ExtData::LoadFromINIFile: Verses (the first eleven), then Versus.<armour>.
void warhead_read_ini(WarheadTypeClass &warhead, CCINIClass &ini)
{
    if (!armor_count) add_defaults();
    // Antares: the extension starts with the eleven Verses; Verses= is parsed into them first, then the
    // new armours are added (ArmorType::GrowForWarhead), each copying its base armour's entry as just read
    // ([ArmorTypes] drone=light: a warhead's Verses for light, unless Versus.drone= says otherwise). Grown
    // before the parse (as here until 2026-12-18), every new armour took the base's 100% default: a repair
    // warhead (Red Resurrection's EmergencyRepairWH, -100% against light) hurt a navy_light (=light) unit
    // by its full damage, and 0% warheads hurt custom armours.
    WarheadExt &ext = *warhead_exts.find_or_make(&warhead);
    if (!ext.read) {
        if (ext.count > 11) ext.count = 11;   // grown by a lookup before its first read: seeded again below
        ext.read = true;
    }
    char const *section = warhead.Name();
    char buffer[0x400];
    if (ini.Get_String(section, "Verses", "", buffer, sizeof buffer) > 0) {
        int index = 0;
        for (char *cur = strtok(buffer, ","); cur && index < 11; cur = strtok(nullptr, ","))
            ext.verses[index++] = parse_verses(cur);
    }
    grow(ext);
    char key[0x80];
    char value[0x20];
    for (int i = 0; i < armor_count; ++i) {
        Verses &v = ext.verses[i];
        snprintf(key, sizeof key, "Versus.%s", armors[i].name);
        if (ini.Get_String(section, key, "", value, sizeof value) > 0) v = parse_verses(value);
        snprintf(key, sizeof key, "Versus.%s.ForceFire", armors[i].name);
        v.force_fire = ini.Get_Bool(section, key, v.force_fire);
        snprintf(key, sizeof key, "Versus.%s.Retaliate", armors[i].name);
        v.retaliate = ini.Get_Bool(section, key, v.retaliate);
        snprintf(key, sizeof key, "Versus.%s.PassiveAcquire", armors[i].name);
        v.passive_acquire = ini.Get_Bool(section, key, v.passive_acquire);
    }
    warhead_read_more(warhead, ini);
    emp_read_warhead(warhead, ini);
    attach_read_warhead(warhead, ini);
    curtain_read_warhead(warhead, ini);
    visual_read_warhead(warhead, ini);
    kill_driver_read_warhead(warhead, ini);
    trigger_read_warhead(warhead, ini);
    keys_read_warhead(warhead, ini);
    weapons_read_warhead(warhead, ini);
    fx_read_warhead(warhead, ini);
}

void warhead_removed(WarheadTypeClass const *warhead) { warhead_exts.remove(warhead); emp_warhead_removed(warhead); attach_warhead_removed(warhead); curtain_warhead_removed(warhead); visual_warhead_removed(warhead); kill_driver_warhead_removed(warhead); trigger_warhead_removed(warhead); keys_warhead_removed(warhead); warhead_more_removed(warhead); weapons_warhead_removed(warhead); fx_warhead_removed(warhead); }

Verses const &verses(WarheadTypeClass const *warhead, int armor)
{
    static Verses none;
    if (!warhead) return none;
    WarheadExt &ext = warhead_ext(warhead);
    if (armor < 0 || armor >= ext.count) return none;
    return ext.verses[armor];
}
}  // namespace ares
