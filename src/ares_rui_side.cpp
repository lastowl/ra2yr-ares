// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-side graphical text and dialog background in the native Yuri's Revenge (ares/README.md):
// ported from Antares (vendor/antares/src/Ext/Side/Body.cpp LoadFromINIFile, UpdateGlobalFiles,
// GetGraphicalTextImage/Convert; Ext/Side/Hooks.cpp Game_LoadUI_LoadSideData 0x53534C,
// TacticalClass_DrawOverlay_GraphicalText 0x6D4E79, sub_621E90_DialogBackground 0x622223),
// Copyright (c) 2008+, All Ares Contributors.
//   [<Side>] GraphicalText.Image= (SHP), GraphicalText.Palette= (PAL): the big end-of-game texts (mission
//   accomplished / failed, the frame is EndGameGraphicsFrame) for a player of the side; without one of them
//   the game's GRFXTXT.SHP / GRFXTXT.PAL stand for that one.
//   [<Side>] DialogBackground.Image= (SHP), DialogBackground.Palette= (PAL): the in-game dialogs' backdrop
//   (the options menu over a match); both must be set, else the game's per-side pick (sides 0-2) stays.
// The files are loaded when the side's interface is (Prep_For_Side, after its archives), like Ares.
#include "always.h"
#include <windows.h>
#undef LoadString
#include "ccini.h"
#include "_rules.h"
#include "globals.h"
#include "side.h"
#include "scenario.h"
#include "convert.h"
#include "palette.h"
#include "_palette.h"
#include "_surface.h"
#include "ccfile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

void * Load_Alloc_Data(FileClass & file);

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

struct SideFiles {
    void *text_shape = NULL;
    ConvertClass *text_convert = NULL;
    void *dialog_shape = NULL;
    ConvertClass *dialog_convert = NULL;
} files;

void *load_file(char const *name)
{
    if (!name[0]) return NULL;
    CCFileClass file(name);
    if (!file.Is_Available()) {
        if (logging()) fprintf(stderr, "ares: side file %s not found\n", name);
        return NULL;
    }
    void *data = Load_Alloc_Data(file);
    file.Close();
    return data;
}

// A .pal file (6-bit) as an 8-bit palette; false if missing.
bool load_palette(char const *name, PaletteClass &pal)
{
    void *data = load_file(name);
    if (!data) return false;
    memmove(&pal[0], data, sizeof(pal));
    operator delete(data);
    for (int index = 0; index < 256; index++)
        pal[index] = RGBClass((unsigned char)(pal[index].Get_Red() << 2), (unsigned char)(pal[index].Get_Green() << 2),
            (unsigned char)(pal[index].Get_Blue() << 2));
    return true;
}

void clear()
{
    if (files.text_shape) operator delete(files.text_shape);
    if (files.dialog_shape) operator delete(files.dialog_shape);
    delete files.text_convert;
    delete files.dialog_convert;
    files = SideFiles();
}
}  // namespace

// Prep_For_Side, once the side's archives and UIMD.INI are in (Antares SideExt::UpdateGlobalFiles).
void rui_side_files_update()
{
    clear();
    if (!RuleINI || !Scen) return;
    int index = Scen->PlayerSideIndex;
    if (index < 0 || index >= Sides.Count() || !Sides[index]) return;
    char const *section = ((AbstractTypeClass const *)Sides[index])->Name();
    char image[32], palette[32];
    RuleINI->Get_String(section, "GraphicalText.Image", "", image, sizeof image);
    RuleINI->Get_String(section, "GraphicalText.Palette", "", palette, sizeof palette);
    files.text_shape = load_file(image);
    PaletteClass pal;
    if (palette[0] && VisibleSurface && load_palette(palette, pal))
        files.text_convert = new ConvertClass(pal, GamePalette, *VisibleSurface, 1, false);
    char dimage[32], dpalette[32];
    RuleINI->Get_String(section, "DialogBackground.Image", "", dimage, sizeof dimage);
    RuleINI->Get_String(section, "DialogBackground.Palette", "", dpalette, sizeof dpalette);
    files.dialog_shape = load_file(dimage);
    if (dpalette[0] && AlternateSurface && load_palette(dpalette, pal))
        files.dialog_convert = new ConvertClass(pal, pal, *AlternateSurface, 1, false);
    if (logging() && (image[0] || palette[0] || dimage[0] || dpalette[0]))
        fprintf(stderr, "ares: side %s graphical text %s/%s (%s), dialog background %s/%s (%s)\n", section,
            image[0] ? image : "-", palette[0] ? palette : "-", files.text_shape && files.text_convert ? "loaded" : "partly",
            dimage[0] ? dimage : "-", dpalette[0] ? dpalette : "-",
            files.dialog_shape && files.dialog_convert ? "loaded" : "not used");
}

// Tactical::Draw_Screen_Text: the side's graphical text picture and drawer, each else the game's.
ShapeSet *rui_graphical_text_image(ShapeSet *game) { return files.text_shape ? (ShapeSet *)files.text_shape : game; }
ConvertClass *rui_graphical_text_convert(ConvertClass *game) { return files.text_convert ? files.text_convert : game; }

// The in-game dialog backdrop (0x621E90, mode 2): true with both set (they replace the game's pick).
bool rui_dialog_background(ShapeSet const **shape, ConvertClass **convert)
{
    if (!files.dialog_shape || !files.dialog_convert) return false;
    static int told = 0;
    if (logging() && told < 3) { ++told; fprintf(stderr, "ares: side dialog background drawn\n"); }
    *shape = (ShapeSet const *)files.dialog_shape;
    *convert = files.dialog_convert;
    return true;
}
}  // namespace ares
