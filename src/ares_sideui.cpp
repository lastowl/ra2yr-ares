// SPDX-License-Identifier: BSD-4-Clause
// Ares's side keys for the interface, score screens and the AI in the native Yuri's Revenge
// (ares/README.md): ported from Antares (vendor/antares/src/Ext/Side/Body.cpp Initialize,
// LoadFromINIFile and the Get* defaults; Ext/Side/Hooks.cpp TActionClass_Execute_MessageColor
// 0x6DE0D3, Game_InitializeToolTipColor 0x72F440, Game_LoadCampaignScoreAssets 0x72D300,
// Game_LoadMultiplayerScoreAssets 0x72D730, Game_GetMultiplayerScoreScreenBar 0x5CA110,
// Global_DrawScoreScreen_ScoreTheme 0x5C9B75, ScoreDialog_Handle_ScoreThemeA/B 0x6C922C/0x6C935C,
// sub_683AB0_LoadingScoreA/B 0x683C70/0x683D05, InfantryClass_GetDisguise_Disguise 0x52267D,
// Sides_Disguise 0x5227A3/0x6F422F, HouseClass_BaseDefenses 0x507BCA/0x507DBA/0x507FAA;
// Ext/House/Hooks.BasePlan.cpp's base defence count 0x505CD0 (HouseClass_GenerateAIBuildList);
// Ext/Techno/Hooks.Crew.cpp BuildingClass_GetCrewCount 0x451330 and TechnoClass_GetCrew 0x707D20's
// side crew), Copyright (c) 2008+, All Ares Contributors.
//   [<Side>] MessageTextColor= (the [Colors] scheme of trigger text messages), ToolTipColor=R,G,B,
//   LoadingTheme= (the music while a match loads; a country's LoadingTheme= overrides its side's),
//   MultiplayerScore.WinTheme= / LoseTheme=, CampaignScore.UnderParTheme= / OverParTheme=,
//   MultiplayerScore.Background= / Palette= / Bars= ("~~" is the bar's number, 01-10),
//   CampaignScore.Background= / Transition= / Animation= / Palette=, SurvivorDivisor=, DefaultDisguise=,
//   Crew=, AI.BaseDefenses=, AI.BaseDefenseCounts= (per AI difficulty).
// The game hard-codes three sides for all of these (Allies, Soviets, anything else Yuri's); Mental
// Omega's Foehn ([FourthSide]) sets nearly all of them, and all four sides set their score music,
// their loading music and their message colour.
// Defaults are Ares's: by the side's name for the colours, by its index (0, 1, 2) for the rest, and a
// fourth or later side without the key gets the Allies' rules value where the game gave Yuri's (Ares's
// "Ares < 0.5 does this" defaults).
#include "always.h"
#include "ccini.h"
#include "_rules.h"
#include "rules.h"
#include "globals.h"
#include "side.h"
#include "house.h"
#include "houstype.h"
#include "infatype.h"
#include "builtype.h"
#include "building.h"
#include "scheme.h"
#include "scenario.h"
#include "session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "rgb.h"
#include "ares_hooks.h"

