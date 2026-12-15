// SPDX-License-Identifier: BSD-4-Clause
// Ares's INI file extensions in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Includes.cpp CCINIClass_ReadCCFile1/2 0x474200/0x474314, Misc/IniIndex.cpp
// INIClass_Parse_Override 0x5260D9, Misc/IniIteratorChar.cpp INIClass_Parse_IteratorChar1/2 0x5260A2/0x525D23,
// Misc/IniSectionIncludes.cpp INIClass_Parse_IniSectionIncludes_PreProcess1/2 0x525CA5/0x525DDB and
// _CopySection1/2 0x525C28/0x525E44), Copyright (c) 2008+, All Ares Contributors.
//   [#include] 1=other.ini ...: each file named there is read into the same INI after the one that names it
//     (and the files those name in turn); a file is read once per top-level load.
//   +=value: each key "+" in any section becomes var_0, var_1, ... (Ares's list iterator), so lists like
//     [BuildingTypes] can be added to without numbering.
//   [Child]:[Parent]: the section starts as a copy of [Parent] (read before it, in this or an earlier file);
//     its own keys then replace the copied ones.
//   A key given twice in one section: the later one wins (the game kept both and found either).
// Mental Omega uses none of these; Red Resurrection and other Ares mods do.
#include "always.h"
#include "ini.h"
#include "ccini.h"
#include "ccfile.h"
#include "xstraw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }
int told_include = 0, told_iterator = 0, told_inherit = 0, told_override = 0;

// Includes::LoadedINIFiles / LastReadIndex: the files read during one top-level load.
enum { LOADED_MAX = 128, INC_NAME_MAX = 64 };
char loaded[LOADED_MAX][INC_NAME_MAX];
int loaded_count = 0;
int depth = 0;
int last_read = 0;

bool was_loaded(char const *name)
{
    for (int i = 0; i < loaded_count; ++i)
        if (!strcasecmp(loaded[i], name)) return true;
    return false;
}

void remember(char const *name)
{
    if (!name || !name[0] || loaded_count >= LOADED_MAX) return;
    strncpy(loaded[loaded_count], name, INC_NAME_MAX - 1);
    loaded[loaded_count][INC_NAME_MAX - 1] = '\0';
    ++loaded_count;
}

// IniIteratorChar::iteratorValue: one counter for every file read.
int iterator_value = 0;

char *skip_blanks(char *text)
{
    while (*text && (unsigned char)*text <= ' ') ++text;
    return text;
}
}  // namespace

// CCINIClass::Load(FileClass &)'s place (Antares CCINIClass_ReadCCFile1/2): the file, then its [#include]s.
int ini_load_with_includes(CCINIClass &ini, FileClass &file, bool withdigest, bool loadcomments)
{
    if (depth == 0) {
        loaded_count = 0;
        last_read = 0;
    }
    remember(file.File_Name());
    ++depth;
    int ok;
    {
        FileStraw straw(file);
        ok = ini.Load(straw, withdigest, loadcomments);
    }
    char const *section = "#include";
    for (int count = ini.Entry_Count(section); last_read < count; count = ini.Entry_Count(section)) {
        char const *key = ini.Get_Entry(section, last_read++);
        char name[INC_NAME_MAX];
        name[0] = '\0';
        if (!key || !ini.Get_String(section, key, "", name, sizeof name) || !name[0]) continue;
        if (was_loaded(name)) continue;
        CCFileClass include(name);
        if (include.Is_Available()) {
            if (logging() && told_include < 8) {
                ++told_include;
                fprintf(stderr, "ares: #include %s (from %s)\n", name, file.File_Name() ? file.File_Name() : "?");
            }
            ini.Load(include, false, false);   // through this function again: its own [#include]s follow
        } else {
            remember(name);
        }
    }
    if (--depth == 0) {
        loaded_count = 0;
        last_read = 0;
    }
    return ok;
}

