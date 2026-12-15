// SPDX-License-Identifier: BSD-4-Clause
// Ares's damaged aircraft smoke in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/TechnoType/Body.cpp SmokeAnim/SmokeChanceRed/SmokeChanceDead, Ext/Techno/
// Hooks.Art.cpp AircraftClass_Update_DamageSmoke 0x415085), Copyright (c) 2008+, All Ares Contributors.
//   [AircraftType] Smoke.Anim= the animation an aircraft in the red and in the air trails (default
//   SGRYSMK1, the game's; "none" or blank: none), Smoke.ChanceRed= the percent chance a frame while it
//   still has health (10), Smoke.ChanceDead= while it is falling dead (80). Mental Omega: Smoke.Anim=
//   NOANIM with both chances 0 on 47 types, so their wrecks do not smoke.
// The game's own test stays (AircraftClass::AI: health under ConditionRed and above the ground).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "aircraft.h"
#include "animtype.h"
#include "scenario.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct Smoke {
    bool anim_set = false;     // Smoke.Anim= named a type, or none
    char anim[32] = "";        // its name (looked up when used: no pointer kept past the types' life)
    int red = -1, dead = -1;   // -1: unset (Ares's Nullable)
};
ExtMap<TechnoTypeClass, Smoke> types;
int logged = 0;

// Ares's int parser (Utilities/Parser.h Parser<int>): "$hex", "hexh" or a decimal, which takes "10%" as 10.
bool read_int(CCINIClass &ini, char const *section, char const *key, int &value)
{
    char text[64];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    size_t n = strlen(text);
    unsigned u = 0;
    int i = 0;
    if (text[0] == '$') {
        if (sscanf(text, "$%x", &u) != 1) return false;
        value = (int)u;
    } else if (n && (text[n - 1] == 'h' || text[n - 1] == 'H')) {
        if (sscanf(text, "%x", &u) != 1) return false;
        value = (int)u;
    } else {
        if (sscanf(text, "%d", &i) != 1) return false;
        value = i;
    }
    return true;
}

AnimTypeClass *anim_named(char const *name)
{
    for (int i = 0; i < AnimTypes.Count(); ++i) {
        AnimTypeClass *a = AnimTypes[i];
        if (a && !strcasecmp(a->Name(), name)) return a;
    }
    return NULL;
}
}  // namespace

void smoke_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    // Only aircraft use it (the one hook is in AircraftClass::AI).
    if (type.Fetch_RTTI() != RTTI_AIRCRAFTTYPE) return;
    char const *section = type.Name();
    char text[64];
    int red = 0, dead = 0;
    bool has_anim = ini.Get_String(section, "Smoke.Anim", "", text, sizeof text) > 0;
    bool has_red = read_int(ini, section, "Smoke.ChanceRed", red);
    bool has_dead = read_int(ini, section, "Smoke.ChanceDead", dead);
    if (!has_anim && !has_red && !has_dead) return;
    Smoke &s = *types.find_or_make(&type);
    if (has_anim) {
        // Ares: a known type, or a blank value ("none", "<none>", empty) for none; anything else keeps the default.
        if (!text[0] || !strcasecmp(text, "none") || !strcasecmp(text, "<none>")) {
            s.anim_set = true;
            s.anim[0] = '\0';
        } else if (anim_named(text)) {
            s.anim_set = true;
            snprintf(s.anim, sizeof s.anim, "%s", text);
        } else if (getenv("RA2_NATIVE_ARES_LOG")) {
            fprintf(stderr, "ares: [%s] Smoke.Anim=%s is not an animation\n", section, text);
        }
    }
    if (has_red) s.red = red;
    if (has_dead) s.dead = dead;
}

void smoke_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// AircraftClass::AI, an aircraft under ConditionRed and in the air: the smoke animation to make this
// frame, or NULL.
AnimTypeClass *aircraft_damage_smoke(AircraftClass const *aircraft)
{
    if (!aircraft) return NULL;
    TechnoTypeClass const *type = aircraft->Techno_Type_Class();
    Smoke const *s = type ? types.find(type) : NULL;
    char const *name = (s && s->anim_set) ? s->anim : "SGRYSMK1";
    AnimTypeClass *anim = name[0] ? anim_named(name) : NULL;
    if (!anim) return NULL;
    int dice = Scen->RandomNumber(0, 99);
    int chance = aircraft->Strength > 0 ? (s && s->red >= 0 ? s->red : 10) : (s && s->dead >= 0 ? s->dead : 80);
    if (s && getenv("RA2_NATIVE_ARES_LOG") && logged < 8) {
        ++logged;
        fprintf(stderr, "ares: smoke %s: %s at %d%%%s\n", type->Name(), anim->Name(), chance,
            aircraft->Strength > 0 ? "" : " (dead)");
    }
    return dice < chance ? anim : NULL;
}
}  // namespace ares
