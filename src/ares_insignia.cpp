// SPDX-License-Identifier: BSD-4-Clause
// Ares's insignia keys in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.Insignia.cpp, Ext/TechnoType/Body.cpp), Copyright (c) 2008+,
// All Ares Contributors.
//   [TechnoType] Insignia.Rookie=, Insignia.Veteran=, Insignia.Elite= (a SHP name, ".shp" added): the
//   rank's insignia in place of pips.shp's (frame 0 of it); InsigniaFrame.Rookie=/Veteran=/Elite=: the
//   frame drawn (of the custom shape or of pips.shp; -1, the default, keeps the usual one).
// Not ported: Insignia.ShowEnemy and [General] EnemyInsignia (the game's own visibility stands).
#include "always.h"
#include "ccini.h"
#include "filesystem.h"
#include "techno.h"
#include "techtype.h"
#include "ext_map.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
struct InsigniaExt {
    ShapeSet const *shape[3] = {nullptr, nullptr, nullptr};
    int frame[3] = {-1, -1, -1};
};
ExtMap<TechnoTypeClass, InsigniaExt> exts;
char const *const ranks[3] = {"Rookie", "Veteran", "Elite"};

struct Loaded { char name[40]; ShapeSet const *shape; };
Loaded loaded[128];
int loaded_count = 0;

ShapeSet const *load_shape(char const *name)
{
    char file[40];
    snprintf(file, sizeof file, "%s.shp", name);
    for (int i = 0; i < loaded_count; ++i)
        if (!strcasecmp(loaded[i].name, file)) return loaded[i].shape;
    ShapeSet const *shape = (ShapeSet const *)FileSystem::LoadFile(file, false);
    if (loaded_count < (int)(sizeof loaded / sizeof loaded[0])) {
        snprintf(loaded[loaded_count].name, sizeof loaded[0].name, "%s", file);
        loaded[loaded_count++].shape = shape;
    }
    return shape;
}
}  // namespace

void insignia_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char key[40], name[32];
    InsigniaExt *ext = exts.find(&type);
    for (int r = 0; r < 3; ++r) {
        snprintf(key, sizeof key, "Insignia.%s", ranks[r]);
        if (ini.Get_String(section, key, "", name, sizeof name) && name[0]) {
            if (!ext) ext = exts.find_or_make(&type);
            ext->shape[r] = load_shape(name);
        }
        snprintf(key, sizeof key, "InsigniaFrame.%s", ranks[r]);
        if (ini.Get_String(section, key, "", name, sizeof name) && name[0]) {
            if (!ext) ext = exts.find_or_make(&type);
            ext->frame[r] = ini.Get_Int(section, key, -1);
        }
    }
}

void insignia_type_removed(TechnoTypeClass const *type) { exts.remove(type); }

// TechnoClass::DrawVeterancyPips: the shape and frame for the techno's rank (frame -1: none).
void insignia(TechnoClass const *techno, ShapeSet const *&shapes, int &frame)
{
    InsigniaExt *ext = exts.find(techno->Techno_Type_Class());
    if (!ext) return;
    int r = techno->Veterancy.Is_Elite() ? 2 : techno->Veterancy.Is_Veteran() ? 1 : 0;
    if (ext->shape[r]) {
        shapes = ext->shape[r];
        frame = 0;
    }
    if (ext->frame[r] >= 0) frame = ext->frame[r];
}
}  // namespace ares