// INIClass::Load, before an entry is kept (Antares INIClass_Parse_IteratorChar1/2): "+" becomes var_<n>. The
// value is moved past the new key's end in the same line buffer (size bytes), as Antares does.
void ini_rename_iterator_key(char *key, int size, char *&value)
{
    if (!key || strcmp(key, "+") != 0 || !value) return;
    char moved[512];
    strncpy(moved, value, sizeof moved - 1);
    moved[sizeof moved - 1] = '\0';
    int len = snprintf(key, (size_t)size, "var_%d", iterator_value++);
    if (len < 0 || len + 1 >= size) return;
    char *place = key + len + 1;
    strncpy(place, moved, (size_t)(size - len - 1));
    key[size - 1] = '\0';
    value = place;
    if (logging() && told_iterator < 3) {
        ++told_iterator;
        fprintf(stderr, "ares: INI key + read as %s=%s\n", key, value);
    }
}

// INIClass::Load's first read of a file, before an entry is added to its section (Antares
// INIClass_Parse_Override): an entry of the same name already there goes.
void ini_drop_duplicate(void *section, char const *key)
{
    INIClass::INISection *sec = (INIClass::INISection *)section;
    if (!sec || !key) return;
    INIClass::INIEntry *old = sec->Find_Entry(key);
    if (!old) return;
    if (logging() && told_override < 3) {
        ++told_override;
        fprintf(stderr, "ares: [%s] %s given again: the later value wins\n", sec->Section ? sec->Section : "?", key);
    }
    sec->EntryIndex.Remove_Index(old->Index_ID());
    delete old;
}

// INIClass::Load, a section's header (Antares IniSectionIncludes::GetInheritSection): after is the text
// past the header's ']'. The section ":[Parent]" names, if it was read already; else NULL.
void *ini_inherit_from(INIClass &ini, char *after)
{
    if (!after) return NULL;
    char *text = skip_blanks(after);
    if (*text != ':') return NULL;
    text = skip_blanks(text + 1);
    if (*text != '[') return NULL;
    text = skip_blanks(text + 1);
    char *end = strpbrk(text, "];");
    if (!end || *end != ']' || end == text) return NULL;
    while ((unsigned char)end[-1] <= ' ') {
        if (--end == text) return NULL;
    }
    *end = '\0';
    INIClass::INISection *base = ini.Find_Section(text);
    if (!base && logging()) fprintf(stderr, "ares: an INI section inherits from [%s], which is not there (yet)\n", text);
    return base;
}

// The new section's copy of its parent (Antares IniSectionIncludes::CopySection). section: the section being
// read (a file's first read, not yet in the INI's index); else name: a section of the merged INI.
void ini_inherit_copy(INIClass &ini, void *base, void *section, char const *name)
{
    INIClass::INISection *from = (INIClass::INISection *)base;
    INIClass::INISection *to = (INIClass::INISection *)section;
    if (!from) return;
    if (!to && (!name || ini.Find_Section(name) == from)) return;   // [A]:[A]: nothing to copy
    if (to == from) return;
    int copied = 0;
    for (INIClass::INIEntry *e = from->EntryList.First(); e && e->Is_Valid(); e = e->Next()) {
        if (!e->Entry || !e->Value) continue;
        if (to) {
            ini_drop_duplicate(to, e->Entry);
            INIClass::INIEntry *copy = new INIClass::INIEntry(strdup(e->Entry), strdup(e->Value));
            to->EntryIndex.Add_Index(copy->Index_ID(), copy);
            to->EntryList.Add_Tail(copy);
        } else {
            ini.Put_String(name, e->Entry, e->Value);
        }
        ++copied;
    }
    if (logging() && told_inherit < 6) {
        ++told_inherit;
        fprintf(stderr, "ares: [%s] inherits %d keys from [%s]\n", to ? (to->Section ? to->Section : "?") : name, copied,
            from->Section ? from->Section : "?");
    }
}
}  // namespace ares