namespace ares {
namespace {
enum { SIDES_MAX = 32, NAME = 32 };

struct SideUI {
    bool read;
    int message_scheme;             // ColorSchemes index, -1 none
    unsigned char tooltip[3];
    char loading_theme[NAME];       // "" none
    char mp_win[NAME], mp_lose[NAME], sp_under[NAME], sp_over[NAME];
    char mp_background[NAME], mp_palette[NAME], mp_bars[NAME];
    char sp_background[NAME], sp_transition[NAME], sp_animation[NAME], sp_palette[NAME];
    bool has_divisor; int divisor;
    char disguise[NAME];            // "" the default
    char crew[NAME];
    bool has_defenses; bool defenses_made; char defense_names[256]; TypeList<BuildingTypeClass const *> defenses;
    bool has_counts; TypeList<int> counts;
};
SideUI by_side[SIDES_MAX];
int ui_logged = 0;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }
void log_once(char const *what, char const *side, char const *value)
{
    if (ui_logged < 24 && logging()) {
        ++ui_logged;
        fprintf(stderr, "ares: side %s %s %s\n", side, what, value);
    }
}

BuildingTypeClass const *building_named(char const *name)
{
    for (int i = 0; i < BuildingTypes.Count(); ++i)
        if (BuildingTypes[i] && !strcasecmp(BuildingTypes[i]->Name(), name)) return BuildingTypes[i];
    return NULL;
}

InfantryTypeClass const *infantry_called(char const *name)
{
    if (!name[0]) return NULL;
    for (int i = 0; i < InfantryTypes.Count(); ++i)
        if (InfantryTypes[i] && !strcasecmp(InfantryTypes[i]->Name(), name)) return InfantryTypes[i];
    return NULL;
}

void read_string(CCINIClass const *ini, char const *section, char const *key, char *buf)
{
    char tmp[NAME];
    if (ini->Get_String(section, key, "", tmp, sizeof tmp) > 0) snprintf(buf, NAME, "%s", tmp);
}

SideUI *side_ui(int side)
{
    if (!enabled || side < 0 || side >= SIDES_MAX || side >= Sides.Count() || !Sides[side] || !RuleINI) return NULL;
    SideUI &s = by_side[side];
    if (s.read) return &s;
    s.read = true;
    char const *name = Sides[side]->Name();
    CCINIClass const *ini = RuleINI;

    // Initialize: by name (the Soviets are "Nod", Yuri "ThirdSide").
    bool nod = !strcasecmp(name, "Nod"), third = !strcasecmp(name, "ThirdSide");
    s.message_scheme = nod ? 11 : third ? 25 : 21;
    if (nod || third) { s.tooltip[0] = 255; s.tooltip[1] = 255; s.tooltip[2] = 0; }
    else { s.tooltip[0] = 164; s.tooltip[1] = 210; s.tooltip[2] = 255; }
    // By index: the score screen files.
    char const *const *files;
    static char const *const allied[7] = {"ASCRBKMD.SHP", "ASCRTMD.SHP", "ASCRAMD.SHP", "ASCORE.PAL", "MPASCRNL.SHP", "mpascrnlbar~~.pcx", "MPASCRN.PAL"};
    static char const *const soviet[7] = {"SSCRBKMD.SHP", "SSCRTMD.SHP", "SSCRAMD.SHP", "SSCORE.PAL", "MPSSCRNL.SHP", "mpsscrnlbar~~.pcx", "MPSSCRN.PAL"};
    static char const *const yuri[7] = {"SYCRBKMD.SHP", "SYCRTMD.SHP", "SYCRAMD.SHP", "YSCORE.PAL", "MPYSCRNL.SHP", "mpyscrnlbar~~.pcx", "MPYSCRN.PAL"};
    files = side == 0 ? allied : side == 1 ? soviet : yuri;
    snprintf(s.sp_background, NAME, "%s", files[0]);
    snprintf(s.sp_transition, NAME, "%s", files[1]);
    snprintf(s.sp_animation, NAME, "%s", files[2]);
    snprintf(s.sp_palette, NAME, "%s", files[3]);
    snprintf(s.mp_background, NAME, "%s", files[4]);
    snprintf(s.mp_bars, NAME, "%s", files[5]);
    snprintf(s.mp_palette, NAME, "%s", files[6]);
    strcpy(s.mp_win, "SCORE"); strcpy(s.mp_lose, "SCORE");
    strcpy(s.sp_under, "SCORE"); strcpy(s.sp_over, "SCORE");
    s.loading_theme[0] = '\0';

    // LoadFromINIFile: the rules, then the game mode's INI over them (as SideClass::Read_INI reads both).
    s.has_divisor = false; s.has_defenses = false; s.has_counts = false; s.divisor = 0;
    s.disguise[0] = '\0'; s.crew[0] = '\0'; s.defense_names[0] = '\0';
    s.defenses_made = false;
    CCINIClass const *inis[2] = {RuleINI, mode_rules_ini()};
    for (int pass = 0; pass < 2; ++pass) {
    ini = inis[pass];
    if (!ini) continue;
    char buf[128];
    if (ini->Get_String(name, "MessageTextColor", "", buf, sizeof buf) > 0) {
        int idx = Fetch_Scheme_Index_By_Name(buf, 1);
        if (idx != -1) s.message_scheme = idx;
        else if (logging()) fprintf(stderr, "ares: [%s] MessageTextColor=%s is not a colour scheme\n", name, buf);
    }
    if (ini->Is_Present(name, "ToolTipColor")) {
        RGBClass c = ini->Get_RGBClass(name, "ToolTipColor", RGBClass(s.tooltip[0], s.tooltip[1], s.tooltip[2]));
        s.tooltip[0] = (unsigned char)c.Get_Red(); s.tooltip[1] = (unsigned char)c.Get_Green(); s.tooltip[2] = (unsigned char)c.Get_Blue();
    }
    read_string(ini, name, "LoadingTheme", s.loading_theme);
    read_string(ini, name, "CampaignScore.Background", s.sp_background);
    read_string(ini, name, "CampaignScore.Transition", s.sp_transition);
    read_string(ini, name, "CampaignScore.Animation", s.sp_animation);
    read_string(ini, name, "CampaignScore.Palette", s.sp_palette);
    read_string(ini, name, "MultiplayerScore.Background", s.mp_background);
    read_string(ini, name, "MultiplayerScore.Palette", s.mp_palette);
    read_string(ini, name, "MultiplayerScore.Bars", s.mp_bars);
    read_string(ini, name, "CampaignScore.UnderParTheme", s.sp_under);
    read_string(ini, name, "CampaignScore.OverParTheme", s.sp_over);
    read_string(ini, name, "MultiplayerScore.WinTheme", s.mp_win);
    read_string(ini, name, "MultiplayerScore.LoseTheme", s.mp_lose);
    if (ini->Is_Present(name, "SurvivorDivisor")) {
        s.has_divisor = true;
        s.divisor = ini->Get_Int(name, "SurvivorDivisor", 0);
    }
    read_string(ini, name, "DefaultDisguise", s.disguise);
    read_string(ini, name, "Crew", s.crew);

    // NullableVector: set (even to an empty list) only when the key is there.
    // The buildings are looked up when the AI first asks (the types may not exist yet when this is read).
    if (ini->Is_Present(name, "AI.BaseDefenses")) {
        s.has_defenses = true;
        ini->Get_String(name, "AI.BaseDefenses", "", s.defense_names, sizeof s.defense_names);
    }
    if (ini->Is_Present(name, "AI.BaseDefenseCounts")) {
        s.has_counts = true;
        s.counts = ini->Get_IntList(name, "AI.BaseDefenseCounts", s.counts);
    }
    }

    if (logging()) {
        fprintf(stderr, "ares: side %s message scheme %d, tool tips %d,%d,%d, score music %s/%s, %s/%s, loading %s\n",
            name, s.message_scheme, s.tooltip[0], s.tooltip[1], s.tooltip[2], s.mp_win, s.mp_lose, s.sp_under, s.sp_over,
            s.loading_theme[0] ? s.loading_theme : "(game's)");
    }
    return &s;
}
}  // namespace

