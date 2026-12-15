// SPDX-License-Identifier: BSD-4-Clause
// Ares's PCX cameos in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Cameos.cpp, Utilities/Constructs.h AresPCXFile, Ext/TechnoType
// CameoIsElite), Copyright (c) 2008+, All Ares Contributors.
//   [<image> in art] CameoPCX=, AltCameoPCX=: a 60x48 PCX for the sidebar in place of the SHP cameo
//   (the alternative one when the player's units of the type start veteran);
//   [<superweapon> in rules] SidebarPCX=: likewise for a superweapon.
//   [<image> in art] CameoPalette=, [<superweapon> in rules] SidebarPalette=: the palette the SHP cameo is drawn
//   with (default the game's cameo palette; ~~~ takes the theater's suffix).
// The PCX goes through the game's surface cache (SurfaceCache); magenta is
// see-through (PCX::DefaultTransparentColor).
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "dsurface.h"
#include "house.h"
#include "srfcache.h"
#include "suprtype.h"
#include "globals.h"
#include <ctype.h>
#include "techtype.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "convert.h"
#include "filesystem.h"
#include "palette.h"
#include "scenario.h"
#include "rgb.h"
#include "_palette.h"
#include "_surface.h"
#include "_theater.h"
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct PcxFile {
    char name[0x20] = {0};
    bool checked = false;
    bool exists = false;
    void set(char const *text)
    {
        strncpy(name, text, sizeof name - 1);
        name[sizeof name - 1] = 0;
        for (char *p = name; *p; ++p) *p = (char)tolower((unsigned char)*p);
        checked = exists = false;
    }
    Surface *surface()
    {
        if (!name[0]) return nullptr;
        if (!checked) {
            checked = true;
            exists = SurfaceCache.GetSurface(name) || SurfaceCache.CachePCX(name, 2, 0);
            if (!exists && getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: PCX file %s not found\n", name);
        }
        return exists ? SurfaceCache.GetSurface(name) : nullptr;
    }
};
// A CameoPalette= / SidebarPalette= file, loaded once (Antares CustomPalette, PaletteMode::Default: the
// palette against itself on the alternate surface). Each name is loaded once and kept for the session.
struct CameoPal { char name[0x20]; ConvertClass *convert; };
CameoPal pals[64];
int pal_count = 0;

ConvertClass *cameo_palette_named(char const *file)
{
    if (!file || !file[0]) return nullptr;
    for (int i = 0; i < pal_count; ++i)
        if (!strcasecmp(pals[i].name, file)) return pals[i].convert;
    Surface *surface = AlternateSurface ? AlternateSurface : VisibleSurface;
    if (pal_count >= (int)(sizeof pals / sizeof *pals) || !surface) return nullptr;
    ConvertClass *convert = nullptr;
    if (void const *data = FileSystem::LoadFile(file, false)) {
        PaletteClass pal;
        memmove(&pal[0], data, sizeof(pal));
        for (int index = 0; index < 256; index++)
            pal[index] = RGBClass((unsigned char)(pal[index].Get_Red() << 2), (unsigned char)(pal[index].Get_Green() << 2),
                (unsigned char)(pal[index].Get_Blue() << 2));
        convert = new ConvertClass(pal, pal, *surface, 1, false);
        if (getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: cameo palette %s loaded\n", file);
    } else if (getenv("RA2_NATIVE_ARES_LOG")) {
        fprintf(stderr, "ares: cameo palette %s not found\n", file);
    }
    snprintf(pals[pal_count].name, sizeof pals[0].name, "%s", file);
    pals[pal_count++].convert = convert;   // a missing file is remembered too
    return convert;
}

struct CameoExt {
    bool read = false;
    PcxFile normal, alt;
    char palette[0x20] = {0};   // CameoPalette= (art) / SidebarPalette= (rules)
};

void theater_name(char *file)
{
    if (char *suffix = strstr(file, "~~~")) {
        TheaterType theater = Scen ? Scen->Theater : THEATER_TEMPERATE;
        if (theater >= 0 && theater < THEATER_COUNT) memcpy(suffix, Theaters[theater].Suffix, 3);
    }
}
ExtMap<AbstractTypeClass, CameoExt> exts;

CameoExt &techno_ext(TechnoTypeClass const *type)
{
    CameoExt &ext = *exts.find_or_make(type);
    if (!ext.read) {
        ext.read = true;
        char text[0x20];
        char const *image = type->Graphic_Name();
        if (ArtINI.Get_String(image, "CameoPCX", "", text, sizeof text)) ext.normal.set(text);
        if (ArtINI.Get_String(image, "AltCameoPCX", "", text, sizeof text)) ext.alt.set(text);
        ArtINI.Get_String(image, "CameoPalette", "", ext.palette, sizeof ext.palette);
        theater_name(ext.palette);
    }
    return ext;
}

// TechnoTypeExt::CameoIsElite, as far as the game knows it: a trainable type the player's
// infiltrated barracks or war factory makes veteran.
bool cameo_is_elite(TechnoTypeClass const *type)
{
    if (spy_cameo_elite(type)) return true;
    if (!PlayerPtr || !type->IsTrainable) return false;
    switch (type->Fetch_RTTI()) {
    case RTTI_INFANTRYTYPE: return PlayerPtr->BarracksInfiltrated;
    case RTTI_UNITTYPE: return PlayerPtr->WarFactoryInfiltrated;
    case RTTI_BUILDINGTYPE: return PlayerPtr->WarFactoryInfiltrated && type->UndeploysInto != NULL;
    default: return false;
    }
}
}  // namespace

// StripClass::Draw_It (Antares StripClass_Draw_TechnoType_PCX, 0x6A980A).
Surface *techno_cameo_pcx(TechnoTypeClass const *type)
{
    if (!type) return nullptr;
    CameoExt &ext = techno_ext(type);
    if (cameo_is_elite(type))
        if (Surface *alt = ext.alt.surface()) return alt;
    return ext.normal.surface();
}

// StripClass::Draw_It (Antares StripClass_Draw_SuperWeapon_PCX, 0x6A9952).
Surface *super_cameo_pcx(SuperWeaponTypeClass const *type)
{
    if (!type || !RuleINI) return nullptr;
    CameoExt &ext = *exts.find_or_make(type);
    if (!ext.read) {
        ext.read = true;
        char text[0x20];
        if (RuleINI->Get_String(type->Name(), "SidebarPCX", "", text, sizeof text)) ext.normal.set(text);
        RuleINI->Get_String(type->Name(), "SidebarPalette", "", ext.palette, sizeof ext.palette);
        theater_name(ext.palette);
    }
    return ext.normal.surface();
}

// SuperWeaponTypeClass::Read_INI: SidebarPCX= and SidebarPalette= from each rules file read (a game mode's
// included), not only RULESMD.INI.
void cameo_read_super(SuperWeaponTypeClass const &type, CCINIClass &ini)
{
    CameoExt &ext = *exts.find_or_make(&type);
    ext.read = true;
    char text[0x20];
    if (ini.Get_String(type.Name(), "SidebarPCX", "", text, sizeof text) && text[0]) ext.normal.set(text);
    if (ini.Get_String(type.Name(), "SidebarPalette", "", text, sizeof text) && text[0]) {
        snprintf(ext.palette, sizeof ext.palette, "%s", text);
        theater_name(ext.palette);
    }
}

// StripClass::Draw_It (Antares StripClass_Draw_Main 0x6A9A2A): the cameo's CameoPalette= (art, techno types)
// or SidebarPalette= (rules, superweapons); null: the game's cameo palette.
ConvertClass *techno_cameo_palette(TechnoTypeClass const *type)
{
    if (!type) return nullptr;
    CameoExt &ext = techno_ext(type);
    ConvertClass *convert = cameo_palette_named(ext.palette);
    static int told = 0;
    if (convert && told < 3 && getenv("RA2_NATIVE_ARES_LOG")) { ++told; fprintf(stderr, "ares: [%s] cameo drawn with %s\n", type->Name(), ext.palette); }
    return convert;
}

ConvertClass *super_cameo_palette(SuperWeaponTypeClass const *type)
{
    if (!type) return nullptr;
    super_cameo_pcx(type);   // reads the keys
    CameoExt const *ext = exts.find(type);
    ConvertClass *convert = ext ? cameo_palette_named(ext->palette) : nullptr;
    static int told = 0;
    if (convert && told < 3 && getenv("RA2_NATIVE_ARES_LOG")) { ++told; fprintf(stderr, "ares: [%s] cameo drawn with %s\n", type->Name(), ext->palette); }
    return convert;
}

void cameo_removed(AbstractTypeClass const *type) { exts.remove(type); }

// Antares StripClass_Draw_DrawPCX (0x6A9A43): the PCX at x,y, clipped to the 60x48 cameo and the
// surface, magenta left out.
void draw_cameo_pcx(Surface &to, Surface &from, int x, int y)
{
    unsigned short *dest = (unsigned short *)to.Lock();
    if (!dest) return;
    unsigned short *src = (unsigned short *)from.Lock();
    if (!src) { to.Unlock(); return; }
    unsigned short const clear = (unsigned short)DSurface::Build_Hicolor_Pixel(255, 0, 255);
    int w = from.Get_Width() < 60 ? from.Get_Width() : 60;
    int h = from.Get_Height() < 48 ? from.Get_Height() : 48;
    int pitch = to.Stride() / 2;
    int from_pitch = from.Stride() / 2;
    for (int row = 0; row < h; ++row) {
        int ty = y + row;
        if (ty < 0 || ty >= to.Get_Height()) continue;
        for (int col = 0; col < w; ++col) {
            int tx = x + col;
            if (tx < 0 || tx >= to.Get_Width()) continue;
            unsigned short v = src[row * from_pitch + col];
            if (v != clear) dest[ty * pitch + tx] = v;
        }
    }
    from.Unlock();
    to.Unlock();
}
}  // namespace ares
