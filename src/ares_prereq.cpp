// SPDX-License-Identifier: BSD-4-Clause
// Ares's generic prerequisites in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Enum/Prerequisites.cpp GenericPrerequisite, Prereqs::Parse, HouseOwnsGeneric),
// Copyright (c) 2008+, All Ares Contributors.
//   [GenericPrerequisites] <NAME>=<building>,<building>,...: a group a Prerequisite= (or
//   PrerequisiteOverride=) can name, met by owning any one of its buildings. The game knows six
//   (POWER, FACTORY, BARRACKS, RADAR, TECH, PROC: -1 to -6); a group here is -7, -8 and on, as Ares
//   numbers them after the six. Without it the game left the name out of the list and the item was
//   buildable without it: Mental Omega names 22 (ALLWEAP, SOVTECH, CONYARD, ...) in 464 Prerequisite=
//   lines, and nearly everything was buildable from the start.
// Prerequisite<Name>Alternate= is ares_rtechno.cpp's; Prerequisite.Lists, .Negative and .RequiredTheaters are
// ares_buildings.cpp's, .StolenTechs ares_spy.cpp's (Antares Ext/House/Body.cpp RequirementsMet).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "builtype.h"
#include "_rules.h"
#include "airctype.h"
#include "infatype.h"
#include "unittype.h"
#include "techtype.h"
#include "rules.h"
#include "house.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { GROUPS_MAX = 128, MEMBERS_MAX = 48, FIRST_CODE = -7 };
// The member names are kept and looked up at the first check: a group is read while the types are.
struct Group {
    char name[32];
    char members[MEMBERS_MAX][32];
    int count;
    int index[MEMBERS_MAX];
    bool resolved;
};
Group *groups = NULL;
int group_count = 0;

Group *group_of(int code)
{
    int at = FIRST_CODE - code;
    if (at < 0 || at >= group_count || !groups) return NULL;
    Group *g = &groups[at];
    if (!g->resolved) {
        g->resolved = true;
        for (int i = 0; i < g->count; ++i) {
            g->index[i] = BuildingTypeClass::From_Name(g->members[i]);
            if (g->index[i] < 0) fprintf(stderr, "ares: [GenericPrerequisites] %s: no building %s\n", g->name, g->members[i]);
        }
    }
    return g;
}
}  // namespace

// The code of the group of that name in [GenericPrerequisites] (made at its first naming, kept for the run: a
// different mod starts the game again), or 0.
int generic_prereq_code(CCINIClass const & ini, char const * name)
{
    if (!enabled || !name || !*name) return 0;
    for (int i = 0; i < group_count; ++i)
        if (!strcasecmp(groups[i].name, name)) return FIRST_CODE - i;
    char buffer[1024];
    if (!ini.Get_String("GenericPrerequisites", name, "", buffer, sizeof(buffer)) || !buffer[0]) return 0;
    if (!groups) groups = (Group *)calloc(GROUPS_MAX, sizeof(Group));
    if (!groups || group_count >= GROUPS_MAX) return 0;
    Group *g = &groups[group_count];
    memset(g, 0, sizeof(*g));
    strncpy(g->name, name, sizeof(g->name) - 1);
    // Not strtok: this runs from inside CCINIClass::Get_BuildingType_List's own strtok loop, and a nested
    // strtok would cut off the rest of that Prerequisite= list.
    for (char *token = buffer, *next; token && g->count < MEMBERS_MAX; token = next) {
        next = strchr(token, ',');
        if (next) *next++ = 0;
        while (*token == ' ' || *token == '\t') ++token;
        size_t n = strlen(token);
        while (n > 0 && (token[n - 1] == ' ' || token[n - 1] == '\t')) token[--n] = 0;
        if (n) strncpy(g->members[g->count++], token, 31);
    }
    if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: [GenericPrerequisites] %s (%d buildings) is %d\n", g->name, g->count, FIRST_CODE - group_count);
    return FIRST_CODE - group_count++;
}

