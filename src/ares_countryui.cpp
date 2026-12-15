// SPDX-License-Identifier: BSD-4-Clause
// Ares's country (HouseType) interface keys in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/HouseType/Body.cpp InitializeConstants, Initialize,
// LoadFromRulesFile, LoadFromINIFile, GetPowerplants; Ext/HouseType/Hooks.cpp LoadPlayerCountryString
// 0x4E38D8, PlayTaunt 0x752B70, hWnd_PopulateWithCountryNames 0x4E3A6A,
// HouseClass_AI_BaseConstructionUpdate_PickPowerplant 0x4FE782; Ext/Side/Hooks.cpp
// ProgressScreenClass_GetLoadTextColor 0x642B36, ProgressScreenClass_GetSideColor 0x642B91,
// ProgressScreenClass_UpdateSingleProgressBar 0x643BB9, ScenarioClass_PrepareMapAndUDP 0x6847B7,
// INIClass_ReadScenario_CacheSP 0x686D7F, sub_683AB0_LoadingScoreA/B 0x683C70/0x683D05),
// Copyright (c) 2008+, All Ares Contributors.
//   [Country] LoadScreenText.Color= (the [Colors] scheme of the loading screen's text; default by the
//   country's side: AlliedLoad, SovietLoad, YuriLoad or else Purple, none for a fourth side),
//   File.Taunt= (the taunt sound: the last "~" is the taunt's number, any other "~" a 0, so Mental
//   Omega's Taunts\tauam~~.wav plays Taunts\tauam03.wav for taunt 3), MenuText.Status= (the country's
//   tool tip in the skirmish and lobby country lists), ListIndex= (its place in those lists: lower
//   first, ties in [Countries] order, a negative one hidden; default 100), AI.PowerPlants= (the power
//   plants the AI builds when its base plan runs out of power: one at random among those it can
//   build), LoadingTheme= (overrides the side's).
//   [<MISSIONMD.INI scenario>] LoadScreenText.Color= the same for a campaign mission (default by the
//   mission's name: SOV* SovietLoad, YUR* YuriLoad, TUT* LightGrey, else AlliedLoad).
// Mental Omega sets all of these on its twelve countries; without them its loading text took the
// Soviets' red for every side but the Allies, the taunts and the country tool tips were the game's ten
// stock countries' by index, its countries were listed in [Countries] order, and the AI built only the
// three stock power plants.
#include "always.h"
#include <windows.h>
#undef LoadString
#include "ccini.h"
#include "_rules.h"
#include "rules.h"
#include "globals.h"
#include "side.h"
#include "house.h"
#include "houstype.h"
#include "builtype.h"
#include "building.h"
#include "scheme.h"
#include "scenario.h"
#include "session.h"
#include "stringtable.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
char const *side_loading_theme(int side);   // ares_sideui.cpp (also in ares_hooks.h)

