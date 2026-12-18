// SPDX-License-Identifier: BSD-4-Clause
// Ares's menu settings and campaign list in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ares.UISettings.cpp Load; Misc/Interface.cpp updateMenu,
// Dialog_Show_GetTemplate 0x62267F, Dialog_Show_UpdateControls 0x6226EE,
// CampaignMenu_hDlg_PopulateCampaignList 0x52F00B, CampaignMenu_hDlg_PreHandleGeneral 0x52EC18,
// CampaignMenu_hDlg_ClickedPlay 0x52ED21; Misc/Interface.Buttons.cpp invokeClickAction, updateMenuItems,
// swapItems, parseUIAction, Frontend_WndProc_MessageBox 0x52DDBA (its message part),
// Frontend_WndProc_JustAfterAction 0x52E446 and the nine *ButtonClick hooks 0x53208D, 0x5320C2, 0x532051,
// 0x5320AE, 0x52D724, 0x52D713, 0x52D7ED, 0x52D7FB, 0x52D809; Ext/Campaign/Body.cpp Initialize,
// LoadFromINIFile, CountVisible (CampaignClass_CTOR/DTOR/LoadFromINI 0x46CC03, 0x46CF3D, 0x46CC36,
// 0x46D0B6, 0x46CD56); UI/Dialogs.cpp FetchResource 0x4A3B4B (its dialog templates),
// Game_DialogFunc_Subtext_Load/Propagate 0x60411B/0x604136; UI/RMGDialog.rc), Copyright (c) 2008+,
// All Ares Contributors.
//   UIMD.INI [UISettings] SinglePlayerButton=, WWOnlineButton=, NetworkButton=, MoviesAndCreditsButton=,
//   CampaignButton=, SkirmishButton=, SneakPeeksButton=, PlayMoviesButton=, ViewCreditsButton=: default,
//   hide (the button goes and the ones below move up), disable, message (clicking shows the string table's
//   TXT_<BUTTON>_MSG and returns to that menu), credits, sneakpeek (clicking plays the credits / the sneak
//   peek movie instead).
//   CampaignList=yes: the campaign menu lists every campaign of BATTLEMD.INI (DebugOnly=yes ones only with
//   ShowDebugCampaigns=yes) in place of the two pictures; CampaignListSize= (rows, 3-18; default 7),
//   ShowSummary= (default yes: the selected campaign's Summary= text under the list).
//   BATTLEMD.INI [<campaign>] HoverSound= (played when it is selected; ALL1/SOV1/TUT1 default to the game's
//   AlliedCampaignSelect/SovietCampaignSelect/BootCampSelect), Summary= (string table label), DebugOnly=.
//   The random map dialog gets Ares's "urban areas" check box (ares_rui_rmg.cpp) and its tool tip.
// Native port choice (risk noted in NOTES.md): Mental Omega hides SinglePlayerButton and SkirmishButton
// because its own launcher starts the games. The native port has no launcher, so a non-default action on
// those two buttons is ignored unless RA2_NATIVE_ARES_MENU_STRICT is set (every other button follows Ares).
//   CampaignList=no: the campaign menu shows up to four pictures, Campaign1..4= (the campaign each starts;
//   default ALL1, SOV1, TUT1, none), Campaign<n>.Image= (SHP; FSALG.SHP, FSSLG.SHP), .Palette= (FSALG.PAL,
//   FSSLG.PAL, FSBCLG.PAL), .Subline= (the text under it), .Tooltip= (default the subline). A campaign
//   without an image is left out; the others are laid out in up to two rows (Misc/Interface.cpp updateMenu,
//   CampaignMenu_hDlg_* 0x52EE04, 0x52EF39, 0x52F232, 0x52F191, CampaignMenu_Choose*/StaticButtonImage/
//   SetAnimationDuration 0x603A2E, 0x60378B, 0x60A90A, 0x60357E, DialogFunc_SubText_CampaignIconA/B
//   0x6041ED/0x6041F5; UI/CampaignDialog.rc's third and fourth pictures and sublines added to template 148).
#include "always.h"
#include <windows.h>
#undef LoadString
#include "ccini.h"
#include "ccfile.h"
#include "campaign.h"
#include "voc.h"
#include "stringtable.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ext_map.h"
#include "ares_hooks.h"

namespace ra2port { const void *original_resource(uintptr_t type, uintptr_t name, size_t *size); }
class PaletteClass;
void * __fastcall FileSystem_LoadWholeFileEx(char const * name, bool & allocated);
void __fastcall FUN_0072ADE0(char const * name, PaletteClass ** palette, ConvertClass ** convert);

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

enum Action { A_DEFAULT, A_MESSAGE, A_DISABLE, A_HIDE, A_CREDITS, A_SNEAKPEEK };
enum Button {
    B_SINGLEPLAYER, B_WWONLINE, B_NETWORK, B_MOVIES, B_CAMPAIGN, B_SKIRMISH, B_SNEAKPEEKS, B_PLAYMOVIES,
    B_CREDITS, B_COUNT
};
struct ButtonInfo { char const *key; char const *label; int return_menu; };
// The menu each one returns to after a message (Antares: 18 the main menu, 1 single player, 4 movies).
ButtonInfo const buttons[B_COUNT] = {
    {"SinglePlayerButton", "SINGLEPLAYERBUTTON", 18}, {"WWOnlineButton", "WWONLINEBUTTON", 18},
    {"NetworkButton", "NETWORKBUTTON", 18}, {"MoviesAndCreditsButton", "MOVIESANDCREDITSBUTTON", 18},
    {"CampaignButton", "CAMPAIGNBUTTON", 1}, {"SkirmishButton", "SKIRMISHBUTTON", 1},
    {"SneakPeeksButton", "SNEAKPEEKSBUTTON", 4}, {"PlayMoviesButton", "PLAYMOVIESBUTTON", 4},
    {"ViewCreditsButton", "VIEWCREDITSBUTTON", 4}};