// Drop what was read (new rules: after a saved game is loaded, or a new scenario's rules).
void sideui_reset()
{
    for (int i = 0; i < SIDES_MAX; ++i) {
        by_side[i].read = false;
        by_side[i].defenses.Clear();
        by_side[i].counts.Clear();
    }
}

// TAction text messages: the ColorSchemes index for the player's side, -1 the game's.
int side_message_scheme(int side)
{
    SideUI const *s = side_ui(side);
    if (!s || s->message_scheme < 0 || s->message_scheme >= ColorSchemes.Count()) return -1;
    return s->message_scheme;
}

// FUN_0072F440 (Prep_For_Side): the sidebar tool tip colour of the side; false the game's.
bool side_tooltip_color(int side, unsigned char *rgb)
{
    SideUI const *s = side_ui(side);
    if (!s) return false;
    rgb[0] = s->tooltip[0]; rgb[1] = s->tooltip[1]; rgb[2] = s->tooltip[2];
    return true;
}

// Score screens. kind: 0 campaign background, 1 transition, 2 animation, 3 campaign palette,
// 4 multiplayer background, 5 multiplayer palette. NULL: the game's.
char const *side_score_file(int side, int kind)
{
    SideUI const *s = side_ui(side);
    if (!s) return NULL;
    switch (kind) {
    case 0: return s->sp_background;
    case 1: return s->sp_transition;
    case 2: return s->sp_animation;
    case 3: return s->sp_palette;
    case 4: return s->mp_background;
    case 5: return s->mp_palette;
    }
    return NULL;
}

// FUN_005CA110: the multiplayer score bar file for bar index (0-9): "~~" is index+1 as two digits.
char const *side_score_bar(int side, int index)
{
    static char name[NAME];
    SideUI const *s = side_ui(side);
    if (!s) return NULL;
    int i = 0;
    for (; s->mp_bars[i] && i < NAME - 1; ++i) name[i] = (char)tolower((unsigned char)s->mp_bars[i]);
    name[i] = '\0';
    if (char *marker = strstr(name, "~~")) {
        char number[4];
        snprintf(number, sizeof number, "%02u", (unsigned)(index + 1) % 100u);
        marker[0] = number[0];
        marker[1] = number[1];
    }
    return name;
}

// The multiplayer score music: the side's win or lose theme (the game: "SCORE").
char const *side_mp_score_theme(int side, bool lost)
{
    SideUI const *s = side_ui(side);
    if (!s) return "SCORE";
    log_once("score music", Sides[side]->Name(), lost ? s->mp_lose : s->mp_win);
    return lost ? s->mp_lose : s->mp_win;
}

