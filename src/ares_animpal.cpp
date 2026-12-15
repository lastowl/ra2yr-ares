// SPDX-License-Identifier: BSD-4-Clause
// Ares's CustomPalette= for animations in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/AnimType/Body.cpp, Hooks.cpp AnimClass_Draw_SetPalette,
// Utilities/Constructs.cpp CustomPalette), Copyright (c) 2008+, All Ares Contributors.
//   [Anim] CustomPalette=<file.pal>: the animation draws in that palette, not ANIM.PAL ("~~~" in the
//   name is the theater's suffix). Each palette file is made into one converter, shared by the
//   animations that name it (Mental Omega names oldunitpal.pal in 182 of them).
#include "always.h"
#include "ccini.h"
#include "animtype.h"
#include "convert.h"
#include "filesystem.h"
#include "rgb.h"
#include "palette.h"
#include "_palette.h"
#include "scenario.h"
#include "_surface.h"
#include "_theater.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"


namespace ares {
namespace {
struct AnimPal { ConvertClass *convert = nullptr; };
ExtMap<AnimTypeClass, AnimPal> anims;
struct Loaded { char name[32]; ConvertClass *convert; };
Loaded loaded[128];
int loaded_count = 0;

ConvertClass *palette_convert(char const *file)
{
    for (int i = 0; i < loaded_count; ++i)
        if (!strcasecmp(loaded[i].name, file)) return loaded[i].convert;
    if (loaded_count >= (int)(sizeof loaded / sizeof loaded[0]) || !VisibleSurface) return NULL;
    void const *data = FileSystem::LoadFile(file, false);
    ConvertClass *convert = NULL;
    if (data) {
        PaletteClass pal;
        memmove(&pal[0], data, sizeof(pal));
        for (int index = 0; index < 256; index++)
            pal[index] = RGBClass((unsigned char)(pal[index].Get_Red() << 2),
                (unsigned char)(pal[index].Get_Green() << 2), (unsigned char)(pal[index].Get_Blue() << 2));
        convert = new ConvertClass(pal, GamePalette, *VisibleSurface, 0x35, false);
        if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: CustomPalette %s loaded\n", file);
    } else if (getenv("RA2_NATIVE_ARES_LOG")) {
        fprintf(stderr, "ares: CustomPalette %s not found\n", file);
    }
    snprintf(loaded[loaded_count].name, sizeof loaded[0].name, "%s", file);
    loaded[loaded_count++].convert = convert;   // a missing file is remembered too
    return convert;
}
}  // namespace

// AnimTypeClass::Read_INI (the art INI).
void anim_type_read_ini(AnimTypeClass &type, CCINIClass &ini)
{
    char file[32];
    if (!ini.Get_String(type.Name(), "CustomPalette", "", file, sizeof file) || !file[0]) return;
    if (char *suffix = strstr(file, "~~~")) {
        TheaterType theater = Scen ? Scen->Theater : THEATER_TEMPERATE;
        if (theater >= 0 && theater < THEATER_COUNT) memcpy(suffix, Theaters[theater].Suffix, 3);
    }
    anims.find_or_make(&type)->convert = palette_convert(file);
}

void anim_type_removed(AnimTypeClass const *type) { anims.remove(type); }

// AnimClass::Draw: the converter an animation with no lighting of its own draws through.
ConvertClass *anim_palette(AnimTypeClass const *type)
{
    AnimPal *pal = type ? anims.find(type) : NULL;
    return pal ? pal->convert : NULL;
}
}  // namespace ares