struct Settings {
    Action actions[B_COUNT] = {};
    bool campaign_list = false;
    bool show_debug = false;
    bool show_summary = true;
    int list_size = -1;
} settings;

// [UISettings] Campaign1..4 (Antares Ares::UISettings::Campaigns, ReadCampaign): the pictures of the
// campaign menu when CampaignList=no. The image and palette are loaded the first time the menu needs them.
struct FourCampaign {
    char battle[0x18] = "";
    char image_name[0x20] = "";
    char palette_name[0x20] = "";
    char subline[0x20] = "";
    char tooltip[0x20] = "";
    void *image = nullptr;          // the SHP (FileSystem_LoadWholeFileEx)
    ConvertClass *convert = nullptr;
    bool valid = false;
};
FourCampaign four[4];
bool four_assets = false;
int slots[4];                       // per picture (AlliedImage, SovietImage, ThirdImage, FourthImage): campaign + 1, 0 none
bool loaded = false;

// invokeClickAction's state: the menu to go back to after the overriding action.
int next_action = -1;
int next_return = -1;
wchar_t const *next_message = NULL;

// The dialog template being shown (Dialog_Show_GetTemplate) and the campaign last selected in the list.
int last_campaign = -1;

Action parse_action(char const *value, Action def)
{
    if (!strcasecmp(value, "message")) return A_MESSAGE;
    if (!strcasecmp(value, "disable")) return A_DISABLE;
    if (!strcasecmp(value, "hide")) return A_HIDE;
    if (!strcasecmp(value, "credits")) return A_CREDITS;
    if (!strcasecmp(value, "sneakpeek")) return A_SNEAKPEEK;
    if (strcasecmp(value, "default") && logging()) fprintf(stderr, "ares: unrecognized UI action value: %s\n", value);
    return def;
}

void read_four(CCINIClass &ini, char const *section)
{
    struct Default { char const *name, *battle, *image, *palette, *subline; };
    Default const defaults[4] = {
        {"Campaign1", "ALL1", "FSALG.SHP", "FSALG.PAL", "STT:AlliedCampaignIcon"},
        {"Campaign2", "SOV1", "FSSLG.SHP", "FSSLG.PAL", "STT:SovietCampaignIcon"},
        {"Campaign3", "TUT1", "", "FSBCLG.PAL", "STT:CampaignAnimTutorial"},
        {"Campaign4", "", "", "", ""}};
    for (int i = 0; i < 4; ++i) {
        FourCampaign &c = four[i];
        Default const &d = defaults[i];
        char key[0x20];
        ini.Get_String(section, d.name, d.battle, c.battle, sizeof c.battle);
        snprintf(key, sizeof key, "%s.Image", d.name);
        ini.Get_String(section, key, d.image, c.image_name, sizeof c.image_name);
        snprintf(key, sizeof key, "%s.Palette", d.name);
        ini.Get_String(section, key, d.palette, c.palette_name, sizeof c.palette_name);
        snprintf(key, sizeof key, "%s.Subline", d.name);
        ini.Get_String(section, key, d.subline, c.subline, sizeof c.subline);
        snprintf(key, sizeof key, "%s.Tooltip", d.name);
        ini.Get_String(section, key, c.subline, c.tooltip, sizeof c.tooltip);
    }
}

// Antares reads UIMD.INI at Options_LoadFromINI (start-up); here on first use, once the mod's MIX files
// are open (as ares_uicolors.cpp).
void load()
{
    if (loaded) return;
    CCINIClass ini;
    CCFileClass file("UIMD.INI");
    if (!file.Is_Available() || !ini.Load(file, false, false)) {
        read_four(ini, "UISettings");   // the defaults, until UIMD.INI can be read
        return;
    }
    loaded = true;
    char const *section = "UISettings";
    char buf[32];
    for (int i = 0; i < B_COUNT; ++i) {
        ini.Get_String(section, buttons[i].key, "default", buf, sizeof buf);
        settings.actions[i] = parse_action(buf, settings.actions[i]);
    }
    settings.campaign_list = ini.Get_Bool(section, "CampaignList", settings.campaign_list);
    settings.show_debug = ini.Get_Bool(section, "ShowDebugCampaigns", settings.show_debug);
    settings.show_summary = ini.Get_Bool(section, "ShowSummary", settings.show_summary);
    settings.list_size = ini.Get_Int(section, "CampaignListSize", settings.list_size);
    read_four(ini, section);
    // The native port has no launcher (see the head comment).
    if (!getenv("RA2_NATIVE_ARES_MENU_STRICT")) {
        int const kept[2] = {B_SINGLEPLAYER, B_SKIRMISH};
        for (int k = 0; k < 2; ++k) {
            int b = kept[k];
            if (settings.actions[b] != A_DEFAULT && logging())
                fprintf(stderr, "ares: %s ignored in the native port (RA2_NATIVE_ARES_MENU_STRICT=1 honours it)\n",
                    buttons[b].key);
            settings.actions[b] = A_DEFAULT;
        }
    }
    if (logging()) {
        fprintf(stderr, "ares: UIMD.INI [UISettings] buttons");
        for (int i = 0; i < B_COUNT; ++i) fprintf(stderr, " %s=%d", buttons[i].key, (int)settings.actions[i]);
        fprintf(stderr, " CampaignList=%d ShowDebugCampaigns=%d ShowSummary=%d CampaignListSize=%d\n",
            settings.campaign_list ? 1 : 0, settings.show_debug ? 1 : 0, settings.show_summary ? 1 : 0,
            settings.list_size);
    }
}

