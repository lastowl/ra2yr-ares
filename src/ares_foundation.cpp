// SPDX-License-Identifier: BSD-4-Clause
// Ares's custom building foundations in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/BuildingType/Body.cpp LoadFromINIFile/UpdateFoundationRadarShape,
// Ext/Building/Hooks.Foundation.cpp, Ext/Building/Body.cpp GetCoveredCells, Ext/BuildingType/
// Hooks.cpp), Copyright (c) 2008+, All Ares Contributors.
//   [<image> in art] Foundation=Custom, Foundation.X/Y (the size), Foundation.<n>=x,y (the cells),
//   FoundationOutline.Length and FoundationOutline.<n>=x,y (the cells round it, where units leave).
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "builtype.h"
#include "radar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct FoundationExt {
    bool custom = false;
    int width = 0;
    int height = 0;
    Cell *cells = nullptr;    // ends with REFRESH_EOL
    Cell *outline = nullptr;  // likewise
    FOUNDATION_LIST radar;
    float radar_zoom = -1.0f;
    ~FoundationExt() { free(cells); free(outline); }
};
ExtMap<BuildingTypeClass, FoundationExt> exts;

Cell parse_cell(char const *text)
{
    int x = 0, y = 0;
    switch (sscanf(text, "%d,%d", &x, &y)) {
    case 0: x = 0; // fall through
    case 1: y = 0;
    }
    return Cell((short)x, (short)y);
}

// A copy of a foundation list for the placement cursor (Antares DisplayClass_ProcessFoundation1/2
// _UnlimitBuffer: the game copied a fixed 120 or 50 cells).
struct Buffer {
    Cell *cells = nullptr;
    int room = 0;
};
Buffer buffers[2];
}  // namespace

bool foundation_read(BuildingTypeClass &type)
{
    FoundationExt *ext = exts.find(&type);
    if (ext && ext->custom) {
        type.Size = (BSizeType)ARES_CUSTOM_FOUNDATION;
        type.OccupyList = ext->cells;
        type.ExitList = ext->outline;
        return true;
    }
    char const *image = type.Graphic_Name();
    char text[0x80];
    if (!ArtINI.Get_String(image, "Foundation", "", text, sizeof text) || stricmp(text, "Custom")) return false;
    ext = exts.find_or_make(&type);
    ext->custom = true;
    ext->width = ArtINI.Get_Int(image, "Foundation.X", 0);
    ext->height = ArtINI.Get_Int(image, "Foundation.Y", 0);
    int outline = ArtINI.Get_Int(image, "FoundationOutline.Length", 0);
    if (outline < 10) outline = 10;  // weapons factories read fixed offsets of it
    int most = ext->width * ext->height;
    if (most < 0) most = 0;
    ext->cells = (Cell *)calloc(most + 1, sizeof(Cell));
    ext->outline = (Cell *)calloc(outline + 1, sizeof(Cell));
    char key[0x20];
    int count = 0;
    for (int i = 0; i < most; ++i) {
        snprintf(key, sizeof key, "Foundation.%d", i);
        if (!ArtINI.Get_String(image, key, "", text, sizeof text)) break;
        ext->cells[count++] = parse_cell(text);
    }
    // Sorted by row (Antares's comparison looks only at Y), keeping the order within a row, then
    // repeats next to each other dropped.
    for (int i = 1; i < count; ++i) {
        Cell c = ext->cells[i];
        int j = i;
        while (j > 0 && ext->cells[j - 1].Y > c.Y) { ext->cells[j] = ext->cells[j - 1]; --j; }
        ext->cells[j] = c;
    }
    int unique = 0;
    for (int i = 0; i < count; ++i)
        if (!unique || ext->cells[unique - 1] != ext->cells[i]) ext->cells[unique++] = ext->cells[i];
    ext->cells[unique] = REFRESH_EOL;
    for (int i = 0; i < outline; ++i) {
        snprintf(key, sizeof key, "FoundationOutline.%d", i);
        ext->outline[i] = ArtINI.Get_String(image, key, "", text, sizeof text) ? parse_cell(text) : REFRESH_EOL;
    }
    ext->outline[outline] = REFRESH_EOL;
    type.Size = (BSizeType)ARES_CUSTOM_FOUNDATION;
    type.OccupyList = ext->cells;
    type.ExitList = ext->outline;
    if (getenv("RA2_NATIVE_ARES_LOG"))
        fprintf(stderr, "ares: [%s] custom foundation %dx%d, %d cells, outline %d\n", type.Name(), ext->width, ext->height, unique, outline);
    return true;
}

void foundation_removed(BuildingTypeClass const *type) { exts.remove(type); building_art_removed(type); }

