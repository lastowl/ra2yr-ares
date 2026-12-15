// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-type promotion sounds and EVA lines in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/Techno/Hooks.Veterancy.cpp HandlePromotion, TechnoClass_Update_Veterancy
// 0x6FA054), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] Promote.VeteranSound= / Promote.EliteSound= (over [AudioVisual] UpgradeVeteranSound /
//   UpgradeEliteSound), EVA.VeteranPromoted= / EVA.ElitePromoted= (over EVA_UnitPromoted). Mental Omega gives
//   its defences UpgradeDefense* and EVA_DefenseUpgraded and its heroes their own lines.
// Not ported: Promote.IncludePassengers, Promote.*Flash, Promote.*Type (Mental Omega sets none).
#include "always.h"
#include "ccini.h"
#include "techtype.h"
#include "voc.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Promote { char sound[2][32]; char eva[2][32]; };   // [0] veteran, [1] elite; "" unset
ExtMap<TechnoTypeClass, Promote> types;
int logged = 0;

void get(CCINIClass &ini, char const *section, char const *key, char *out)
{
    char text[32] = "";
    if (ini.Get_String(section, key, "", text, sizeof text) && text[0]) strcpy(out, text);
}
}  // namespace

void promote_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    char text[32];
    if (!(ini.Get_String(s, "Promote.VeteranSound", "", text, sizeof text) && text[0])
        && !(ini.Get_String(s, "Promote.EliteSound", "", text, sizeof text) && text[0])
        && !(ini.Get_String(s, "EVA.VeteranPromoted", "", text, sizeof text) && text[0])
        && !(ini.Get_String(s, "EVA.ElitePromoted", "", text, sizeof text) && text[0])) return;
    Promote &p = *types.find_or_make(&type);
    get(ini, s, "Promote.VeteranSound", p.sound[0]);
    get(ini, s, "Promote.EliteSound", p.sound[1]);
    get(ini, s, "EVA.VeteranPromoted", p.eva[0]);
    get(ini, s, "EVA.ElitePromoted", p.eva[1]);
}

void promote_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// TechnoClass::AI's promotion: the sound for the new rank (fallback: the rules').
int promote_sound(TechnoTypeClass const *type, bool elite, int fallback)
{
    Promote const *p = type ? types.find(type) : NULL;
    if (!p || !p->sound[elite][0]) return fallback;
    int index = VocClass::FindIndex(p->sound[elite]);
    if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 20)
        fprintf(stderr, "ares: %s promoted to %s: sound %s (%d), EVA %s\n", type->Name(), elite ? "elite" : "veteran",
            p->sound[elite], index, p->eva[elite][0] ? p->eva[elite] : "EVA_UnitPromoted");
    return index;
}

// ... and its EVA line.
char const *promote_eva(TechnoTypeClass const *type, bool elite)
{
    Promote const *p = type ? types.find(type) : NULL;
    return p && p->eva[elite][0] ? p->eva[elite] : "EVA_UnitPromoted";
}
}  // namespace ares
