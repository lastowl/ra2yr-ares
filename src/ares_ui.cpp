// SPDX-License-Identifier: BSD-4-Clause
// Ares's player colour list in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ares.UISettings.cpp UISettings::Load's [Colors] part, read from UIMD.INI at
// Options_LoadFromINI 0x5FACDF; Misc/Interface.PlayerColors.cpp Game_InitDropdownColors 0x4E43C0,
// SessionClass_GetPlayerColorScheme 0x69A310, GameSetup_GetColorTooltip 0x4E42A0,
// hWnd_PopulateWithColors 0x4E46BB, hWnd_SetPlayerColor_A/B 0x4E4A41/0x4E4B47,
// hWnd_GetSlotColorIndex 0x4E4556, hWnd_IsAvailableColor 0x4E4580, hWnd_UpdatePlayerColors_A/B
// 0x4E4C9D/0x4E4D67, Game_ProcessRandomPlayers_ObserverColor 0x69B97D, the random colour picks
// 0x69B949/0x69BA13/0x69B69B/0x69B7FF), Copyright (c) 2008+, All Ares Contributors.
//   UIMD.INI [Colors] Count= (8 to 16: how many colours the menus offer), Slot<n>.ColorScheme= (the
//   [Colors] scheme in rules a player of that colour gets), Slot<n>.DisplayColor=R,G,B (the swatch in
//   the colour list), Slot<n>.Tooltip= (its tool tip label), and the same three for Observer.
// The game has eight colours, fixed: Mental Omega's UIMD.INI (in EXPANDMO99.MIX) asks for 14, with
// its own schemes (Slot1 Teal, Slot2 Red, Slot3 LightBlue ... Slot13 Sky), so without this its
// players got the game's eight schemes, which Mental Omega's [Colors] redefines (Gold is yellow, but
// the game's "Gold" swatch picked it, and so on) and only eight of them.
// The colour index the menus and the session keep is 0 .. Count-1 for the colours, Count for the
// observer (the game: 0-7 and 8), -2 random.
#include "always.h"
#include <windows.h>
#undef LoadString
#include "ccini.h"
#include "ccfile.h"
#include "scheme.h"
#include "rgb.h"
#include "stringtable.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

// The game's own (gdlgsupp.cpp): the combo box id of a player slot's colour list -> the slot, and the
// pass that refreshes every slot's colour list after a change.
int __fastcall FUN_004E4230(int id);
void __fastcall FUN_004E4820(HWND dialog);
// The game's colour swatches for its eight colours and the observer (index 8).
extern int DAT_008316A8[9];