// ---- campaigns (Ares CampaignExt) ---------------------------------------------------------------------
struct Campaign {
    bool debug_only = false;
    char hover_sound[32] = "";
    char summary[32] = "";
};
ExtMap<AbstractTypeClass, Campaign> campaigns;

}  // namespace
}  // namespace ares
// The native campaign glue (yr/glue/yr_mod_campaign.cpp): a mod client's LongDescription= for a campaign, or NULL.
extern "C" __attribute__((weak)) wchar_t const *yr_mod_campaign_briefing(char const *campaign);
namespace ares {
namespace {
// The summary under the list: Summary='s string table text; when the label is missing from the mod's string
// table ("MISSING:'...'", Mental Omega's MAP:DESCFATAL) or there is none (a client list's header row), the
// mod client's own briefing for it (its battle list's LongDescription=), as its client shows.
wchar_t const *summary_text(CampaignClass const *campaign, Campaign const *c)
{
    wchar_t const *text = (c && c->summary[0]) ? StringTable::LoadString(c->summary, NULL, __FILE__, __LINE__) : NULL;
    static wchar_t const missing[] = {'M', 'I', 'S', 'S', 'I', 'N', 'G', ':', 0};
    bool absent = text == NULL || text[0] == 0;
    if (!absent) {
        int i = 0;
        while (missing[i] != 0 && text[i] == missing[i]) ++i;
        absent = missing[i] == 0;
    }
    if (absent && campaign != NULL && yr_mod_campaign_briefing != NULL) {
        if (wchar_t const *briefing = yr_mod_campaign_briefing(campaign->Name())) return briefing;
    }
    return text ? text : L"";
}

bool visible(CampaignClass const *campaign)
{
    Campaign const *c = campaigns.find((AbstractTypeClass const *)campaign);
    return !c || !c->debug_only || settings.show_debug;
}

int count_visible()
{
    int n = 0;
    for (int i = 0; i < Campaigns.Count(); ++i)
        if (settings.show_debug || visible(Campaigns[i])) ++n;
    return n;
}

// ---- dialog helpers (Antares Interface::moveItem, swapItems, updateMenuItems) -------------------------
void move_item(HWND item, RECT rc, POINT offset)
{
    OffsetRect(&rc, offset.x, offset.y);
    MoveWindow(item, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, false);
}

void swap_items(HWND dialog, int first, int second)
{
    HWND a = GetDlgItem(dialog, first);
    HWND b = GetDlgItem(dialog, second);
    if (!a || !b) return;
    RECT ra, rb;
    if (GetWindowRect(a, &ra) && GetWindowRect(b, &rb)) {
        POINT pt = {0, 0};
        ScreenToClient(dialog, &pt);
        move_item(a, rb, pt);
        move_item(b, ra, pt);
    }
}

struct MenuItem { int id; Action action; };

void update_items(HWND dialog, MenuItem const *items, int count)
{
    POINT pt = {0, 0};
    ScreenToClient(dialog, &pt);
    if (count > 9) count = 9;
    RECT rects[9];
    int shown = 0;
    for (int i = 0; i < count; ++i) {
        HWND item = GetDlgItem(dialog, items[i].id);
        if (!item) continue;
        GetWindowRect(item, &rects[i]);
        if (items[i].action == A_HIDE) {
            ShowWindow(item, SW_HIDE);
        } else {
            if (items[i].action == A_DISABLE) EnableWindow(item, false);
            if (i != shown) move_item(item, rects[shown], pt);
            ++shown;
        }
    }
}

void hide(HWND dialog, int id) { if (HWND item = GetDlgItem(dialog, id)) ShowWindow(item, SW_HIDE); }
void show(HWND dialog, int id) { if (HWND item = GetDlgItem(dialog, id)) ShowWindow(item, SW_SHOW); }
void set_ltwh(HWND dialog, int id, int left, int top, int width, int height)
{
    if (HWND item = GetDlgItem(dialog, id)) MoveWindow(item, left, top, width, height, false);
}

// DialogConstants (Antares Misc/Interface.h).
enum {
    WORK_AREA_WIDTH = 632,
    MAIN_SINGLEPLAYER = 1667, MAIN_WWONLINE = 1668, MAIN_OPTIONS = 1372, MAIN_NETWORK = 1400, MAIN_MOVIES = 1670,
    MSG_TEXT = 1456,
    SP_NEWCAMPAIGN = 1672, SP_LOADSAVED = 1673, SP_SKIRMISH = 1401,
    CD_LIST = 1109, CD_LOAD = 1038, CD_SLIDER = 1295, CD_DIFFLABEL = 1822, CD_DIFFTEXT = 1648,
    CD_ALLIEDIMAGE = 1770, CD_SOVIETIMAGE = 1772, CD_THIRDIMAGE = 1771, CD_FOURTHIMAGE = 1773,
    CD_ALLIEDLABEL = 1959, CD_SOVIETLABEL = 1960,
    MC_SNEAKPEEKS = 1677, MC_PLAYMOVIES = 1678, MC_CREDITS = 1679,
    CHK_RMG_URBAN_AREAS = 5000,
};

// The campaign list's layout (Antares Interface::updateMenu, YRDialogID::CampaignMenu, CampaignList=yes).
void layout_campaign_list(HWND dialog)
{
    if (!GetDlgItem(dialog, CD_LIST)) return;
    show(dialog, CD_LIST);
    show(dialog, CD_LOAD);
    hide(dialog, CD_ALLIEDIMAGE);
    hide(dialog, CD_SOVIETIMAGE);
    hide(dialog, CD_THIRDIMAGE);
    hide(dialog, CD_FOURTHIMAGE);
    if (HWND caption = GetDlgItem(dialog, CD_ALLIEDLABEL))
        SendMessage(caption, 0x4B2, 0, (LPARAM)StringTable::LoadString("GUI:SelectCampaign", NULL, __FILE__, __LINE__));
    if (HWND load = GetDlgItem(dialog, CD_LOAD))
        SendMessage(load, 0x4B2, 0, (LPARAM)StringTable::LoadString("GUI:PlayMission", NULL, __FILE__, __LINE__));
    if (HWND summary = GetDlgItem(dialog, CD_SOVIETLABEL)) {
        SendMessage(summary, 0x4B2, 0, (LPARAM)L"");
        SetWindowLongA(summary, GWL_STYLE, SS_LEFT | WS_CHILD | WS_VISIBLE);
    }
    int size = settings.list_size;
    if (size < 0) size = 7;
    if (size < 3) size = 3;
    if (!settings.show_summary) {
        hide(dialog, CD_SOVIETLABEL);
        if (size > 18) size = 18;
    } else if (size > 14) {
        size = 14;
    }
    int const scrollbar = count_visible() <= size ? 2 : 12;
    int const initial = 40;
    int const item_height = 19;
    int const list_width = 60 * WORK_AREA_WIDTH / 100;
    int const list_left = (WORK_AREA_WIDTH - list_width) / 2;
    int const list_height = 2 + item_height * size;
    set_ltwh(dialog, CD_ALLIEDLABEL, list_left, initial, list_width, 20);
    set_ltwh(dialog, CD_LIST, list_left, initial + 30, list_width - scrollbar, list_height);
    int const slider_width = 272;
    int const slider_left = (WORK_AREA_WIDTH - slider_width) / 2;
    int const slider_top = initial + list_height + 59;
    set_ltwh(dialog, CD_SLIDER, slider_left, slider_top, slider_width, 22);
    set_ltwh(dialog, CD_DIFFLABEL, slider_left, slider_top + 26, slider_width / 2, 20);
    set_ltwh(dialog, CD_DIFFTEXT, WORK_AREA_WIDTH / 2, slider_top + 26, slider_width / 2, 20);
    set_ltwh(dialog, CD_SOVIETLABEL, list_left, slider_top + 65, list_width, 120);
    last_campaign = -1;
    if (logging()) fprintf(stderr, "ares: campaign list: %d rows, %d campaigns shown\n", size, count_visible());
}

// ---- the four-picture campaign menu (CampaignList=no; Antares Misc/Interface.cpp) ---------------------
enum { CD_THIRDLABEL = 1961, CD_FOURTHLABEL = 1962 };
int const picture_ids[4] = {CD_ALLIEDIMAGE, CD_SOVIETIMAGE, CD_THIRDIMAGE, CD_FOURTHIMAGE};

// Interface::getSlotIndex.
int slot_index(int id)
{
    for (int i = 0; i < 4; ++i)
        if (picture_ids[i] == id) return i;
    return -1;
}

// The images and palettes (Antares loads them with UIMD.INI; here once the menu first needs them, when the
// surfaces exist), the validity of each campaign, and the slots (CampaignMenu_InitializeMoreButtons:
// four campaigns in order; at most three in the order 1, 0, 2, 3, so two show as the game's two).
void four_prepare()
{
    if (four_assets) return;
    four_assets = true;
    for (int i = 0; i < 4; ++i) {
        FourCampaign &c = four[i];
        if (c.image_name[0]) {
            bool allocated = false;
            c.image = FileSystem_LoadWholeFileEx(c.image_name, allocated);
        }
        if (c.palette_name[0]) {
            PaletteClass *palette = nullptr;
            FUN_0072ADE0(c.palette_name, &palette, &c.convert);
        }
        c.valid = c.battle[0] && c.image && strcasecmp(c.battle, "no");
        if (logging())
            fprintf(stderr, "ares: Campaign%d=%s image %s%s palette %s%s: %s\n", i + 1, c.battle, c.image_name,
                c.image ? "" : " (none)", c.palette_name, c.convert ? "" : " (none)", c.valid ? "shown" : "not shown");
    }
    int const order3[4] = {1, 0, 2, 3};
    for (int i = 0; i < 4; ++i) {
        slots[i] = four[3].valid ? i + 1 : order3[i];
        if (slots[i] > 0 && !four[slots[i] - 1].valid) slots[i] = 0;
    }
}

bool four_pictures()
{
    load();
    return !settings.campaign_list;
}

// The campaign a picture starts, or NULL.
FourCampaign const *slot_campaign(int id)
{
    int slot = slot_index(id);
    if (slot < 0 || !four_pictures()) return nullptr;
    four_prepare();
    int which = slots[slot] - 1;
    return which >= 0 && four[which].battle[0] ? &four[which] : nullptr;
}

// Interface::updateMenu, CampaignList=no: the pictures in up to two rows, each with its subline under it;
// a picture without a neighbour is centred, one without a campaign moved off the dialog.
void layout_four_pictures(HWND dialog)
{
    four_prepare();
    RECT item = {125, 34, 125 + 174, 34 + 87};
    if (HWND allied = GetDlgItem(dialog, CD_ALLIEDIMAGE)) GetWindowRect(allied, &item);
    SIZE image = {(LONG)((item.right - item.left) * .8), item.bottom - item.top};
    RECT soviet = {0, 216, 0, 0};
    if (HWND s = GetDlgItem(dialog, CD_SOVIETIMAGE)) GetWindowRect(s, &soviet);
    int const row2 = soviet.top - item.top;
    if (HWND play = GetDlgItem(dialog, CD_LOAD))
        SendMessage(play, 0x4B2, 0, (LPARAM)StringTable::LoadString("GUI:PlayMission", NULL, __FILE__, __LINE__));
    POINT pt = {0, 0};
    ScreenToClient(dialog, &pt);
    RECT width_rect = item;
    OffsetRect(&width_rect, pt.x, pt.y);
    int const width = width_rect.left + width_rect.right;
    int const lefts[3] = {(width - image.cx) / 2, (width - 2 * image.cx) / 3, width - (width - 2 * image.cx) / 3 - image.cx};
    RECT rects[7];
    auto set = [&](RECT &r, int x, int y) {
        r.left = x - pt.x;
        r.top = y;
        r.right = r.left + image.cx;
        r.bottom = r.top + image.cy;
    };
    set(rects[0], lefts[0], item.top);
    set(rects[1], lefts[0], item.top + row2);
    set(rects[2], lefts[1], item.top);
    set(rects[3], lefts[2], item.top);
    set(rects[4], lefts[1], item.top + row2);
    set(rects[5], lefts[2], item.top + row2);
    set(rects[6], -image.cx, -image.cy);
    auto fill = [&](int id, int slot, int label_id) {
        if (HWND picture = GetDlgItem(dialog, id)) {
            move_item(picture, rects[slot], pt);
            ShowWindow(picture, slot < 6 ? SW_SHOW : SW_HIDE);
        }
        if (HWND label = GetDlgItem(dialog, label_id)) {
            if (slot < 6) {
                RECT rc = rects[slot];
                OffsetRect(&rc, 0, rc.bottom - rc.top);
                rc.bottom = rc.top + 20;
                int const widen = slot < 2 ? (width - rc.right + rc.left) / 2 : 15;
                rc.left -= widen;
                rc.right += widen;
                move_item(label, rc, pt);
                ShowWindow(label, SW_SHOW);
            } else {
                ShowWindow(label, SW_HIDE);
            }
        }
    };
    auto place = [&](int id, int index, int neighbour, int slot, int center, int label_id) {
        fill(id, slots[index] ? (slots[neighbour] ? slot : center) : 6, label_id);
    };
    place(CD_ALLIEDIMAGE, 0, 1, 2, 0, CD_ALLIEDLABEL);
    place(CD_SOVIETIMAGE, 1, 0, 3, 0, CD_SOVIETLABEL);
    place(CD_THIRDIMAGE, 2, 3, 4, 1, CD_THIRDLABEL);
    place(CD_FOURTHIMAGE, 3, 2, 5, 1, CD_FOURTHLABEL);
    if (logging()) fprintf(stderr, "ares: campaign pictures: slots %d %d %d %d\n", slots[0], slots[1], slots[2], slots[3]);
}

// ---- dialog templates (Antares FetchResource with UI/RMGDialog.rc) -------------------------------------
// The original template with Ares's controls appended (those it does not already have).
// A fixed buffer (the YR dialect options here cannot build the standard containers).
struct Builder {
    enum { CAPACITY = 16384 };
    unsigned char b[CAPACITY];
    size_t size = 0;
    bool overflow = false;
    void push(unsigned char v) { if (size < CAPACITY) b[size++] = v; else overflow = true; }
    void assign(unsigned char const *d, size_t n) { size = 0; for (size_t i = 0; i < n; ++i) push(d[i]); }
    void align4() { while (size % 4) push(0); }
    void u16(uint16_t v) { push(v & 0xFF); push(v >> 8); }
    void u32(uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); }
    void text(char const *s) { for (; *s; ++s) u16((unsigned char)*s); u16(0); }
    void item(uint32_t id, uint16_t atom, uint32_t style, uint32_t exstyle, int x, int y, int cx, int cy, char const *title)
    {
        align4();
        u32(0); u32(exstyle); u32(style);
        u16((uint16_t)x); u16((uint16_t)y); u16((uint16_t)cx); u16((uint16_t)cy);
        u32(id);
        u16(0xFFFF); u16(atom);
        text(title);
        u16(0);
    }
};

// Whether a DLGTEMPLATEEX already has a control with this id (walks the items).
bool template_has(unsigned char const *d, size_t size, uint32_t want)
{
    auto rd16 = [&](size_t p) -> unsigned { return p + 2 <= size ? (unsigned)(d[p] | d[p + 1] << 8) : 0u; };
    auto rd32 = [&](size_t p) -> uint32_t { return (uint32_t)rd16(p) | ((uint32_t)rd16(p + 2) << 16); };
    auto skip_sz = [&](size_t p) -> size_t {
        if (rd16(p) == 0xFFFF) return p + 4;
        while (p + 2 <= size && rd16(p)) p += 2;
        return p + 2;
    };
    if (size < 26 || rd16(2) != 0xFFFF) return false;
    unsigned count = rd16(16);
    uint32_t style = rd32(12);
    size_t p = 26;
    p = skip_sz(p); p = skip_sz(p); p = skip_sz(p);
    if (style & 0x40) { p += 6; p = skip_sz(p); }
    for (unsigned i = 0; i < count && p < size; ++i) {
        p = (p + 3) & ~(size_t)3;
        uint32_t id = rd32(p + 20);
        if (id == want) return true;
        p += 24;
        p = skip_sz(p); p = skip_sz(p);
        p += 2 + rd16(p);
    }
    return false;
}

Builder rmg;   // the random map dialog's template, built once
Builder campaign_menu;   // the campaign menu's template with the third and fourth pictures and their sublines

bool rmg_dialog()
{
    size_t size = 0;
    unsigned char const *d = (unsigned char const *)ra2port::original_resource(5, 261, &size);
    if (!d || size < 26 || d[2] != 0xFF || d[3] != 0xFF) return false;
    if (template_has(d, size, CHK_RMG_URBAN_AREAS)) return false;
    Builder &out = rmg;
    out.assign(d, size);
    // CONTROL "GUI:UrbanAreas", ARES_CHK_RMG_URBAN_AREAS, BUTTON, BS_AUTOCHECKBOX | BS_FLAT | WS_CHILD | WS_VISIBLE,
    // 177, 192, 150, 14
    out.item(CHK_RMG_URBAN_AREAS, 0x80, 0x50008003, 0, 177, 192, 150, 14, "GUI:UrbanAreas");
    unsigned count = (unsigned)(d[16] | d[17] << 8) + 1;
    out.b[16] = count & 0xFF;
    out.b[17] = count >> 8;
    return !out.overflow;
}

// UI/CampaignDialog.rc's controls the game's template 148 lacks: the third and fourth pictures (hidden, as the
// game's two: SS_BLACKFRAME, WS_EX_TRANSPARENT) and their sublines.
bool campaign_dialog()
{
    size_t size = 0;
    unsigned char const *d = (unsigned char const *)ra2port::original_resource(5, 148, &size);
    if (!d || size < 26 || d[2] != 0xFF || d[3] != 0xFF) return false;
    if (template_has(d, size, CD_THIRDIMAGE)) return false;
    Builder &out = campaign_menu;
    out.assign(d, size);
    out.item(CD_THIRDIMAGE, 0x82, 0x40000007, 0x20, 25, 34, 174, 87, "");
    out.item(CD_FOURTHIMAGE, 0x82, 0x40000007, 0x20, 225, 34, 174, 87, "");
    out.item(CD_THIRDLABEL, 0x82, 0x40000001, 0, 4, 150, 415, 13, "");
    out.item(CD_FOURTHLABEL, 0x82, 0x40000001, 0, 3, 324, 420, 13, "");
    unsigned count = (unsigned)(d[16] | d[17] << 8) + 4;
    out.b[16] = count & 0xFF;
    out.b[17] = count >> 8;
    return !out.overflow;
}
}  // namespace