// Whether the house owns a building of the group (code -7 and below; anything else: false).
bool house_owns_generic(HouseClass const * house, int code)
{
    Group *g = group_of(code);
    if (!g || !house) return false;
    for (int i = 0; i < g->count; ++i)
        if (g->index[i] >= 0 && ((HouseClass *)house)->ABQuantity.Value(g->index[i]) > 0) return true;
    if (rtechno_alternate_owned(house, g->name)) return true;   // [General] Prerequisite<Name>Alternate= (ares_rtechno.cpp)
    return false;
}

// The group's name for a code (diagnostics: the harness's canbuild), or NULL.
char const * generic_prereq_name(int code)
{
    int at = FIRST_CODE - code;
    return at >= 0 && at < group_count && groups ? groups[at].name : NULL;
}

// ---- a loaded game's codes ----
// A group's code is its place in the order the rules first name it, so it holds only for the run that read the rules:
// a saved game keeps the types' Prerequisite= lists as codes, and a game loaded from the main menu (no rules read with
// Ares on since the start) found no group at those codes, so ALLWEAP read as not owned and every War Factory unit left
// the sidebar (Mental Omega on an iPad, 2026-12-22). After a load the table is made again from the save itself: each
// type's list (and the [General] Prerequisite* lists) is lined up with its line in the rules, as
// CCINIClass::Get_BuildingType_List made it, and each group code takes the name at its place.
namespace {
struct Pair { int code; char name[32]; };

// The rules line's names in the order Get_BuildingType_List added them; the group names given their saved code.
void line_up(CCINIClass &ini, char const *section, char const *key, TypeList<int> const &saved, Pair *pairs, int &npairs,
             int max_pairs, int &mismatched)
{
    char buffer[1024];
    if (!section || !*section || !ini.Get_String(section, key, "", buffer, sizeof buffer) || !buffer[0]) return;
    static char const *const six[] = {"POWER", "FACTORY", "BARRACKS", "RADAR", "TECH", "PROC"};
    int at = 0;
    char group_line[8];
    for (char *token = buffer, *next; token && *token; token = next) {
        next = strchr(token, ',');
        if (next) *next++ = 0;
        int code = 0;
        for (int i = 0; i < 6 && !code; ++i)
            if (!strcasecmp(token, six[i])) code = -1 - i;
        bool group = false;
        if (!code) {
            int building = BuildingTypeClass::From_Name(token);
            if (building >= 0) code = building;
            else if (ini.Get_String("GenericPrerequisites", token, "", group_line, sizeof group_line) && group_line[0]) group = true;
            else continue;   // a name the game left out of the list
        }
        if (at >= saved.Count()) { ++mismatched; return; }
        int had = saved[at++];
        if (group) {
            if (had > FIRST_CODE) { ++mismatched; return; }
            int i = 0;
            while (i < npairs && pairs[i].code != had) ++i;
            if (i == npairs && npairs < max_pairs) {
                pairs[npairs].code = had;
                strncpy(pairs[npairs].name, token, sizeof pairs[npairs].name - 1);
                pairs[npairs].name[sizeof pairs[npairs].name - 1] = 0;
                ++npairs;
            } else if (i < npairs && strcasecmp(pairs[i].name, token)) {
                ++mismatched;
            }
        } else if (had != code) {
            ++mismatched;
            return;
        }
    }
}

template <class T>
void line_up_types(CCINIClass &ini, DynamicVectorClass<T *> &types, Pair *pairs, int &npairs, int max_pairs, int &mismatched)
{
    for (int i = 0; i < types.Count(); ++i) {
        TechnoTypeClass *type = types[i];
        if (!type) continue;
        line_up(ini, type->Name(), "Prerequisite", type->Prerequisite, pairs, npairs, max_pairs, mismatched);
        line_up(ini, type->Name(), "PrerequisiteOverride", type->PrerequisiteOverride, pairs, npairs, max_pairs, mismatched);
    }
}
}  // namespace

