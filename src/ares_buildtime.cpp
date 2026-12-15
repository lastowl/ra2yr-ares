// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-type build time with several factories in the native Yuri's Revenge (ares/README.md):
// ported from Antares (vendor/antares/src/Ext/TechnoType/Hooks.BuildTime.cpp TechnoClass_GetBuildTime
// 0x6F47A0), Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] BuildTime.MultipleFactory=: the factor each factory past the first takes off the
//   type's build time, over [General] MultipleFactory= (Mental Omega: 0.85 there, 0.9, 0.95 or 1.0 on
//   112 types).
// Not ported: BuildTime.Speed, .Cost, .LowPowerPenalty, .MinLowPower, .MaxLowPower (Mental Omega sets none).
#include "always.h"
#include "ccini.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct BuildTime { float multiple = 0.0f; };
ExtMap<TechnoTypeClass, BuildTime> types;
}  // namespace

void build_time_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char text[32];
    if (!ini.Get_String(type.Name(), "BuildTime.MultipleFactory", "", text, sizeof text) || !text[0]) return;
    types.find_or_make(&type)->multiple = (float)atof(text);
}

void build_time_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// TechnoClass::Time_To_Build: the factor per factory past the first for the type (fallback: the rules').
float build_multiple_factory(TechnoTypeClass const *type, float fallback)
{
    BuildTime const *b = type ? types.find(type) : NULL;
    float m = b ? b->multiple : fallback;
    static int told = 0;
    if (b && getenv("RA2_NATIVE_ARES_LOG") && told < 12) {
        ++told;
        fprintf(stderr, "ares: build time %s: %.2f per extra factory%s\n", type ? type->Name() : "?", m, b ? "" : " (the rules')");
    }
    return m;
}
}  // namespace ares
