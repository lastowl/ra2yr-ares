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