namespace ares {
namespace {
enum { MAX_COLORS = 16 };

struct ColorSlot {
    int rgb;              // COLORREF-style R | G << 8 | B << 16, as the swatch message wants
    int owner;            // the player slot (0-7) that has this colour, -1 free
    int scheme_index;     // ColorSchemes index of the scheme, -1 not looked up yet
    char scheme[32];
    char tooltip[32];
};

// [0] the observer, [1 .. count] the colours (Ares's UISettings::Colors).
ColorSlot slots[MAX_COLORS + 1];
int count = 8;
bool loaded = false;
bool logged = false;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

void read_slot(CCINIClass const *ini, char const *name, ColorSlot &slot, int rgb, char const *tooltip, char const *scheme)
{
    char key[32];
    snprintf(key, sizeof key, "%s.Tooltip", name);
    if (ini) ini->Get_String("Colors", key, tooltip, slot.tooltip, sizeof slot.tooltip);
    else snprintf(slot.tooltip, sizeof slot.tooltip, "%s", tooltip);
    snprintf(key, sizeof key, "%s.ColorScheme", name);
    if (ini) ini->Get_String("Colors", key, scheme, slot.scheme, sizeof slot.scheme);
    else snprintf(slot.scheme, sizeof slot.scheme, "%s", scheme);
    snprintf(key, sizeof key, "%s.DisplayColor", name);
    RGBClass def((unsigned char)(rgb & 0xFF), (unsigned char)((rgb >> 8) & 0xFF), (unsigned char)((rgb >> 16) & 0xFF));
    RGBClass c = ini ? ini->Get_RGBClass("Colors", key, def) : def;
    slot.rgb = c.Get_Red() | (c.Get_Green() << 8) | (c.Get_Blue() << 16);
    slot.scheme_index = -1;
    slot.owner = -1;
}

// Ares reads the list once at start-up; here on first use, once UIMD.INI can be found (the menus come
// after the mod's MIX files are open). Without the file the game's eight colours stand.
void load()
{
    if (loaded) return;
    CCINIClass ini;
    CCFileClass file("UIMD.INI");
    bool have = file.Is_Available() && ini.Load(file, false, false);
    CCINIClass const *src = have ? &ini : NULL;
    int n = src ? src->Get_Int("Colors", "Count", 8) : 8;
    count = n < 8 ? 8 : n > MAX_COLORS ? MAX_COLORS : n;
    int const *def = DAT_008316A8;
    read_slot(src, "Observer", slots[0], def[8], "STT:PlayerColorObserver", "LightGrey");
    read_slot(src, "Slot1", slots[1], def[0], "STT:PlayerColorGold", "Gold");
    read_slot(src, "Slot2", slots[2], def[1], "STT:PlayerColorRed", "DarkRed");
    read_slot(src, "Slot3", slots[3], def[2], "STT:PlayerColorBlue", "DarkBlue");
    read_slot(src, "Slot4", slots[4], def[3], "STT:PlayerColorGreen", "DarkGreen");
    read_slot(src, "Slot5", slots[5], def[4], "STT:PlayerColorOrange", "Orange");
    read_slot(src, "Slot6", slots[6], def[5], "STT:PlayerColorSkyBlue", "DarkSky");
    read_slot(src, "Slot7", slots[7], def[6], "STT:PlayerColorPurple", "Purple");
    read_slot(src, "Slot8", slots[8], def[7], "STT:PlayerColorPink", "Magenta");
    read_slot(src, "Slot9", slots[9], 0xEF5D94, "STT:PlayerColorLilac", "NeonBlue");
    read_slot(src, "Slot10", slots[10], 0xE7FF73, "STT:PlayerColorLightBlue", "LightBlue");
    read_slot(src, "Slot11", slots[11], 0x63EFFF, "STT:PlayerColorLime", "Yellow");
    read_slot(src, "Slot12", slots[12], 0x5AC308, "STT:PlayerColorTeal", "Green");
    read_slot(src, "Slot13", slots[13], 0x0055BD, "STT:PlayerColorBrown", "Red");
    read_slot(src, "Slot14", slots[14], 0x808080, "STT:PlayerColorCharcoal", "Grey");
    for (int i = 15; i <= MAX_COLORS; ++i) {
        char key[16];
        snprintf(key, sizeof key, "Slot%d", i);
        read_slot(src, key, slots[i], 0xFFFFFF, "NOSTR:", "LightGrey");
    }
    // Look again next time if the file was not there yet (the defaults are used meanwhile).
    loaded = have;
    if (have && logging()) {
        fprintf(stderr, "ares: UIMD.INI [Colors] Count=%d:", count);
        for (int i = 1; i <= count; ++i) fprintf(stderr, " %s", slots[i].scheme);
        fprintf(stderr, "\n");
    }
}

// The slot of a colour index: the observer for -2 or Count, else colour i is slot i+1 (Ares's
// SessionClass_GetPlayerColorScheme; a negative index other than -2 reaches slot idx+1 as there).
ColorSlot *slot_of(int idx)
{
    load();
    if (idx == -2 || idx == count) return &slots[0];
    if (idx < count && idx + 1 >= 0) return &slots[idx + 1];
    return NULL;
}
}  // namespace

int color_count()
{
    load();
    return count;
}

// Init_Color_Entries: every colour free again.
void colors_reset()
{
    load();
    for (int i = 0; i <= count; ++i) slots[i].owner = -1;
}

// SessionClass::Color_Index_To_Scheme: the ColorSchemes index for a colour index. Ares looks the scheme
// up by name (the one-shade copy) and answers the one after it, as the game's table does (each [Colors]
// entry is made twice, the house colour copy second). An unknown scheme gets 4, as in Ares.
int color_scheme_index(int idx)
{
    ColorSlot *slot = slot_of(idx);
    int ret = 0;
    if (slot) {
        if (slot->scheme_index == -1) {
            int found = Fetch_Scheme_Index_By_Name(slot->scheme, 1);
            if (found == -1) {
                if (logging()) fprintf(stderr, "ares: colour scheme \"%s\" not found\n", slot->scheme);
                found = 4;
            }
            // Not kept before the schemes exist (the rules not read yet).
            if (ColorSchemes.Count() > 0) slot->scheme_index = found;
            ret = found;
        } else {
            ret = slot->scheme_index;
        }
    }
    if (!logged && logging()) {
        logged = true;
        fprintf(stderr, "ares: player colour %d -> scheme %s (%d)\n", idx, slot ? slot->scheme : "?", ret + 1);
    }
    return ret + 1;
}

// FUN_004E42A0: the tool tip of a colour in the list.
wchar_t const *color_tooltip(int idx)
{
    load();
    if (idx == -2) return StringTable::LoadString("STT:PlayerColorRandom", NULL, __FILE__, __LINE__);
    if (idx <= count) {
        int index = (idx + 1) % (count + 1);
        if (index < 0) return NULL;
        return StringTable::LoadString(slots[index].tooltip, NULL, __FILE__, __LINE__);
    }
    return NULL;
}

// Combo_Color: the colour the player slot of a colour list has, -1 none.
int color_of_combo(int id)
{
    load();
    int owner = FUN_004E4230(id);
    for (int i = 0; i < count; ++i)
        if (slots[i + 1].owner == owner) return i;
    return -1;
}

// FUN_004E4580: whether a colour is taken (the game's test, on the longer list).
bool color_taken(int idx)
{
    load();
    if (idx < 0 || idx > count) return false;
    return (idx == count ? slots[0] : slots[idx + 1]).owner != -1;
}

// FUN_004E45A0: fill a player slot's colour list with every colour that is free or its own.
void fill_color_combo(void *window, int id)
{
    load();
    HWND dialog = (HWND)window;
    HWND item = GetDlgItem(dialog, id);
    bool was_hidden = !ShowWindow(item, SW_HIDE);
    SendMessage(item, CB_RESETCONTENT, 0, 0);
    SendMessage(item, 0x4dd, 0, 1);
    SendMessage(item, 0x4de, 0, 9);
    int index = SendMessage(item, 0x4c2, 0, (LPARAM)StringTable::LoadString("GUI:RandomAsSymbols", NULL, __FILE__, __LINE__));
    SendMessage(item, CB_SETITEMDATA, index, -2);
    SendMessage(item, 0x498, index, -1);
    int owner = FUN_004E4230(id);
    int selected = 0;
    for (int i = 0; i < count; ++i) {
        ColorSlot const &slot = slots[i + 1];
        bool mine = slot.owner == owner;
        if (mine || slot.owner == -1) {
            index = SendMessage(item, 0x4c2, 0, (LPARAM)"ab\0");
            SendMessage(item, 0x498, index, slot.rgb);
            SendMessage(item, CB_SETITEMDATA, index, i);
            if (mine) selected = index;
        }
    }
    SendMessage(item, CB_SETCURSEL, selected, 0);
    SendMessage(item, 0x4f1, 0, 0);
    if (!was_hidden) ShowWindow(item, SW_SHOW);
}

namespace {
void release(int id)
{
    int owned = color_of_combo(id);
    if (owned != -1) slots[owned + 1].owner = -1;
}

void take(int color, int id)
{
    if (color >= 0 && color < count) slots[color + 1].owner = FUN_004E4230(id);
}
}  // namespace

// FUN_004E49A0: select a colour in a slot's list and reserve it, then refresh every list.
void select_color(void *window, int id, int wanted)
{
    load();
    HWND dialog = (HWND)window;
    HWND item = GetDlgItem(dialog, id);
    bool was_hidden = !ShowWindow(item, SW_HIDE);
    release(id);
    int n = SendDlgItemMessage(dialog, id, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < n; ++i) {
        int data = SendDlgItemMessage(dialog, id, CB_GETITEMDATA, i, 0);
        if (data == wanted) {
            SendDlgItemMessage(dialog, id, CB_SETCURSEL, i, 0);
            if (data != -2) take(data, id);
            break;
        }
    }
    if (!was_hidden) ShowWindow(item, SW_SHOW);
    FUN_004E4820(dialog);
}

// FUN_004E4C20: the player picked a colour in a slot's list.
void color_changed(void *window, int id)
{
    load();
    HWND dialog = (HWND)window;
    release(id);
    int index = SendDlgItemMessage(dialog, id, CB_GETCURSEL, 0, 0);
    int data = SendDlgItemMessage(dialog, id, CB_GETITEMDATA, index, 0);
    if (data != -2) take(data, id);
    FUN_004E4820(dialog);
}
}  // namespace ares