namespace {
struct CountryUI {
    int load_text_scheme = -1;          // ColorSchemes index, -1 the game's
    char taunt[64] = "";
    char status[64] = "";
    int list_index = 100;
    char loading_theme[32] = "";
    bool plants_read = false;
    char plant_names[256] = "";
    int plants[16];
    int plant_count = 0;
};
ExtMap<AbstractTypeClass, CountryUI> exts;
char const *const stock[10] = {"Americans", "Alliance", "French", "Germans", "British", "Africans",
    "Arabs", "Confederation", "Russians", "YuriCountry"};
char const *const stock_taunt[10] = {"tauam", "tauko", "taufr", "tauge", "taubr", "tauli", "tauir",
    "taucu", "tauru", "tauyu"};
char const *const stock_status[10] = {"STT:PlayerSideAmerica", "STT:PlayerSideKorea",
    "STT:PlayerSideFrance", "STT:PlayerSideGermany", "STT:PlayerSideBritain", "STT:PlayerSideLibya",
    "STT:PlayerSideIraq", "STT:PlayerSideCuba", "STT:PlayerSideRussia", "STT:PlayerSideYuriCountry"};

int current_load_text = -1;     // SideExt::CurrentLoadTextColor
int logged = 0;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

HouseTypeClass *country_at(int country)
{
    if (country < 0 || country >= HouseTypes.Count()) return NULL;
    return HouseTypes[country];
}

CountryUI *read(HouseTypeClass *type)
{
    if (!enabled || !type || !RuleINI) return NULL;
    AbstractTypeClass const *key = (AbstractTypeClass const *)type;
    if (CountryUI *ext = exts.find(key)) return ext;
    CountryUI &ext = *exts.find_or_make(key);
    char const *id = key->Name();
    CCINIClass const *ini = RuleINI;

    int stock_index = -1;
    for (int i = 0; i < 10; ++i)
        if (!strcasecmp(id, stock[i])) stock_index = i;
    // InitializeConstants: by ID (Ares's default for any other country is America's taunts and the
    // "Unknown" text; its "%02i" pattern is written here as the "~~" one, which is what File.Taunt takes).
    snprintf(ext.taunt, sizeof ext.taunt, "taunts\\%s~~.wav", stock_taunt[stock_index >= 0 ? stock_index : 0]);
    snprintf(ext.status, sizeof ext.status, "%s", stock_index >= 0 ? stock_status[stock_index] : "GUI:Unknown");
    // Initialize: the load text colour by side.
    switch (type->Side) {
    case 0: ext.load_text_scheme = Fetch_Scheme_Index_By_Name("AlliedLoad", 1); break;
    case 1: ext.load_text_scheme = Fetch_Scheme_Index_By_Name("SovietLoad", 1); break;
    case 2:
        ext.load_text_scheme = Fetch_Scheme_Index_By_Name("YuriLoad", 1);
        if (ext.load_text_scheme == -1) ext.load_text_scheme = Fetch_Scheme_Index_By_Name("Purple", 1);
        break;
    default: break;
    }

    char buf[64];
    ini->Get_String(id, "File.Taunt", ext.taunt, ext.taunt, sizeof ext.taunt);
    ini->Get_String(id, "MenuText.Status", ext.status, ext.status, sizeof ext.status);
    if (ini->Get_String(id, "LoadScreenText.Color", "", buf, sizeof buf) > 0) {
        int idx = Fetch_Scheme_Index_By_Name(buf, 1);
        if (idx != -1) ext.load_text_scheme = idx;
        else if (logging()) fprintf(stderr, "ares: [%s] LoadScreenText.Color=%s is not a colour scheme\n", id, buf);
    }
    ext.list_index = ini->Get_Int(id, "ListIndex", ext.list_index);
    ini->Get_String(id, "LoadingTheme", "", ext.loading_theme, sizeof ext.loading_theme);
    ini->Get_String(id, "AI.PowerPlants", "", ext.plant_names, sizeof ext.plant_names);
    if (logged < 16 && logging()) {
        ++logged;
        fprintf(stderr, "ares: country %s load text scheme %d, taunt %s, status %s, list index %d, power plants %s\n",
            id, ext.load_text_scheme, ext.taunt, ext.status, ext.list_index, ext.plant_names[0] ? ext.plant_names : "(side's)");
    }
    return &ext;
}

CountryUI *read(int country) { return read(country_at(country)); }
}  // namespace

void countryui_type_removed(AbstractTypeClass const *type) { exts.remove(type); }

// New rules (a saved game loaded): read the keys again.
void countryui_reset() { exts.clear(); }

// ---- the loading screen's text colour -------------------------------------------------------------

// Read_Scenario, a match (not a campaign): the colour of the player's country (house -1: none).
void load_text_country(int country)
{
    current_load_text = -1;
    CountryUI const *ext = read(country);
    if (ext && ext->load_text_scheme != -1) current_load_text = ext->load_text_scheme;
    if (logging()) fprintf(stderr, "ares: loading screen text colour %d (country %d)\n", current_load_text, country);
}

