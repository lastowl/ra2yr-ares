// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-type promotion sounds and EVA lines in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/Techno/Hooks.Veterancy.cpp HandlePromotion, TechnoClass_Update_Veterancy
// 0x6FA054), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] Promote.VeteranSound= / Promote.EliteSound= (over [AudioVisual] UpgradeVeteranSound /
//   UpgradeEliteSound), EVA.VeteranPromoted= / EVA.ElitePromoted= (over EVA_UnitPromoted). Mental Omega gives
//   its defences UpgradeDefense* and EVA_DefenseUpgraded and its heroes their own lines.
//   Promote.EliteFlash= (over [AudioVisual] EliteFlashTimer; Promote.VeteranFlash= is ares_technobeh.cpp's),
//   Promote.IncludePassengers= (passengers that can be trained take the new rank, silently),
//   Promote.VeteranType= / Promote.EliteType= (the techno becomes that type of its kind on reaching the rank,
//   ares_convert.cpp) with Promote.VeteranExperience= / Promote.EliteExperience= added to its experience.
#include "always.h"
#include "ccini.h"
#include "techtype.h"
#include "voc.h"
#include "techno.h"
#include "object.h"
#include "foot.h"
#include "_rules.h"
#include "rules.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Promote {
    char sound[2][32]; char eva[2][32];   // [0] veteran, [1] elite; "" unset
    char to[2][32];                        // Promote.VeteranType / EliteType
    double experience[2];
    int elite_flash;                       // -1 unset
    bool passengers;
};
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
    static char const *const keys[] = {"Promote.VeteranSound", "Promote.EliteSound", "EVA.VeteranPromoted",
        "EVA.ElitePromoted", "Promote.VeteranType", "Promote.EliteType", "Promote.VeteranExperience",
        "Promote.EliteExperience", "Promote.EliteFlash", "Promote.IncludePassengers"};
    bool any = false;
    for (char const *k : keys) any = any || (ini.Get_String(s, k, "", text, sizeof text) && text[0]);
    if (!any) return;
    bool fresh = types.find(&type) == NULL;
    Promote &p = *types.find_or_make(&type);
    if (fresh) { memset(&p, 0, sizeof p); p.elite_flash = -1; }
    get(ini, s, "Promote.VeteranType", p.to[0]);
    get(ini, s, "Promote.EliteType", p.to[1]);
    for (int i = 0; i < 2; ++i) if (!strcasecmp(p.to[i], "none") || !strcasecmp(p.to[i], "<none>")) p.to[i][0] = 0;
    p.experience[0] = ini.Get_Float(s, "Promote.VeteranExperience", p.experience[0]);
    p.experience[1] = ini.Get_Float(s, "Promote.EliteExperience", p.experience[1]);
    p.elite_flash = ini.Get_Int(s, "Promote.EliteFlash", p.elite_flash);
    p.passengers = ini.Get_Bool(s, "Promote.IncludePassengers", p.passengers);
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

// TechnoClass::AI's promotion, after the sound and the game's flash (Antares HandlePromotion): the elite flash
// override, the passengers' promotion and the change of type.
void promote_extra(TechnoClass *techno)
{
    if (!techno) return;
    int rank = techno->Veterancy.Remaining_Levels();   // 0 elite, 1 veteran, 2 rookie
    if (techno->CurrentRanking == rank || rank == 2) return;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    Promote const *p = type ? types.find(type) : NULL;
    if (!p) return;
    bool elite = rank == 0;
    if (p->passengers) {
        for (ObjectClass *o = techno->Cargo.Attached_Object(); o; o = o->Next) {
            if (!o->Is_Techno()) continue;
            TechnoClass *passenger = (TechnoClass *)o;
            TechnoTypeClass const *pt = passenger->Techno_Type_Class();
            if (!pt || !pt->IsTrainable) continue;
            passenger->Veterancy = techno->Veterancy;
            passenger->CurrentRanking = rank;
        }
    }
    if (elite && p->elite_flash > 0) techno->Flashing.FlashCount = p->elite_flash;
    if (p->to[elite][0]) {
        char name[32];
        strcpy(name, p->to[elite]);   // the type's data may go with the change
        double experience = p->experience[elite];
        if (convert_to_named(techno, name, elite ? "Promote.EliteType" : "Promote.VeteranType") && experience != 0.0) {
            double value = experience + techno->Veterancy.Experience;
            if (value < 0.0) value = 0.0;
            if (value > Rule->VeteranCap) value = Rule->VeteranCap;
            techno->Veterancy.Experience = (float)value;
        }
        if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 40)
            fprintf(stderr, "ares: %s promoted: becomes %s\n", type->Name(), name);
    }
}
}  // namespace ares