// ---- buttons (the nine *ButtonClick hooks; Interface::invokeClickAction) --------------------------------
// The click on a menu button (Button order above); true if Ares's action replaced it (*result is set).
bool rui_click(int button, int *result)
{
    load();
    next_action = -1;
    next_return = -1;
    next_message = NULL;
    if (button < 0 || button >= B_COUNT || !result) return false;
    int action = -1;
    switch (settings.actions[button]) {
    case A_MESSAGE: {
        char label[0x20];
        snprintf(label, sizeof label, "TXT_%s_MSG", buttons[button].label);
        next_message = StringTable::LoadString(label, NULL, __FILE__, __LINE__);
        action = 6;
        break;
    }
    case A_SNEAKPEEK: action = 13; break;
    case A_CREDITS: action = 15; break;
    default: return false;
    }
    *result = next_action = action;
    next_return = buttons[button].return_menu;
    if (logging()) fprintf(stderr, "ares: %s click -> menu action %d (back to %d)\n", buttons[button].key, action, next_return);
    return true;
}

// Select_Game case 6 (Frontend_WndProc_MessageBox): the message to show instead of "exit?", once.
wchar_t const *rui_take_menu_message()
{
    wchar_t const *text = next_message;
    next_message = NULL;
    return text;
}

// Select_Game, the end of each pass (Frontend_WndProc_JustAfterAction): back to the menu the overridden
// button was on.
int rui_after_action(int selection)
{
    if (next_action != selection && next_return >= 0) {
        selection = next_return;
        next_return = -1;
    }
    return selection;
}

