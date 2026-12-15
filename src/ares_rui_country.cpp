// SPDX-License-Identifier: BSD-4-Clause
// More Ares country (HouseType) and unit interface keys in the native Yuri's Revenge (ares/README.md):
// ported from Antares (vendor/antares/src/Ext/HouseType/Body.cpp InitializeConstants, LoadFromRulesFile,
// LoadFromINIFile, PickRandomCountry; Ext/HouseType/Hooks.cpp StripClass_Draw_DrawObserverBackground
// 0x6AA0CA, StripClass_Draw_DrawObserverFlag 0x6AA164, HTExt_PickRandom_Human 0x69B774,
// HTExt_PickRandom_AI 0x69B670; Ext/Side/Hooks.cpp LoadProgressMgr_Draw_SkipShadowOnNullString
// 0x553820/0x553E54/0x55403D; Ext/TechnoType/Body.cpp LoadTurrets' WeaponUIName%u,
// Hooks.UIName.cpp UnitClass_GetUIName 0x746B89), Copyright (c) 2008+, All Ares Contributors.
//   [Country] File.ObserverBackground= (the picture behind a player's row in the observer's sidebar: a SHP,
//   or a .pcx of 121x96; blank: none), File.ObserverFlag= (the player's flag there, at +70,+70: a SHP, or a
//   .pcx of 45x21), File.ObserverFlagAltPalette=yes (draw the SHP flag in the Yuri palette). Ares's
//   defaults by ID: the ten stock countries get obsalli/obssovi/obsyuri.shp and <flag>i.shp (YuriCountry
//   in the alt palette); any other country none. The game picked the background by side (0-2) and the flag
//   by country index (0-9), so a mod's other countries showed none or another country's.
//   [Country] RandomSelectionWeight= (default 1), AIRandomSelectionWeight= (the AI's draw; default the
//   former): the weight of the country when "Random" is picked; the game drew one of the first ten.
//   [VehicleType] WeaponUIName<n>= (string table label): the name a Gunner=yes vehicle shows for its
//   weapon n (1-based), in place of "<passenger weapon> <unit>".
//   The skirmish loading screen skips drawing a country name, briefing or "loading" text that is empty
//   (the game drew its shadow box anyway).
// Not ported: ParentCountry inheritance (as the other country groups).
#include "always.h"
#include <windows.h>
#undef LoadString
#include "ccini.h"
#include "_rules.h"
#include "globals.h"
#include "houstype.h"
#include "house.h"
#include "scenario.h"
#include "session.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "stringtable.h"
#include "srfcache.h"
#include "dsurface.h"
#include "filesystem.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

