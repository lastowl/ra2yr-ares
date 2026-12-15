// SPDX-License-Identifier: BSD-4-Clause
// Ares's cyclic gattlings and per-type cloaking stages in the native Yuri's Revenge (ares/README.md): ported
// from Antares (vendor/antares/src/Ext/Techno/Hooks.cpp TechnoClass_UpdateGattling_Cycle 0x70DEBA;
// Ext/Techno/Hooks.Cloak.cpp TechnoClass_Uncloak_CloakingStages 0x7036EB,
// TechnoClass_VisualCharacter_CloakingStages 0x703A79; Ext/TechnoType/Body.cpp), Copyright (c) 2008+,
// All Ares Contributors.
//   [TechnoType] Gattling.Cycle=yes: a gattling at its last stage's value starts again from the first stage
//   (value 0) instead of staying there, its stage sound stopped (Mental Omega: 16 types).
//   Cloakable.Stages=<n>: the type's cloaking takes n stages instead of [General] CloakingStages= (how long a
//   cloak/uncloak fade lasts and how its stage maps to the drawn translucency). Mental Omega: 18 types.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "techno.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct TypeBehaviour {
    bool gattling_cycle = false;
    int cloak_stages = 0;   // 0: not set, the rules' CloakingStages
};
ExtMap<TechnoTypeClass, TypeBehaviour> types;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[32];
    return ini.Get_String(section, key, "", text, sizeof text) && text[0];
}
}  // namespace

void unitbeh_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    bool cycle = has(ini, section, "Gattling.Cycle"), stages = has(ini, section, "Cloakable.Stages");
    if (!cycle && !stages) return;
    TypeBehaviour &b = *types.find_or_make(&type);
    if (cycle) b.gattling_cycle = ini.Get_Bool(section, "Gattling.Cycle", b.gattling_cycle);
    if (stages) b.cloak_stages = ini.Get_Int(section, "Cloakable.Stages", b.cloak_stages);
}

void unitbeh_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// TechnoClass::GattlingRateUp, at or past the last stage's value: true when the type cycles, the gattling
// then back at stage 0 with value 0 and its sound stopped.
bool gattling_cycle(TechnoClass *techno)
{
    TechnoTypeClass const *type = techno ? techno->Techno_Type_Class() : NULL;
    TypeBehaviour const *b = type ? types.find(type) : NULL;
    if (!b || !b->gattling_cycle) return false;
    techno->GattlingValue = 0;
    techno->CurrentGattlingStage = 0;
    techno->GattlingSoundController.Stop();
    techno->IsGattlingSoundPlaying = false;
    static int told = 0;
    if (logging() && told < 20) {
        ++told;
        fprintf(stderr, "ares: Gattling.Cycle %s back to stage 0\n", type->Name());
    }
    return true;
}

// TechnoClass::Do_Uncloak and Visual_Character: the cloaking stages of the techno's type.
int cloak_stages(TechnoClass const *techno)
{
    int stages = Rule->CloakingStages;
    TechnoTypeClass const *type = techno ? techno->Techno_Type_Class() : NULL;
    TypeBehaviour const *b = type ? types.find(type) : NULL;
    if (b && b->cloak_stages) {
        stages = b->cloak_stages > 0 ? b->cloak_stages : 1;   // Ares would divide by zero
        static int told = 0;
        if (logging() && told < 10 && stages != Rule->CloakingStages) {
            ++told;
            fprintf(stderr, "ares: Cloakable.Stages %s: %d (rules %d)\n", type->Name(), stages, Rule->CloakingStages);
        }
    }
    return stages;
}
}  // namespace ares