// ---- dialogs (UI::BeginDialog 0x622650, Dialog_Show_UpdateControls) -------------------------------------
void rui_update_menu(void *window, int id)
{
    load();
    HWND dialog = (HWND)window;
    if (!dialog) return;
    switch (id) {
    case 148:   // the campaign menu
        if (settings.campaign_list) layout_campaign_list(dialog);
        else layout_four_pictures(dialog);
        break;
    case 226: {   // the main menu
        MenuItem const items[] = {{MAIN_SINGLEPLAYER, settings.actions[B_SINGLEPLAYER]},
            {MAIN_WWONLINE, settings.actions[B_WWONLINE]}, {MAIN_NETWORK, settings.actions[B_NETWORK]},
            {MAIN_MOVIES, settings.actions[B_MOVIES]}, {MAIN_OPTIONS, A_DEFAULT}};
        update_items(dialog, items, 5);
        break;
    }
    case 256:   // single player: with the campaign button hidden, skirmish takes the top slot
        if (settings.actions[B_CAMPAIGN] != A_HIDE) {
            MenuItem const items[] = {{SP_NEWCAMPAIGN, settings.actions[B_CAMPAIGN]}, {SP_LOADSAVED, A_DEFAULT},
                {SP_SKIRMISH, settings.actions[B_SKIRMISH]}};
            update_items(dialog, items, 3);
        } else {
            MenuItem const items[] = {{SP_SKIRMISH, settings.actions[B_SKIRMISH]}, {SP_LOADSAVED, A_DEFAULT},
                {SP_NEWCAMPAIGN, settings.actions[B_CAMPAIGN]}};
            swap_items(dialog, SP_NEWCAMPAIGN, SP_SKIRMISH);
            update_items(dialog, items, 3);
        }
        break;
    case 257: {   // movies and credits
        MenuItem const items[] = {{MC_SNEAKPEEKS, settings.actions[B_SNEAKPEEKS]},
            {MC_PLAYMOVIES, settings.actions[B_PLAYMOVIES]}, {MC_CREDITS, settings.actions[B_CREDITS]}};
        update_items(dialog, items, 3);
        break;
    }
    case 206:   // the one-button message box: more room for the text
        if (HWND item = GetDlgItem(dialog, MSG_TEXT)) {
            POINT pt = {0, 0};
            ScreenToClient(dialog, &pt);
            RECT rc;
            GetWindowRect(item, &rc);
            rc.bottom = rc.top + 200;
            move_item(item, rc, pt);
        }
        break;
    }
}