void generic_prereqs_after_load(CCINIClass &ini)
{
    if (!enabled) return;
    enum { PAIRS_MAX = GROUPS_MAX };
    static Pair pairs[PAIRS_MAX];
    int npairs = 0, mismatched = 0;
    line_up_types(ini, UnitTypes, pairs, npairs, PAIRS_MAX, mismatched);
    line_up_types(ini, InfantryTypes, pairs, npairs, PAIRS_MAX, mismatched);
    line_up_types(ini, AircraftTypes, pairs, npairs, PAIRS_MAX, mismatched);
    line_up_types(ini, BuildingTypes, pairs, npairs, PAIRS_MAX, mismatched);
    if (Rule) {
        line_up(ini, "General", "PrerequisitePower", Rule->PrerequisitePower, pairs, npairs, PAIRS_MAX, mismatched);
        line_up(ini, "General", "PrerequisiteFactory", Rule->PrerequisiteFactory, pairs, npairs, PAIRS_MAX, mismatched);
        line_up(ini, "General", "PrerequisiteBarracks", Rule->PrerequisiteBarracks, pairs, npairs, PAIRS_MAX, mismatched);
        line_up(ini, "General", "PrerequisiteRadar", Rule->PrerequisiteRadar, pairs, npairs, PAIRS_MAX, mismatched);
        line_up(ini, "General", "PrerequisiteTech", Rule->PrerequisiteTech, pairs, npairs, PAIRS_MAX, mismatched);
        line_up(ini, "General", "PrerequisiteProc", Rule->PrerequisiteProc, pairs, npairs, PAIRS_MAX, mismatched);
    }
    if (!npairs) return;
    // Nothing to do when the table already has every saved code at its name (a load in the run that read the rules).
    int moved = 0;
    for (int i = 0; i < npairs; ++i) {
        char const *now = generic_prereq_name(pairs[i].code);
        if (!now || strcasecmp(now, pairs[i].name)) ++moved;
    }
    if (mismatched) fprintf(stderr, "ares: load: %d prerequisite lists differ from the rules' (a map's own lines?)\n", mismatched);
    if (!moved) return;
    // The table again: each saved code at its name; the groups known before and not in the save after them.
    Group *old = groups;
    int old_count = group_count;
    groups = (Group *)calloc(GROUPS_MAX, sizeof(Group));
    if (!groups) { groups = old; return; }
    group_count = 0;
    for (int i = 0; i < npairs; ++i) {
        int at = FIRST_CODE - pairs[i].code;
        if (at < 0 || at >= GROUPS_MAX) continue;
        char line[1024];
        Group *g = &groups[at];
        memset(g, 0, sizeof *g);
        strncpy(g->name, pairs[i].name, sizeof g->name - 1);
        if (ini.Get_String("GenericPrerequisites", g->name, "", line, sizeof line)) {
            for (char *token = line, *next; token && g->count < MEMBERS_MAX; token = next) {
                next = strchr(token, ',');
                if (next) *next++ = 0;
                while (*token == ' ' || *token == '\t') ++token;
                size_t n = strlen(token);
                while (n > 0 && (token[n - 1] == ' ' || token[n - 1] == '\t')) token[--n] = 0;
                if (n) strncpy(g->members[g->count++], token, 31);
            }
        }
        if (at + 1 > group_count) group_count = at + 1;
    }
    // A slot the save left empty keeps no name (generic_prereq_code never matches it); a group named after the load
    // (a rules read) is added after the last.
    for (int i = 0; old && i < old_count; ++i) {
        bool have = false;
        for (int j = 0; j < group_count && !have; ++j) have = !strcasecmp(groups[j].name, old[i].name);
        if (!have && group_count < GROUPS_MAX) {
            groups[group_count] = old[i];
            groups[group_count].resolved = false;
            ++group_count;
        }
    }
    free(old);
    fprintf(stderr, "ares: load: [GenericPrerequisites] codes set from the save (%d groups, %d had moved)\n", npairs, moved);
}

// Whether a building of the group is among those listed (the AI's planning: AI_Has_Prerequisites).
bool list_has_generic(int code, DynamicVectorClass<BuildingTypeClass const *> & owned, int count)
{
    Group *g = group_of(code);
    if (!g) return false;
    for (int i = 0; i < g->count; ++i) {
        if (g->index[i] < 0) continue;
        BuildingTypeClass const *type = BuildingTypes[g->index[i]];
        for (int j = 0; j < count; ++j)
            if (owned[j] == type) return true;
    }
    return false;
}

}  // namespace ares
