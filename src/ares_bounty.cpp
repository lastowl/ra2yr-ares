// SPDX-License-Identifier: BSD-4-Clause
// Ares's bounties in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.Bounty.cpp, Ext/Techno/Body.cpp CalculateBounty), Copyright (c) 2008+,
// All Ares Contributors.
//   [<techno>] Bounty=yes: this type loots what it kills; Bounty.Value= (Bounty.RookieValue/VeteranValue/EliteValue)
//   is what killing this type pays; [<country>] GivesBounty=no: its losses pay nothing;
//   [General] BountyEnablers=: buildings the killer must own for any bounty (empty: none needed).
// Bounty.Display and [AudioVisual] BountyDisplay (the flying "+$n") are read but not drawn yet.
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "techno.h"
#include "techtype.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct BountyExt {
    bool loots = false;
    int value[3] = {0, 0, 0};  // rookie, veteran, elite
    int display = -1;          // -1: [AudioVisual] BountyDisplay
};
ExtMap<AbstractTypeClass, BountyExt> types;
struct CountryExt {
    bool read = false;
    bool gives = true;
};
ExtMap<AbstractTypeClass, CountryExt> countries;

enum { ENABLERS_MAX = 32 };
BuildingTypeClass *enablers[ENABLERS_MAX];
int enabler_count = 0;
bool display_default = false;

bool read_int(CCINIClass &ini, char const *section, char const *key, int &value)
{
    char text[32];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    value = atoi(text);
    return true;
}
}  // namespace

// TechnoTypeClass::Read_INI's end (Antares TechnoTypeExt::LoadFromINIFile).
void bounty_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    if (!ini.Is_Present(section)) return;
    BountyExt &ext = *types.find_or_make(&type);
    ext.loots = ini.Get_Bool(section, "Bounty", ext.loots);
    int all;
    if (read_int(ini, section, "Bounty.Value", all)) ext.value[0] = ext.value[1] = ext.value[2] = all;
    read_int(ini, section, "Bounty.RookieValue", ext.value[0]);
    read_int(ini, section, "Bounty.VeteranValue", ext.value[1]);
    read_int(ini, section, "Bounty.EliteValue", ext.value[2]);
    char text[8];
    if (ini.Get_String(section, "Bounty.Display", "", text, sizeof text) && text[0])
        ext.display = ini.Get_Bool(section, "Bounty.Display", false) ? 1 : 0;
}

void bounty_type_removed(AbstractTypeClass const *type) { types.remove(type); countries.remove(type); }

// RulesClass::Objects (Antares RulesExt: [General] BountyEnablers, [AudioVisual] BountyDisplay).
void bounty_read_rules(CCINIClass &ini)
{
    char list[512];
    enabler_count = 0;
    if (ini.Get_String("General", "BountyEnablers", "", list, sizeof list)) {
        for (char *name = strtok(list, ", \t"); name && enabler_count < ENABLERS_MAX; name = strtok(NULL, ", \t"))
            if (*name) enablers[enabler_count++] = BuildingTypeClass::Find_Or_Make(name);
    }
    display_default = ini.Get_Bool("AudioVisual", "BountyDisplay", display_default);
}

// TechnoClass::RegisterDestruction (Antares TechnoClass_RegisterDestruction_Bounty, 0x702E64): the killer's
// house is paid for the victim when the killer's type loots.
void bounty_kill(TechnoClass *victim, TechnoClass *killer)
{
    if (!victim || !killer) return;
    BountyExt *killer_ext = types.find(killer->Techno_Type_Class());
    if (!killer_ext || !killer_ext->loots) return;
    HouseClass *to = killer->House;
    HouseClass *from = victim->House;
    if (!to || !from || to == from || from->Is_Ally(to)) return;
    CountryExt &country = *countries.find_or_make(from->Class);
    if (!country.read) {
        country.read = true;
        if (RuleINI) country.gives = RuleINI->Get_Bool(((AbstractTypeClass const *)from->Class)->Name(), "GivesBounty", true);
    }
    if (!country.gives) return;
    if (enabler_count) {
        bool owns = false;
        for (int i = 0; i < enabler_count && !owns; ++i)
            owns = enablers[i] && to->QuantityB(enablers[i]->HeapID) > 0;
        if (!owns) return;
    }
    BountyExt *victim_ext = types.find(victim->Techno_Type_Class());
    if (!victim_ext) return;
    int rank = victim->Veterancy.Is_Elite() ? 2 : victim->Veterancy.Is_Veteran() ? 1 : 0;
    int bounty = victim_ext->value[rank];
    if (!bounty) return;
    to->Refund_Money(bounty);
    if (getenv("RA2_NATIVE_ARES_LOG"))
        fprintf(stderr, "ares: bounty %d to house %d for %s\n", bounty, to->ID, victim->Techno_Type_Class()->Name());
}
}  // namespace ares