// Fetch_Resource: Ares's own templates (the random map dialog with its urban areas box); NULL the game's.
void const *rui_dialog_template(char const *resname, char const *restype)
{
    uintptr_t name = (uintptr_t)resname, type = (uintptr_t)restype;
    if (type == 5 && name == 148) {
        static bool built = false, ok = false;
        if (!built) {
            built = true;
            ok = campaign_dialog();
            if (logging()) fprintf(stderr, "ares: campaign menu %s the third and fourth pictures\n", ok ? "with" : "without");
        }
        return ok ? campaign_menu.b : NULL;
    }
    if (type != 5 || name != 261) return NULL;
    static bool built = false, ok = false;
    if (!built) {
        built = true;
        ok = rmg_dialog();
        if (logging()) fprintf(stderr, "ares: random map dialog %s the urban areas box\n", ok ? "with" : "without");
    }
    return ok ? rmg.b : NULL;
}

// OwnerDraw::GetTooltipStringLabel: the tool tips of Ares's controls (ids from 5000).
char const *rui_control_tooltip(int id)
{
    if (id == CHK_RMG_URBAN_AREAS) return "STT:RMGUrbanAreas";
    if (id == 5002) return "STT:MultiEngineer";
    return "GUI:Debug";
}

// ---- the campaign list (Campaign_Choice_Dialog_Proc 0x52EC00) -------------------------------------------
bool rui_campaign_list()
{
    load();
    return settings.campaign_list;
}

