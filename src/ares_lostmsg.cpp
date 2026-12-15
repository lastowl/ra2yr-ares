// SPDX-License-Identifier: BSD-4-Clause
// Ares's loss and capture announcements in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.cpp FootClass_Destroyed 0x4D98C0; Ext/Building/Hooks.cpp
// BuildingClass_ChangeOwnership_Tech 0x44840B), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] EVA.Lost= the unit's "unit lost" line (none: silent, and no radar event; Mental Omega
//   silences it on 20 decoys and summons).
//   [BuildingType] Message.Lost= / Message.Capture= (string table labels) printed when the player loses or
//   captures the tech building, LostEvaEvent= its "lost" line (over EVA_TechBuildingLost).
// Not ported: EVA.Lost on buildings (Ares plays it when one is destroyed; Mental Omega sets none there).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "house.h"
#include "session.h"
#include "stringtable.h"
#include "techtype.h"
#include "vox.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Lost { char eva[40] = ""; char lost_eva[40] = ""; char lost[48] = ""; char capture[48] = ""; };
ExtMap<TechnoTypeClass, Lost> types;
int logged = 0;

void get(CCINIClass &ini, char const *section, char const *key, char *out, int size)
{
    char text[64] = "";
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0]) snprintf(out, size, "%s", text);
}

void print(char const *label)
{
    if (!label[0] || !PlayerPtr) return;
    wchar_t const *text = StringTable::LoadString(label, NULL, __FILE__, __LINE__);
    if (!text) return;
    Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
        Rule->MessageDelay * TICKS_PER_MINUTE, false);
    if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20) fprintf(stderr, "ares: message %s\n", label);
}
}  // namespace

void lost_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    char text[8];
    if (!(ini.Get_String(s, "EVA.Lost", "", text, sizeof text) && text[0])
        && !(ini.Get_String(s, "Message.Lost", "", text, sizeof text) && text[0])
        && !(ini.Get_String(s, "Message.Capture", "", text, sizeof text) && text[0])
        && !(ini.Get_String(s, "LostEvaEvent", "", text, sizeof text) && text[0])) return;
    Lost &l = *types.find_or_make(&type);
    get(ini, s, "EVA.Lost", l.eva, sizeof l.eva);
    get(ini, s, "LostEvaEvent", l.lost_eva, sizeof l.lost_eva);
    get(ini, s, "Message.Lost", l.lost, sizeof l.lost);
    get(ini, s, "Message.Capture", l.capture, sizeof l.capture);
}

void lost_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// FootClass::Death_Announcement: the unit's lost line, NULL for none (then no radar event either).
char const *unit_lost_eva(TechnoTypeClass const *type)
{
    Lost const *l = type ? types.find(type) : NULL;
    if (!l || !l->eva[0]) return "EVA_UnitLost";
    if (!strcmpi(l->eva, "none")) {
        if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20) fprintf(stderr, "ares: %s lost, silently\n", type->Name());
        return NULL;
    }
    return l->eva;
}

// BuildingClass::Captured, a tech building changing hands: the player's lost line and message.
void tech_lost(TechnoTypeClass const *type)
{
    Lost const *l = type ? types.find(type) : NULL;
    if (!l || !l->lost_eva[0]) VoxClass::Play("EVA_TechBuildingLost", -1, -1);
    else if (strcmpi(l->lost_eva, "none")) VoxClass::Play(l->lost_eva, -1, -1);
    if (l) print(l->lost);
}

// ... and the capture message.
void tech_captured(TechnoTypeClass const *type)
{
    Lost const *l = type ? types.find(type) : NULL;
    if (l) print(l->capture);
}
}  // namespace ares
