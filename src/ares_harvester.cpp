// SPDX-License-Identifier: BSD-4-Clause
// Ares's harvester and slave miner scan ranges in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/TechnoType/Hooks.Harvester.cpp; Ext/TechnoType/Body.cpp reads the keys),
// Copyright (c) 2008+, All Ares Contributors.
//   [TechnoType] Harvester.LongScan= (cells; [General] TiberiumLongScan / SlaveMinerLongScan): how far a
//     harvester or a slave miner looks for ore once its field runs dry.
//   Harvester.ShortScan= (cells; TiberiumShortScan / SlaveMinerShortScan, and SlaveMinerSlaveScan for a
//     slave): how far it looks around the field it is mining.
//   Harvester.ScanCorrection= (cells; SlaveMinerScanCorrection): how much nearer a new field must be before a
//     deployed slave miner packs up and moves there.
//   Harvester.TooFarDistance= (cells; HarvesterTooFarDistance, ChronoHarvTooFarDistance for a teleporter):
//     how far a refinery may be before a harvester queues at it anyway.
//   Harvester.KickDelay= (frames; SlaveMinerKickFrameDelay): how long a slave miner waits before it looks
//     for ore again; a negative delay never wakes it up.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct HarvestType {
    int long_scan = -1, short_scan = -1, correction = -1;  // leptons, -1 unset
    int too_far = -1;
    bool has_too_far = false;
    int kick_delay = 0;
    bool has_kick = false;
};
ExtMap<TechnoTypeClass, HarvestType> types;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[32];
    return ini.Get_String(section, key, "", text, sizeof text) > 0;
}

HarvestType const *of(TechnoTypeClass const *type) { return (enabled && type) ? types.find(type) : nullptr; }

void say(TechnoTypeClass const *type, char const *what, int value)
{
    static int told = 0;
    if (logging() && told < 20) {
        ++told;
        fprintf(stderr, "ares: %s %s %d\n", type->Name(), what, value);
    }
}
}  // namespace

void harvester_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    bool any = has(ini, s, "Harvester.LongScan") || has(ini, s, "Harvester.ShortScan")
               || has(ini, s, "Harvester.ScanCorrection") || has(ini, s, "Harvester.TooFarDistance")
               || has(ini, s, "Harvester.KickDelay");
    if (!any && !types.find(&type)) return;
    HarvestType &e = *types.find_or_make(&type);
    if (has(ini, s, "Harvester.LongScan")) e.long_scan = (int)(ini.Get_Float(s, "Harvester.LongScan", 0.0) * 256.0);
    if (has(ini, s, "Harvester.ShortScan")) e.short_scan = (int)(ini.Get_Float(s, "Harvester.ShortScan", 0.0) * 256.0);
    if (has(ini, s, "Harvester.ScanCorrection"))
        e.correction = (int)(ini.Get_Float(s, "Harvester.ScanCorrection", 0.0) * 256.0);
    if (has(ini, s, "Harvester.TooFarDistance")) {
        e.too_far = ini.Get_Int(s, "Harvester.TooFarDistance", 0);
        e.has_too_far = true;
    }
    if (has(ini, s, "Harvester.KickDelay")) {
        e.kick_delay = ini.Get_Int(s, "Harvester.KickDelay", 0);
        e.has_kick = true;
    }
}

void harvester_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// The scan ranges in leptons, as the rules give them.
int harvester_long_scan(TechnoTypeClass const *type, int fallback)
{
    HarvestType const *e = of(type);
    if (!e || e->long_scan < 0) return fallback;
    say(type, "Harvester.LongScan", e->long_scan);
    return e->long_scan;
}

int harvester_short_scan(TechnoTypeClass const *type, int fallback)
{
    HarvestType const *e = of(type);
    if (!e || e->short_scan < 0) return fallback;
    say(type, "Harvester.ShortScan", e->short_scan);
    return e->short_scan;
}

int harvester_scan_correction(TechnoTypeClass const *type, int fallback)
{
    HarvestType const *e = of(type);
    if (!e || e->correction < 0) return fallback;
    say(type, "Harvester.ScanCorrection", e->correction);
    return e->correction;
}

int harvester_too_far(TechnoTypeClass const *type, int fallback)
{
    HarvestType const *e = of(type);
    if (!e || !e->has_too_far) return fallback;
    say(type, "Harvester.TooFarDistance", e->too_far);
    return e->too_far;
}

// SlaveMinerKickFrameDelay + last < now, with Harvester.KickDelay=; a negative delay never kicks.
bool harvester_can_kick(TechnoTypeClass const *type, int last, int now)
{
    int delay = Rule->SlaveMinerKickFrameDelay;
    HarvestType const *e = of(type);
    if (e && e->has_kick) delay = e->kick_delay;
    return delay >= 0 && delay + last < now;
}
}  // namespace ares