// Its init (0x497): the visible campaigns with their index as item data, nothing selected and Play
// disabled (so the first click plays the selection sound); false: the game's own list handling.
bool rui_campaign_list_fill(void *window, void *list_window)
{
    HWND dialog = (HWND)window, list = (HWND)list_window;
    if (!rui_campaign_list()) return false;
    if (list) {
        for (int i = 0; i < Campaigns.Count(); ++i) {
            CampaignClass *campaign = Campaigns[i];
            if (!visible(campaign)) continue;
            int index = (int)SendMessage(list, 0x4CD, 0, (LPARAM)campaign->Description);
            SendMessage(list, LB_SETITEMDATA, (WPARAM)index, i);
        }
    }
    if (HWND play = GetDlgItem(dialog, CD_LOAD)) EnableWindow(play, false);
    last_campaign = -1;
    return true;
}

// WM_COMMAND: a new selection in the list plays its hover sound, shows its summary and enables Play.
void rui_campaign_command(void *window, unsigned int wparam)
{
    HWND dialog = (HWND)window;
    if (!rui_campaign_list() || LOWORD(wparam) != CD_LIST || HIWORD(wparam) != LBN_SELCHANGE) return;
    int index = (int)SendDlgItemMessage(dialog, CD_LIST, LB_GETCURSEL, 0, 0);
    int which = (int)SendDlgItemMessage(dialog, CD_LIST, LB_GETITEMDATA, (WPARAM)index, 0);
    if (which != last_campaign && which >= 0 && which < Campaigns.Count()) {
        Campaign const *c = campaigns.find((AbstractTypeClass const *)Campaigns[which]);
        char const *sound = c ? c->hover_sound : "";
        int voc = sound[0] ? VocClass::FindIndex(sound) : -1;
        if (voc > -1) VocClass::PlayGlobal(voc, 1.0f, 0x2000);
        if (HWND summary = GetDlgItem(dialog, CD_SOVIETLABEL)) {
            wchar_t const *text = summary_text(Campaigns[which], c);
            SendMessage(summary, 0x4B2, 0, (LPARAM)text);
        }
        if (logging()) fprintf(stderr, "ares: campaign %s selected (sound %s)\n", Campaigns[which]->Name(), sound[0] ? sound : "none");
        last_campaign = which;
    }
    if (HWND play = GetDlgItem(dialog, CD_LOAD)) EnableWindow(play, index >= 0);
}

// The init's end, after the game set the two picture captions (0x7A7/0x7A8) to its tool tip texts: the
// list's caption and the (empty) summary again, whichever of this and UI::BeginDialog runs last.
void rui_campaign_labels(void *window)
{
    if (!rui_campaign_list()) return;
    HWND dialog = (HWND)window;
    if (HWND caption = GetDlgItem(dialog, CD_ALLIEDLABEL))
        SendMessage(caption, 0x4B2, 0, (LPARAM)StringTable::LoadString("GUI:SelectCampaign", NULL, __FILE__, __LINE__));
    if (HWND summary = GetDlgItem(dialog, CD_SOVIETLABEL)) {
        wchar_t const *text = L"";
        if (last_campaign >= 0 && last_campaign < Campaigns.Count()) {
            Campaign const *c = campaigns.find((AbstractTypeClass const *)Campaigns[last_campaign]);
            text = summary_text(Campaigns[last_campaign], c);
        }
        SendMessage(summary, 0x4B2, 0, (LPARAM)text);
    }
}

