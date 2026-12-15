// SPDX-License-Identifier: BSD-4-Clause
// Ares's menu colours and quick exit in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ares.UISettings.cpp UISettings::Load's [UISettings] Color.* and
// QuickExit part, read from UIMD.INI at Options_LoadFromINI 0x5FACDF; Misc/Interface.UIColors.cpp
// Ownerdraw_PostProcessColors 0x60FAD7 and the Handle_*_Messages_* hooks; Misc/Interface.Buttons.cpp
// Frontend_WndProc_MessageBox 0x52DDBA), Copyright (c) 2008+, All Ares Contributors.
//   UIMD.INI [UISettings] Color.Text= (R,G,B: the text of every owner-drawn menu control), and per
//   control Color.Button.Text, Color.Radio.Text, Color.Checkbox.Text, Color.Label.Text,
//   Color.List.Text, Color.Combobox.Text, Color.Groupbox.Text, Color.Slider.Text, Color.Edit.Text
//   (each defaults to Color.Text); Color.Observer.Text, Color.Caret, Color.Selection (with
//   Color.Combobox.Selection / Color.List.Selection), Color.Observer.Selection, Color.Border1,
//   Color.Border2, Color.Disabled (with Color.Label/Combobox/Slider/Checkbox/List.Disabled),
//   Color.Button.Disabled, Color.Observer.Disabled;
//   QuickExit=yes: leaving from the main menu does not ask "are you sure".
// Mental Omega's UIMD.INI (in EXPANDMO99.MIX) sets the texts to 233,233,233 (light grey in place of
// the game's yellow), the borders to 123,123,123, disabled to 143,143,143, the selection to
// 123,32,123 (purple in place of red), and QuickExit=yes.
// Colours are COLORREF-style R | G << 8 | B << 16, as the owner-draw globals keep them.
#include "always.h"
#include "ccini.h"
#include "ccfile.h"
#include "rgb.h"
#include <stdio.h>
#include <stdlib.h>
#include "ares_hooks.h"

// The owner-draw colours OwnerDraw::Initialize (0x600560) sets (ownrdraw.cpp), by their YR
// addresses as Antares writes them: PrimaryTextColor 0xAC18A4, CaretColor 0xAC184C,
// ListSelectionFillColor 0xAC4604, BevelLightColor 0xAC1B98, BevelShadowColor 0xAC1B94,
// AltDisabledTextColor 0xAC1AF8, AltComboTextColor 0xAC1CB0, AltSelectionFillColor 0xAC4880,
// DisabledTextColor 0xAC1CB4 (yr/data/globals.tsv).
namespace OwnerDraw {
extern int PrimaryTextColor;
extern int CaretColor;
extern int ListSelectionFillColor;
extern int BevelLightColor;
extern int BevelShadowColor;
extern int AltDisabledTextColor;
extern int AltComboTextColor;
extern int AltSelectionFillColor;
extern int DisabledTextColor;
}

