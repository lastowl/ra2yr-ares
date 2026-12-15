// SPDX-License-Identifier: BSD-4-Clause
// Ares's CellSpread of any size in the native Yuri's Revenge (ares/README.md): ported from Antares
// (Ext/WarheadType/Hooks.CellSpread.cpp; its ring-by-ring cell walk),
// Copyright (c) 2008+, All Ares Contributors.
// The game's explosion (Explosion_Damage, GAMEMD 0x00489280) takes its cells from a table that ends at
// CellSpread 10; past it the count was read from what follows the table (Mental Omega's MercuryLaserWH,
// CellSpread=18: a near-endless loop). Ares walks the rings out to any spread (at most 256); so does this,
// in Ares's order, for every spread when Ares is on.
#include "always.h"
#include "ext_map.h"
#include <stdlib.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { SPREAD_MAX = 256 };
struct Offset { short x, y; };

// Antares CellSpreadEnumerator: ring by ring from the centre.
struct Table { Offset *cells = nullptr; int count = 0; };

Table walk(int spread)
{
    int cap = (2 * spread + 3) * (2 * spread + 3);
    Table out;
    out.cells = (Offset *)malloc(sizeof(Offset) * cap);
    int cur = 0;
    short x = 0, y = 0;
    bool has_two = true, had_two = true;
    auto reset = [&](int radius) {
        cur = radius;
        x = radius ? -1 : 0;
        y = (short)-radius;
        has_two = true;
        had_two = true;
    };
    reset(0);
    while (cur <= spread) {
        if (out.count < cap) out.cells[out.count++] = Offset{x, y};
        if ((x == 0 && y == 0) || (x == 1 && y == (short)cur)) { reset(cur + 1); continue; }
        if (has_two) { x++; has_two = (x == 0); continue; }
        if (x < 0) { x = (short)-x; has_two = had_two; continue; }
        y++;
        bool change = y > 0;
        if (change) y = (short)-y;
        x = (short)((cur + y) * -2 - 1);
        int diff = x - y;
        has_two = diff >= 0;
        had_two = has_two;
        if (diff == -1) x++;
        else if (diff < 0) x = (short)(-y / 2 - cur);
        if (change) y = (short)-y;
    }
    return out;
}

Table const &table(int rings)
{
    static Table tables[SPREAD_MAX + 1];
    static bool made[SPREAD_MAX + 1];
    if (rings < 0) rings = 0;
    if (rings > SPREAD_MAX) rings = SPREAD_MAX;
    if (!made[rings]) { tables[rings] = walk(rings); made[rings] = true; }
    return tables[rings];
}
}  // namespace

int spread_count(int rings) { return table(rings).count; }

void spread_offset(int rings, int index, short &x, short &y)
{
    Offset const &o = table(rings).cells[index];
    x = o.x;
    y = o.y;
}
}  // namespace ares