int foundation_width(BuildingTypeClass const *type)
{
    FoundationExt *ext = exts.find(type);
    return ext && ext->custom ? ext->width : -1;
}

int foundation_height(BuildingTypeClass const *type)
{
    FoundationExt *ext = exts.find(type);
    return ext && ext->custom ? ext->height : -1;
}

Cell const *foundation_outline(BuildingTypeClass const *type)
{
    FoundationExt *ext = exts.find(type);
    return ext && ext->custom ? ext->outline : nullptr;
}

// RadarClass::Get_Foundation for a custom foundation (Antares RadarClass_GetFoundationShape and
// UpdateFoundationRadarShape, 0x656584, 0x6563B0): the same diamond the game draws for its own
// sizes, made again when the radar's zoom changes.
FOUNDATION_LIST const *foundation_radar(BuildingTypeClass const *type, float zoom)
{
    FoundationExt *ext = exts.find(type);
    if (!ext || !ext->custom) return nullptr;
    if (ext->radar_zoom != zoom) {
        ext->radar_zoom = zoom;
        ext->radar.Clear();
        auto transform = [](int length, double factor) -> int {
            double l = length * factor + 0.5;
            double least = length == 1 ? 1.0 : 2.0;
            if (l < least) l = least;
            return (int)l;
        };
        int px = transform(ext->width, zoom);
        int py = transform(ext->height, zoom);
        int rows = px + py - 1;
        for (int i = 0; i < rows; ++i) {
            int start = i >= py ? i - 2 * py + 2 : -i;
            int end = i >= px ? 2 * px - i - 2 : i;
            for (int j = start; j <= end; ++j) ext->radar.Add(Point2D(j, i));
        }
    }
    return &ext->radar;
}

Cell const *foundation_copy(Cell const *list, int which)
{
    Buffer &b = buffers[which & 1];
    int length = 0;
    while (list[length] != REFRESH_EOL) ++length;
    if (length + 1 > b.room) {
        b.room = length + 1 > 64 ? length + 1 : 64;
        b.cells = (Cell *)realloc(b.cells, b.room * sizeof(Cell));
    }
    memcpy(b.cells, list, (length + 1) * sizeof(Cell));
    return b.cells;
}

// Tactical::Draw_Placement (Antares sub_6D5030_CustomFoundation, 0x6D50FB, 0x6D5573): the cells the
// placement grid covers, from the list's own bounds (a custom foundation may reach left or up).
void foundation_bounds(Cell const *list, Cell &start, Cell &end)
{
    int left = 0, top = 0, right = 0, bottom = 0;
    if (list && *list != REFRESH_EOL) {
        left = top = 512;
        right = bottom = -512;
        for (Cell const *c = list; *c != REFRESH_EOL; ++c) {
            if (c->X < left) left = c->X;
            if (c->X > right) right = c->X;
            if (c->Y < top) top = c->Y;
            if (c->Y > bottom) bottom = c->Y;
        }
    }
    int w = right >= left ? right - left + 1 : 1;
    int h = bottom >= top ? bottom - top + 1 : 1;
    start = Cell((short)left, (short)top);
    end = Cell((short)(left + w), (short)(top + h));
}

// MapClass::AddContentAt/RemoveContentAt (Antares ..._Foundation_OccupyHeight, 0x568565, 0x568997,
// BuildingExt::GetCoveredCells): the cells a building's height covers, each once.
Cell const *covered_cells(Cell const *list, Cell const &at, int height, int *count)
{
    static Cell *cells = nullptr;
    static int room = 0;
    int length = 0;
    while (list[length] != REFRESH_EOL) ++length;
    int need = length * (height > 0 ? height : 0);
    if (need > room) {
        room = need;
        cells = (Cell *)realloc(cells, room * sizeof(Cell));
    }
    int n = 0;
    for (int i = 0; i < length; ++i) {
        Cell c = at + list[i];
        for (int k = height; k > 0; --k) {
            cells[n++] = c;
            c.X--;
            c.Y--;
        }
    }
    qsort(cells, n, sizeof(Cell), [](void const *a, void const *b) -> int {
        Cell const &l = *(Cell const *)a, &r = *(Cell const *)b;
        if (l.X != r.X) return l.X > r.X ? -1 : 1;
        if (l.Y != r.Y) return l.Y > r.Y ? -1 : 1;
        return 0;
    });
    int unique = 0;
    for (int i = 0; i < n; ++i)
        if (!unique || cells[unique - 1] != cells[i]) cells[unique++] = cells[i];
    *count = unique;
    return cells;
}
}  // namespace ares