// Play (0x40E): the campaign index of the selected row (the list holds only the visible ones).
int rui_campaign_choice(void *list_window)
{
    HWND list = (HWND)list_window;
    int index = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
    if (index < 0) return -1;
    return (int)SendMessage(list, LB_GETITEMDATA, (WPARAM)index, 0);
}

// CampaignClass::Read_INI (BATTLEMD.INI): Ares's keys.
void rui_campaign_read(CampaignClass const *campaign, CCINIClass &ini)
{
    if (!campaign) return;
    Campaign &c = *campaigns.find_or_make((AbstractTypeClass const *)campaign);
    char const *id = campaign->Name();
    if (!c.hover_sound[0]) {
        if (!strcasecmp(id, "ALL1")) strcpy(c.hover_sound, "AlliedCampaignSelect");
        else if (!strcasecmp(id, "SOV1")) strcpy(c.hover_sound, "SovietCampaignSelect");
        else if (!strcasecmp(id, "TUT1")) strcpy(c.hover_sound, "BootCampSelect");
    }
    c.debug_only = ini.Get_Bool(id, "DebugOnly", c.debug_only);
    if (ini.Is_Present(id, "HoverSound")) ini.Get_String(id, "HoverSound", "", c.hover_sound, sizeof c.hover_sound);
    if (ini.Is_Present(id, "Summary")) ini.Get_String(id, "Summary", "", c.summary, sizeof c.summary);
}

// ~CampaignClass: by pointer only (no virtual calls from a destructor).
void rui_campaign_removed(CampaignClass const *campaign) { campaigns.remove((AbstractTypeClass const *)campaign); }
// ---- the four-picture campaign menu: the game's calls (Antares Misc/Interface.cpp) ----------------------
bool rui_four_pictures() { return four_pictures(); }

// The picture slot (0-3) of a campaign menu control, -1 for any other (or with CampaignList=yes).
int rui_campaign_slot(int id) { return four_pictures() ? slot_index(id) : -1; }

// Campaign_Choice_Dialog_Proc's init (CampaignMenu_InitializeMoreButtons 0x52F191): the fourth picture
// stopped at its first frame as the game does the other three, the third and fourth told to report their
// frames to the dialog, and each shown campaign's subline under its picture.
void rui_campaign_init(void *window)
{
    if (!four_pictures()) return;
    four_prepare();
    HWND dialog = (HWND)window;
    SendDlgItemMessage(dialog, CD_FOURTHIMAGE, 0x4D5, 0, 0);
    SendDlgItemMessage(dialog, CD_FOURTHIMAGE, 0x4D4, 0, 0);
    if (HWND third = GetDlgItem(dialog, CD_THIRDIMAGE)) PostMessage(third, 0x4D7, 0, (LPARAM)dialog);
    if (HWND fourth = GetDlgItem(dialog, CD_FOURTHIMAGE)) PostMessage(fourth, 0x4D7, 0, (LPARAM)dialog);
    for (int i = 0; i < 4; ++i) {
        if (slots[i] <= 0) continue;
        if (HWND label = GetDlgItem(dialog, CD_ALLIEDLABEL + i))
            SendMessage(label, 0x4B2, 0, (LPARAM)StringTable::LoadString(four[slots[i] - 1].subline, NULL, __FILE__, __LINE__));
    }
}

// WM_NCHITTEST over a picture (CampaignMenu_hDlg_SelectHoverSound 0x52EE04): true when it is one of the
// four; a new picture with a campaign starts its animation and picks the campaign's HoverSound for the click.
bool rui_campaign_hover(void *window, int id, int *current, int *sound)
{
    if (rui_campaign_slot(id) < 0) return false;
    FourCampaign const *c = slot_campaign(id);
    if (c && id != *current) {
        int voc = -1;
        int index = CampaignClass::From_Name(c->battle);
        if (index >= 0 && index < Campaigns.Count()) {
            Campaign const *ext = campaigns.find((AbstractTypeClass const *)Campaigns[index]);
            if (ext && ext->hover_sound[0]) voc = VocClass::FindIndex(ext->hover_sound);
        }
        SendDlgItemMessage((HWND)window, id, 0x4D3, 0, 0);
        *sound = voc;
        *current = id;
        if (logging()) fprintf(stderr, "ares: campaign picture %d (%s) hovered\n", id, c->battle);
    }
    return true;
}

// WM_LBUTTONDOWN (CampaignMenu_hDlg_ImageMouseDown 0x52EF39): a picture with a campaign takes the click.
bool rui_campaign_clickable(int id) { return slot_campaign(id) != nullptr; }

// WM_LBUTTONUP on the pressed picture (CampaignMenu_hDlg_StartCampaign 0x52F232): the campaign it starts.
char const *rui_campaign_battle(int id)
{
    FourCampaign const *c = slot_campaign(id);
    if (c && logging()) fprintf(stderr, "ares: campaign picture %d starts %s\n", id, c->battle);
    return c ? c->battle : nullptr;
}

// OwnerDraw: a picture's shape (CampaignMenu_ChooseButtonImage 0x603A2E), palette
// (CampaignMenu_ChooseButtonPalette 0x60378B; NULL: the default drawer) and tool tip
// (DialogFunc_SubText_CampaignIconA 0x6041ED; NULL: the game's).
void *rui_campaign_image(int id)
{
    FourCampaign const *c = slot_campaign(id);
    return c ? c->image : nullptr;
}

ConvertClass *rui_campaign_palette(int id)
{
    FourCampaign const *c = slot_campaign(id);
    return c ? c->convert : nullptr;
}

char const *rui_campaign_tooltip(int id)
{
    FourCampaign const *c = slot_campaign(id);
    return c && c->tooltip[0] ? c->tooltip : nullptr;
}
}  // namespace ares