void say(int &told, int cap, char const *format, ...)
{
    if (!logging() || told >= cap) return;
    ++told;
    va_list args;
    va_start(args, format);
    fputs("ares: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}

char const *const stock_ids[10] = {"Americans", "Alliance", "French", "Germans", "British", "Africans",
    "Arabs", "Confederation", "Russians", "YuriCountry"};
char const *const stock_flags[10] = {"usai.shp", "japi.shp", "frai.shp", "geri.shp", "gbri.shp", "djbi.shp",
    "arbi.shp", "lati.shp", "rusi.shp", "yrii.shp"};
char const *const stock_backs[10] = {"obsalli.shp", "obsalli.shp", "obsalli.shp", "obsalli.shp", "obsalli.shp",
    "obssovi.shp", "obssovi.shp", "obssovi.shp", "obssovi.shp", "obsyuri.shp"};

// A File.* picture: a SHP from the mixes or a PCX through the game's surface cache (Antares
// ReadShpOrPcxImage, AresPCXFile).
struct Picture {
    char name[32] = "";
    bool pcx = false;
    bool looked = false;
    void const *shape = NULL;
    void set(char const *text)
    {
        snprintf(name, sizeof name, "%s", text);
        for (char *p = name; *p; ++p) *p = (char)tolower((unsigned char)*p);
        pcx = strstr(name, ".pcx") != NULL;
        looked = false;
        shape = NULL;
    }
    void const *get_shape()
    {
        if (!name[0] || pcx) return NULL;
        if (!looked) {
            looked = true;
            shape = FileSystem::LoadFile(name, false);
            if (!shape && logging()) fprintf(stderr, "ares: observer picture %s not found\n", name);
        }
        return shape;
    }
    Surface *get_pcx()
    {
        if (!name[0] || !pcx) return NULL;
        Surface *surface = SurfaceCache.GetSurface(name, NULL);
        if (!surface && !looked) {
            looked = true;
            if (SurfaceCache.CachePCX(name, 2, false)) surface = SurfaceCache.GetSurface(name, NULL);
            if (!surface && logging()) fprintf(stderr, "ares: observer picture %s not found\n", name);
        }
        return surface;
    }
};

struct Country {
    bool read = false;
    Picture background, flag;
    bool flag_alt_palette = false;
    int weight = 1;
    int ai_weight = -1;   // -1: not set (the AI uses RandomSelectionWeight)
};
ExtMap<AbstractTypeClass, Country> countries;

Country *country(HouseTypeClass const *type)
{
    if (!type) return NULL;
    AbstractTypeClass const *key = (AbstractTypeClass const *)type;
    Country &c = *countries.find_or_make(key);
    if (c.read || !RuleINI) return &c;
    c.read = true;
    char const *id = key->Name();
    int stock = -1;
    for (int i = 0; i < 10; ++i) if (!strcasecmp(id, stock_ids[i])) stock = i;
    if (stock >= 0) {
        c.background.set(stock_backs[stock]);
        c.flag.set(stock_flags[stock]);
        c.flag_alt_palette = stock == 9;
    }
    // Read from the rules, as the other country keys here (ares_country.cpp, ares_countryui.cpp). A key that
    // is present but blank means "no picture" (Antares ReadShpOrPcxImage, INIClass::IsBlank).
    char buf[64];
    CCINIClass const *ini = RuleINI;
    if (ini->Is_Present(id, "File.ObserverBackground")) {
        ini->Get_String(id, "File.ObserverBackground", "", buf, sizeof buf);
        c.background.set(strcasecmp(buf, "none") && strcasecmp(buf, "<none>") ? buf : "");
    }
    if (ini->Is_Present(id, "File.ObserverFlag")) {
        ini->Get_String(id, "File.ObserverFlag", "", buf, sizeof buf);
        c.flag.set(strcasecmp(buf, "none") && strcasecmp(buf, "<none>") ? buf : "");
    }
    c.flag_alt_palette = ini->Get_Bool(id, "File.ObserverFlagAltPalette", c.flag_alt_palette);
    c.weight = ini->Get_Int(id, "RandomSelectionWeight", c.weight);
    c.ai_weight = ini->Get_Int(id, "AIRandomSelectionWeight", c.ai_weight);
    static int told = 0;
    if (c.weight != 1 || c.ai_weight >= 0 || stock < 0) {
        say(told, 12, "country %s: observer background %s flag %s, random weight %d (AI %d)", id,
            c.background.name[0] ? c.background.name : "none", c.flag.name[0] ? c.flag.name : "none", c.weight,
            c.ai_weight >= 0 ? c.ai_weight : c.weight);
    }
    return &c;
}

// PCX::BlitToSurface: the picture's top-left w x h, magenta see-through, clipped to the surface.
void blit_pcx(Surface &to, Surface &from, int x, int y, int w, int h)
{
    unsigned short *dest = (unsigned short *)to.Lock();
    if (!dest) return;
    unsigned short *src = (unsigned short *)from.Lock();
    if (!src) { to.Unlock(); return; }
    unsigned short const clear = (unsigned short)DSurface::Build_Hicolor_Pixel(255, 0, 255);
    if (w > from.Get_Width()) w = from.Get_Width();
    if (h > from.Get_Height()) h = from.Get_Height();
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

// ---- WeaponUIName<n> --------------------------------------------------------------------------------
struct WeaponNames {
    int count = 0;
    char (*labels)[32] = NULL;
    ~WeaponNames() { delete[] labels; }
};
ExtMap<AbstractTypeClass, WeaponNames> weapon_names;
}  // namespace

// ---- the observer's sidebar (StripClass::Draw, Antares 0x6AA0CA / 0x6AA164) ------------------------------

// The background of a player's row at (x, y): a SHP for the caller to draw (with the observer drawer), or
// NULL (a PCX is blitted here, else nothing is drawn).
void const *rui_observer_background(HouseTypeClass const *type, Surface &surface, int x, int y)
{
    Country *c = country(type);
    if (!c) return NULL;
    static int told = 0;
    if (void const *shape = c->background.get_shape()) {
        say(told, 4, "observer background of %s: %s", ((AbstractTypeClass const *)type)->Name(), c->background.name);
        return shape;
    }
    if (Surface *pcx = c->background.get_pcx()) {
        say(told, 4, "observer background of %s: %s (PCX)", ((AbstractTypeClass const *)type)->Name(), c->background.name);
        blit_pcx(surface, *pcx, x, y, 121, 96);
    }
    return NULL;
}

// The flag of a player's row: a SHP to draw at (x + 70, y + 70), alt set when it takes the Yuri palette;
// NULL when a PCX was blitted here (45x21 at +70,+70) or there is none.
void const *rui_observer_flag(HouseTypeClass const *type, Surface &surface, int x, int y, bool &alt)
{
    alt = false;
    Country *c = country(type);
    if (!c) return NULL;
    static int told = 0;
    if (void const *shape = c->flag.get_shape()) {
        alt = c->flag_alt_palette;
        say(told, 4, "observer flag of %s: %s%s", ((AbstractTypeClass const *)type)->Name(), c->flag.name,
            alt ? " (alt palette)" : "");
        return shape;
    }
    if (Surface *pcx = c->flag.get_pcx()) {
        say(told, 4, "observer flag of %s: %s (PCX)", ((AbstractTypeClass const *)type)->Name(), c->flag.name);
        blit_pcx(surface, *pcx, x + 70, y + 70, 45, 21);
    }
    return NULL;
}

// ---- Random country (SessionClass 0x69B760 / 0x69B670; Antares HouseTypeExt::PickRandomCountry) -------
// A weighted draw over the Multiplay=yes countries with the scenario's generator (RandomRanged(1, total));
// -1 if none has a weight (Ares stops the game there; the caller keeps the game's own draw).
int rui_pick_random_country(bool human)
{
    unsigned total = 0;
    for (int i = 0; i < HouseTypes.Count(); ++i) {
        HouseTypeClass *type = HouseTypes[i];
        if (!type || !type->IsMultiplay) continue;
        Country *c = country(type);
        int weight = (!human && c->ai_weight >= 0) ? c->ai_weight : c->weight;
        if (weight > 0) total += (unsigned)weight;
    }
    static int told = 0;
    if (!total) {
        say(told, 4, "no country can be picked at random (all RandomSelectionWeight 0)");
        return -1;
    }
    unsigned value = (unsigned)Scen->RandomNumber(1, (int)total);
    unsigned acc = 0;
    for (int i = 0; i < HouseTypes.Count(); ++i) {
        HouseTypeClass *type = HouseTypes[i];
        if (!type || !type->IsMultiplay) continue;
        Country *c = country(type);
        int weight = (!human && c->ai_weight >= 0) ? c->ai_weight : c->weight;
        if (weight <= 0) continue;
        acc += (unsigned)weight;
        if (acc >= value) {
            say(told, 8, "random country for %s: %s (%u of %u)", human ? "a player" : "the AI",
                ((AbstractTypeClass const *)type)->Name(), value, total);
            return i;
        }
    }
    return -1;
}

void rui_country_removed(AbstractTypeClass const *type) { countries.remove(type); }

// Load_Game (ares::after_load): new rules, so the keys are read again on first use.
void rui_country_reset() { countries.clear(); }

// ---- WeaponUIName<n> (TechnoTypeClass Read_INI; UnitClass::Full_Name 0x746B89) ------------------------
void rui_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    int count = type.WeaponCount > 18 ? type.WeaponCount : 18;
    if (count > 64) count = 64;
    WeaponNames *names = weapon_names.find((AbstractTypeClass const *)&type);
    char key[32], buf[32];
    for (int i = 0; i < count; ++i) {
        snprintf(key, sizeof key, "WeaponUIName%u", (unsigned)(i + 1));
        if (!ini.Is_Present(section, key)) continue;   // Ares's CSFText read keeps the old value then
        ini.Get_String(section, key, "", buf, sizeof buf);
        if (!names) names = weapon_names.find_or_make((AbstractTypeClass const *)&type);
        if (names->count < count) {
            char (*grown)[32] = new char[count][32];
            memset(grown, 0, sizeof(char[32]) * count);
            if (names->labels) memcpy(grown, names->labels, sizeof(char[32]) * names->count);
            delete[] names->labels;
            names->labels = grown;
            names->count = count;
        }
        snprintf(names->labels[i], 32, "%s", buf);
    }
}

void rui_type_removed(ObjectTypeClass const *type) { weapon_names.remove((AbstractTypeClass const *)type); }

// The name a Gunner vehicle shows for its current weapon (Ares: WeaponUINames[CurrentWeaponNumber] when the
// index is below the type's WeaponCount and the label is set); NULL: the game's "<weapon> <unit>".
wchar_t const *rui_weapon_ui_name(UnitClass const *unit)
{
    if (!unit || !unit->Class) return NULL;
    WeaponNames const *names = weapon_names.find((AbstractTypeClass const *)unit->Class);
    if (!names) return NULL;
    int index = unit->CurrentWeaponNumber;
    if (index < 0 || index >= names->count || index >= unit->Class->WeaponCount || !names->labels[index][0]) return NULL;
    static int told = 0;
    say(told, 6, "WeaponUIName%d of %s: %s", index + 1, unit->Class->Name(), names->labels[index]);
    return StringTable::LoadString(names->labels[index], NULL, __FILE__, __LINE__);
}
}  // namespace ares