// Read_Scenario_INI, a campaign mission: MISSIONMD.INI [<scenario>] LoadScreenText.Color.
void load_text_campaign(CCINIClass const &ini, char const *scenario)
{
    char const *def = !strncasecmp(scenario, "SOV", 3) ? "SovietLoad"
        : !strncasecmp(scenario, "YUR", 3) ? "YuriLoad"
        : !strncasecmp(scenario, "TUT", 3) ? "LightGrey" : "AlliedLoad";
    char buf[64];
    current_load_text = -1;
    ini.Get_String(scenario, "LoadScreenText.Color", def, buf, sizeof buf);
    int idx = Fetch_Scheme_Index_By_Name(buf, 1);
    if (idx != -1) current_load_text = idx;
    if (logging()) fprintf(stderr, "ares: loading screen text colour %s (%d) for %s\n", buf, current_load_text, scenario);
}

// ProgressScreenClass::Side_Scheme / Loading_Scheme: the cached colour, NULL the game's.
ColorScheme *load_text_scheme()
{
    if (!enabled || current_load_text < 0 || current_load_text >= ColorSchemes.Count()) return NULL;
    return ColorSchemes[current_load_text];
}

// ---- taunts ---------------------------------------------------------------------------------------

// FUN_00752B70: the taunt file for the country and the taunt's number; false: none (Ares: 0-9 only).
bool taunt_file(char *out, int size, int country, int number)
{
    if (number < 0 || number > 9) return false;
    CountryUI const *ext = read(country);
    if (!ext) return false;
    snprintf(out, size, "%s", ext->taunt);
    char *last = strrchr(out, '~');
    if (last) {
        *last = (char)('0' + number);
        for (char *p = out; *p; ++p)
            if (*p == '~') *p = '0';
    }
    if (logging()) fprintf(stderr, "ares: taunt %d of %s: %s\n", number, ((AbstractTypeClass const *)HouseTypes[country])->Name(), out);
    return true;
}

// ---- country lists --------------------------------------------------------------------------------

// Side_Name (the tool tip of a country in the side lists): MenuText.Status; NULL the game's.
wchar_t const *country_status_text(int country)
{
    CountryUI const *ext = read(country);
    if (!ext) return NULL;
    return StringTable::LoadString(ext->status, NULL, __FILE__, __LINE__);
}

// FUN_004E3A00: add the playable countries to a side list (its random entry already in), by ListIndex.
void fill_country_combo(void *combo)
{
    HWND item = (HWND)combo;
    int order[256];
    int n = 0;
    for (int i = 0; i < HouseTypes.Count() && n < 256; ++i) {
        HouseTypeClass *type = HouseTypes[i];
        if (!type || !type->IsMultiplay || !type->UIName || !*type->UIName) continue;
        CountryUI const *ext = read(type);
        if (!ext || ext->list_index < 0) continue;
        // insertion sort: by ListIndex, then by the country's index
        int at = n;
        while (at > 0) {
            CountryUI const *prev = read(HouseTypes[order[at - 1]]);
            if (prev->list_index > ext->list_index) { order[at] = order[at - 1]; --at; }
            else break;
        }
        order[at] = i;
        ++n;
    }
    for (int k = 0; k < n; ++k) {
        HouseTypeClass *type = HouseTypes[order[k]];
        int index = SendMessage(item, 0x4c2, 0, (LPARAM)type->UIName);
        SendMessage(item, CB_SETITEMDATA, index, type->House);
    }
}

// ---- the AI's power plant -------------------------------------------------------------------------