namespace ares {
namespace {
int colors[UIC_COUNT];
bool quick_exit = false;
bool loaded = false;
bool set_defaults = false;
int applied_logs = 0;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

// Ares's ParseColorInt: an R,G,B key, else the default.
int read_color(CCINIClass const *ini, char const *key, int def)
{
    if (!ini) return def;
    RGBClass d((unsigned char)(def & 0xFF), (unsigned char)((def >> 8) & 0xFF), (unsigned char)((def >> 16) & 0xFF));
    RGBClass c = ini->Get_RGBClass("UISettings", key, d);
    return c.Get_Red() | (c.Get_Green() << 8) | (c.Get_Blue() << 16);
}

void read_all(CCINIClass const *ini)
{
    int *c = colors;
    c[UIC_TEXT] = read_color(ini, "Color.Text", 0xFFFF);
    c[UIC_TEXT_BUTTON] = read_color(ini, "Color.Button.Text", c[UIC_TEXT]);
    c[UIC_TEXT_RADIO] = read_color(ini, "Color.Radio.Text", c[UIC_TEXT]);
    c[UIC_TEXT_CHECKBOX] = read_color(ini, "Color.Checkbox.Text", c[UIC_TEXT]);
    c[UIC_TEXT_LABEL] = read_color(ini, "Color.Label.Text", c[UIC_TEXT]);
    c[UIC_TEXT_LIST] = read_color(ini, "Color.List.Text", c[UIC_TEXT]);
    c[UIC_TEXT_COMBOBOX] = read_color(ini, "Color.Combobox.Text", c[UIC_TEXT]);
    c[UIC_TEXT_GROUPBOX] = read_color(ini, "Color.Groupbox.Text", c[UIC_TEXT]);
    c[UIC_TEXT_SLIDER] = read_color(ini, "Color.Slider.Text", c[UIC_TEXT]);
    c[UIC_TEXT_EDIT] = read_color(ini, "Color.Edit.Text", c[UIC_TEXT]);
    c[UIC_TEXT_OBSERVER] = read_color(ini, "Color.Observer.Text", 0xEEEEEE);
    c[UIC_CARET] = read_color(ini, "Color.Caret", 0xFFFF);
    c[UIC_SELECTION] = read_color(ini, "Color.Selection", 0xFF);
    c[UIC_SELECTION_COMBOBOX] = read_color(ini, "Color.Combobox.Selection", c[UIC_SELECTION]);
    c[UIC_SELECTION_LIST] = read_color(ini, "Color.List.Selection", c[UIC_SELECTION]);
    c[UIC_SELECTION_OBSERVER] = read_color(ini, "Color.Observer.Selection", 0x626262);
    c[UIC_BORDER1] = read_color(ini, "Color.Border1", 0xC5BEA7);
    c[UIC_BORDER2] = read_color(ini, "Color.Border2", 0x807A68);
    c[UIC_DISABLED] = read_color(ini, "Color.Disabled", 0x9F);
    c[UIC_DISABLED_LABEL] = read_color(ini, "Color.Label.Disabled", c[UIC_DISABLED]);
    c[UIC_DISABLED_COMBOBOX] = read_color(ini, "Color.Combobox.Disabled", c[UIC_DISABLED]);
    c[UIC_DISABLED_SLIDER] = read_color(ini, "Color.Slider.Disabled", c[UIC_DISABLED]);
    c[UIC_DISABLED_BUTTON] = read_color(ini, "Color.Button.Disabled", 0xA7);
    c[UIC_DISABLED_CHECKBOX] = read_color(ini, "Color.Checkbox.Disabled", c[UIC_DISABLED]);
    c[UIC_DISABLED_LIST] = read_color(ini, "Color.List.Disabled", c[UIC_DISABLED]);
    c[UIC_DISABLED_OBSERVER] = read_color(ini, "Color.Observer.Disabled", 0x8F8F8F);
    quick_exit = ini ? ini->Get_Bool("UISettings", "QuickExit", false) : false;
}

// Ares reads UIMD.INI once at start-up (Options_LoadFromINI); here on first use, once the file can be
// found (the menus come after the mod's MIX files are open). Until then Ares's defaults stand.
void load()
{
    if (loaded) return;
    CCINIClass ini;
    CCFileClass file("UIMD.INI");
    bool have = file.Is_Available() && ini.Load(file, false, false);
    if (have) {
        read_all(&ini);
        loaded = true;
        if (logging())
            fprintf(stderr, "ares: UIMD.INI [UISettings] Color.Text=%06X Color.Selection=%06X "
                "Color.Border1=%06X Color.Disabled=%06X QuickExit=%d\n", colors[UIC_TEXT],
                colors[UIC_SELECTION], colors[UIC_BORDER1], colors[UIC_DISABLED], quick_exit ? 1 : 0);
    } else if (!set_defaults) {
        read_all(NULL);
        set_defaults = true;
    }
}
}  // namespace

// The colour of a menu element (UiColorId), Ares's UISettings::uiColor*.
int ui_color(int id)
{
    load();
    if (id < 0 || id >= UIC_COUNT) return colors[UIC_TEXT];
    return colors[id];
}

// Ownerdraw_PostProcessColors (0x60FAD7, OwnerDraw::InitializeCtrl 0x60F9A0 right after its
// OwnerDraw::Initialize): the shared owner-draw colours from [UISettings].
void ui_colors_apply()
{
    load();
    OwnerDraw::PrimaryTextColor = colors[UIC_TEXT];
    OwnerDraw::CaretColor = colors[UIC_CARET];
    OwnerDraw::ListSelectionFillColor = colors[UIC_SELECTION];
    OwnerDraw::BevelLightColor = colors[UIC_BORDER1];
    OwnerDraw::BevelShadowColor = colors[UIC_BORDER2];
    OwnerDraw::AltDisabledTextColor = colors[UIC_DISABLED_OBSERVER];
    OwnerDraw::AltComboTextColor = colors[UIC_TEXT_OBSERVER];
    OwnerDraw::AltSelectionFillColor = colors[UIC_SELECTION_OBSERVER];
    OwnerDraw::DisabledTextColor = colors[UIC_DISABLED];
    if (applied_logs < 1 && logging()) {
        ++applied_logs;
        fprintf(stderr, "ares: menu colours applied: text %06X selection %06X borders %06X/%06X\n",
            colors[UIC_TEXT], colors[UIC_SELECTION], colors[UIC_BORDER1], colors[UIC_BORDER2]);
    }
}

// Frontend_WndProc_MessageBox (0x52DDBA): [UISettings] QuickExit=yes leaves without the question.
bool ui_quick_exit()
{
    load();
    if (quick_exit && logging()) fprintf(stderr, "ares: QuickExit: leaving without asking\n");
    return quick_exit;
}
}  // namespace ares
