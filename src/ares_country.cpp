// SPDX-License-Identifier: BSD-4-Clause
// Ares's country (HouseType) load screen keys in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/HouseType/Hooks.cpp LoadProgressMgr_Draw_*, LoadScreenPal_Load;
// Body.cpp's defaults), Copyright (c) 2008+, All Ares Contributors.
//   [Country] File.LoadScreen= (the skirmish load screen's picture; "%s" is the resolution, 800 or 640),
//   File.LoadScreenPAL= (its palette), LoadScreenText.Name=, LoadScreenText.SpecialName=,
//   LoadScreenText.Brief= (string table labels).
// The game picks these by the country's index in [Countries] (0 America ... 9 Yuri), so a mod that
// orders its countries otherwise (Mental Omega: 6 is PsiCorps, Yuri's side) got another country's
// picture in the wrong palette. Without a key, a country with one of the ten stock IDs gets that stock
// country's, as Ares does, and any other country Ares's "Unknown" ones.
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "globals.h"
#include "houstype.h"
#include "stringtable.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"
#include "srfcache.h"

namespace ares {
namespace {
struct LoadScreen {
    char file[64] = "";
    char palette[32] = "";
    char name[64] = "";
    char special[64] = "";
    char brief[64] = "";
    char flag[32] = "";      // File.Flag (a PCX; blank: none)
    bool flag_set = false;
};
ExtMap<AbstractTypeClass, LoadScreen> exts;
char const *const stock[10] = {"Americans", "Alliance", "French", "Germans", "British", "Africans",
    "Arabs", "Confederation", "Russians", "YuriCountry"};

LoadScreen const *read(int country)
{
    if (country < 0 || country >= HouseTypes.Count() || !HouseTypes[country] || !RuleINI) return NULL;
    AbstractTypeClass const *type = (AbstractTypeClass const *)HouseTypes[country];
    if (LoadScreen *ext = exts.find(type)) return ext;
    LoadScreen &ext = *exts.find_or_make(type);
    char const *section = type->Name();
    RuleINI->Get_String(section, "File.LoadScreen", "", ext.file, sizeof ext.file);
    RuleINI->Get_String(section, "File.LoadScreenPAL", "", ext.palette, sizeof ext.palette);
    RuleINI->Get_String(section, "LoadScreenText.Name", "", ext.name, sizeof ext.name);
    RuleINI->Get_String(section, "LoadScreenText.SpecialName", "", ext.special, sizeof ext.special);
    RuleINI->Get_String(section, "LoadScreenText.Brief", "", ext.brief, sizeof ext.brief);
    // File.Flag (Antares HouseTypeExt LoadFromINIFile, ReadShpOrPcxImage): the stock IDs default to the
    // game's own flags, any other country to rani.pcx (InitializeConstants "Unknown").
    {
        static char const *const stock_flags[10] = {"usai.pcx", "japi.pcx", "frai.pcx", "geri.pcx", "gbri.pcx",
            "djbi.pcx", "arbi.pcx", "lati.pcx", "rusi.pcx", "yrii.pcx"};
        char const *def = "rani.pcx";
        for (int i = 0; i < 10; ++i) if (!strcasecmp(section, stock[i])) def = stock_flags[i];
        char buf[64] = "";
        if (RuleINI->Get_String(section, "File.Flag", def, buf, sizeof buf) > 0 || !buf[0]) {
            snprintf(ext.flag, sizeof ext.flag, "%s", buf);
        }
        ext.flag_set = true;
    }
    // A country that is none of the ten stock ones gets Ares's "Unknown" defaults (Antares HouseTypeExt
    // InitializeConstants): the game's own tables stop at index 9, and its unit name had no text at all
    // (a crash copying it, Mental Omega's Guild2 and Guild3).
    bool stock_id = false;
    for (int i = 0; i < 10; ++i) if (!strcasecmp(section, stock[i])) stock_id = true;
    if (!stock_id) {
        if (!ext.file[0]) strcpy(ext.file, "ls%sobs.shp");
        if (!ext.palette[0]) strcpy(ext.palette, "mplsobs.pal");
        if (!ext.name[0]) strcpy(ext.name, "GUI:Unknown");
        if (!ext.special[0]) strcpy(ext.special, "GUI:Unknown");
        if (!ext.brief[0]) strcpy(ext.brief, "GUI:Unknown");
    }
    return &ext;
}
}  // namespace

// The stock index (0-9) whose picture, palette and text the game's own tables give a country without
// the keys: its ID's place among the stock IDs, else its own index.
int vanilla_country(int country)
{
    if (country < 0 || country >= HouseTypes.Count() || !HouseTypes[country]) return country;
    char const *id = ((AbstractTypeClass const *)HouseTypes[country])->Name();
    for (int i = 0; i < 10; ++i)
        if (!strcasecmp(id, stock[i])) return i;
    return country;
}

bool load_screen_file(char *name, int country, char const *res)
{
    LoadScreen const *ext = read(country);
    if (!ext || !ext->file[0]) return false;
    snprintf(name, 32, ext->file, res);
    return true;
}

char const *load_screen_palette(int country)
{
    LoadScreen const *ext = read(country);
    return ext && ext->palette[0] ? ext->palette : NULL;
}

// kind 0: the country's name, 1: its special unit's, 2: the briefing.
wchar_t const *load_screen_text(int country, int kind)
{
    LoadScreen const *ext = read(country);
    if (!ext) return NULL;
    char const *label = kind == 0 ? ext->name : kind == 1 ? ext->special : ext->brief;
    if (!label[0]) return NULL;
    return StringTable::LoadString(label, NULL, __FILE__, __LINE__);
}

// Antares Game_GetFlagSurface (0x4E3562): a country's skirmish/lobby flag is its File.Flag picture, so
// the countries past the game's ten (Mental Omega's) show theirs instead of nothing.
Surface *country_flag(int country)
{
    LoadScreen const *ext = read(country);
    if (!ext || !ext->flag[0]) return NULL;
    Surface *surface = SurfaceCache.GetSurface(ext->flag, NULL);
    if (!surface && SurfaceCache.CachePCX(ext->flag, 2, false)) surface = SurfaceCache.GetSurface(ext->flag, NULL);
    if (!surface && getenv("RA2_NATIVE_ARES_LOG")) fprintf(stderr, "ares: [%s] File.Flag=%s could not be loaded\n",
        ((AbstractTypeClass const *)HouseTypes[country])->Name(), ext->flag);
    return surface;
}

void country_type_removed(AbstractTypeClass const *type) { exts.remove(type); spy_country_removed((HouseTypeClass const *)type); }
}  // namespace ares