// The multiplayer score screen's music (Global_DrawScoreScreen_ScoreTheme): the player's side's win or
// lose theme; an observer keeps the game's.
char const *mp_score_theme()
{
    if (!enabled || !PlayerPtr) return "SCORE";
    bool observer = (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) && Session.Players.Count() > 0
        && Session.Players[0]->Slot.SpectatorFlag == -1;
    if (observer) return "SCORE";
    return side_mp_score_theme(Scen->PlayerSideIndex, PlayerPtr->IsDefeated);
}

// The campaign score music: over or under par.
char const *side_sp_score_theme(int side, bool over_par)
{
    SideUI const *s = side_ui(side);
    if (!s) return "SCORE";
    return over_par ? s->sp_over : s->sp_under;
}

// The side's LoadingTheme=, NULL none.
char const *side_loading_theme(int side)
{
    SideUI const *s = side_ui(side);
    return s && s->loading_theme[0] ? s->loading_theme : NULL;
}

// BuildingClass::How_Many_Survivors: the side's SurvivorDivisor (default: the rules' for 0-2, the
// Allies' for any other side; a house with no side 0, no survivors).
int side_survivor_divisor(int side)
{
    SideUI const *s = side_ui(side);
    if (!s) return 0;
    if (s->has_divisor) return s->divisor;
    return side == 1 ? Rule->SovietSurvivorDivisor : side == 2 ? Rule->ThirdSurvivorDivisor : Rule->AlliedSurvivorDivisor;
}

// TechnoClass::Crew_Type: the side's Crew (default the rules' side crew; a side past the third the
// Allies'; no side: the technician).
InfantryTypeClass const *side_crew(int side)
{
    SideUI const *s = side_ui(side);
    if (!s) return Rule->Technician;
    if (InfantryTypeClass const *t = infantry_called(s->crew)) return t;
    return side == 1 ? Rule->SovietCrew : side == 2 ? Rule->ThirdCrew : Rule->AlliedCrew;
}

// The disguise of a disguised infantry with none of its own, and a PermaDisguise unit's: the side's
// DefaultDisguise (default the rules' side disguise, a fourth side the Allies'; no side: Yuri's).
InfantryTypeClass const *side_disguise(int side)
{
    SideUI const *s = side_ui(side);
    if (!s) return Rule->ThirdDisguise;
    if (InfantryTypeClass const *t = infantry_called(s->disguise)) {
        log_once("default disguise", Sides[side]->Name(), s->disguise);
        return t;
    }
    return side == 1 ? Rule->SovietDisguise : side == 2 ? Rule->ThirdDisguise : Rule->AlliedDisguise;
}

// The AI's base defence picks (anti-air, anti-armour, anti-infantry): the side's AI.BaseDefenses.
// NULL: the game's list (Ares off, or no such side).
TypeList<BuildingTypeClass const *> *side_base_defenses(int side)
{
    SideUI *s = side_ui(side);
    if (!s) return NULL;
    if (s->has_defenses) {
        if (!s->defenses_made) {
            s->defenses_made = true;
            s->defenses.Clear();
            char buf[256];
            snprintf(buf, sizeof buf, "%s", s->defense_names);
            for (char *tok = strtok(buf, ", \t"); tok; tok = strtok(NULL, ", \t")) {
                BuildingTypeClass const *b = building_named(tok);
                if (b) s->defenses.Add(b);
                else if (logging()) fprintf(stderr, "ares: [%s] AI.BaseDefenses: %s is not a building\n", Sides[side]->Name(), tok);
            }
            if (logging()) fprintf(stderr, "ares: side %s AI.BaseDefenses has %d buildings\n", Sides[side]->Name(), s->defenses.Count());
        }
        return &s->defenses;
    }
    return side == 1 ? &Rule->SovietBaseDefenses : side == 2 ? &Rule->ThirdBaseDefenses : &Rule->AlliedBaseDefenses;
}

// The AI base plan's number of defences for the difficulty; fallback when the list is too short.
int side_base_defense_count(int side, int difficulty, int fallback)
{
    SideUI const *s = side_ui(side);
    if (!s) return fallback;
    TypeList<int> const &list = s->has_counts ? s->counts
        : side == 1 ? Rule->SovietBaseDefenseCounts : side == 2 ? Rule->ThirdBaseDefenseCounts : Rule->AlliedBaseDefenseCounts;
    if (difficulty >= 0 && difficulty < list.Count()) return list[difficulty];
    if (logging()) fprintf(stderr, "ares: side %s AI.BaseDefenseCounts has %d items, difficulty %d asked\n", Sides[side]->Name(), list.Count(), difficulty);
    return fallback;
}
}  // namespace ares