// HouseClass::AI_Base_Construction (the base plan needs power): one of the country's AI.PowerPlants it
// can build, at random; the first if it can build none; the game's choice without the key. Ares's
// default without the key is the side's single rules plant (GDIPowerPlant, NodRegularPower,
// ThirdPowerPlant) for sides 0-2; here the game's own pick stands then (it also weighs the Soviets'
// advanced plant).
BuildingTypeClass const *country_power_plant(HouseClass *house, BuildingTypeClass const *choice)
{
    if (!enabled || !house || !house->Class) return choice;
    CountryUI *ext = read(house->Class);
    if (!ext || !ext->plant_names[0]) return choice;
    if (!ext->plants_read) {
        ext->plants_read = true;
        char buf[256];
        snprintf(buf, sizeof buf, "%s", ext->plant_names);
        for (char *tok = strtok(buf, ", \t"); tok && ext->plant_count < 16; tok = strtok(NULL, ", \t")) {
            int found = -1;
            for (int i = 0; i < BuildingTypes.Count(); ++i)
                if (BuildingTypes[i] && !strcasecmp(BuildingTypes[i]->Name(), tok)) { found = i; break; }
            if (found >= 0) ext->plants[ext->plant_count++] = found;
            else if (logging()) fprintf(stderr, "ares: AI.PowerPlants: %s is not a building\n", tok);
        }
    }
    if (ext->plant_count == 0) return choice;

    // The game's AI prerequisite test takes the owned building objects.
    DynamicVectorClass<BuildingTypeClass const *> owned;
    for (int i = Buildings.Count() - 1; i >= 0; i--)
        owned.Add(reinterpret_cast<BuildingTypeClass const *>(Buildings[i]));

    BuildingTypeClass const *eligible[16];
    int n = 0;
    for (int i = 0; i < ext->plant_count; ++i) {
        BuildingTypeClass const *plant = BuildingTypes[ext->plants[i]];
        if (house->Can_Build(plant, false, true) == 1 && house->AI_Has_Prerequisites(plant, owned, owned.Count()))
            eligible[n++] = plant;
    }
    BuildingTypeClass const *pick;
    if (n > 0) pick = eligible[Scen->RandomNumber(0, n - 1)];
    else {
        pick = BuildingTypes[ext->plants[0]];
        if (logging()) fprintf(stderr, "ares: country %s cannot build any of its AI.PowerPlants; the first (%s)\n",
            ((AbstractTypeClass const *)house->Class)->Name(), pick->Name());
    }
    if (logged < 32 && logging()) {
        ++logged;
        fprintf(stderr, "ares: AI %s power plant %s (%d of %d eligible)\n",
            ((AbstractTypeClass const *)house->Class)->Name(), pick->Name(), n, ext->plant_count);
    }
    return pick;
}

// ---- loading music --------------------------------------------------------------------------------

namespace {
char campaign_theme[32];
bool campaign_theme_set = false;
}  // namespace

// Start_Scenario's look into the scenario file: [Basic] LoadingTheme (a campaign mission's).
void loading_theme_scenario(CCINIClass const &ini)
{
    campaign_theme_set = ini.Get_String("Basic", "LoadingTheme", "", campaign_theme, sizeof campaign_theme) > 0;
}

// Start_Scenario: the music while it loads; NULL the game's ("LOADING"). A campaign mission: its
// [Basic] LoadingTheme. A match: the first player's country's side's LoadingTheme, then the country's.
char const *loading_theme()
{
    if (!enabled) return NULL;
    char const *theme = NULL;
    if (Session.Type == GAME_NORMAL) {
        theme = campaign_theme_set ? campaign_theme : NULL;
    } else if (Session.Players.Count() > 0) {
        int country = Session.Players[0]->Player.House;
        if (HouseTypeClass *type = country_at(country)) {
            theme = side_loading_theme(type->Side);
            CountryUI const *ext = read(type);
            if (ext && ext->loading_theme[0]) theme = ext->loading_theme;
        }
    }
    campaign_theme_set = false;
    if (logging()) fprintf(stderr, "ares: loading music %s\n", theme ? theme : "(game's)");
    return theme;
}
}  // namespace ares
