// SPDX-License-Identifier: BSD-4-Clause
// Ares's EVA voice sets in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/EVAVoices.cpp/.h VoxClass_CreateFromINIList 0x753000, VoxClass_LoadFromINI
// 0x752FDC, VoxClass_GetFilename 0x753380, VoxClass_DeleteAll 0x7531CF; Ext/Side/Body.cpp EVAIndex and
// EVA.Tag; Ext/Side/Hooks.cpp VoxClass_SetEVAIndex 0x7534E0), Copyright (c) 2008+, All Ares Contributors.
//   [EVATypes] (the EVA INI): extra voice sets after the game's Allied, Russian and Yuri; each [<dialog>]
//   in [DialogList] names its file for each set under the set's name (8 characters).
//   [<Side>] EVA.Tag= the voice set the side's player hears (Allied, Russian, Yuri or an [EVATypes] one).
//   Default by the side's name: Nod Russian, ThirdSide Yuri, any other Allied (the game: Yuri for every
//   side past the third). Mental Omega: [FourthSide] EVA.Tag=Foehn, its Foehn EVA.
// Not ported: the SetEVAVoice trigger action (Antares TActionExt::SetEVAVoice).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "side.h"
#include "vox.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { TYPES_MAX = 16, TYPE_NAME_MAX = 32, FILE_MAX = 9 };
char types[TYPES_MAX][TYPE_NAME_MAX];   // [EVATypes] past the game's three
int type_count = 0;
struct VoxFiles { char name[TYPES_MAX][FILE_MAX]; VoxFiles() { memset(name, 0, sizeof name); } };
ExtMap<VoxClass, VoxFiles> voxes;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

// Antares EVAVoices::FindIndex: 0 Allied, 1 Russian, 2 Yuri, 3 on the [EVATypes], -1 none.
int find_index(char const *name)
{
    if (!strcasecmp(name, "Allied")) return 0;
    if (!strcasecmp(name, "Russian")) return 1;
    if (!strcasecmp(name, "Yuri")) return 2;
    for (int i = 0; i < type_count; ++i)
        if (!strcasecmp(name, types[i])) return i + 3;
    return -1;
}
}  // namespace

// The EVA INI's dialogs are read (FUN_00753000, Antares VoxClass_CreateFromINIList): the [EVATypes] first.
void eva_read_types(INIClass &ini)
{
    type_count = 0;
    char const *section = "EVATypes";
    if (!ini.Is_Present(section)) return;
    int count = ini.Entry_Count(section);
    for (int i = 0; i < count; ++i) {
        char text[200] = "";
        if (!ini.Get_String(section, ini.Get_Entry(section, i), "", text, sizeof text) || !text[0]) continue;
        if (find_index(text) >= 0) continue;   // EVAVoices::RegisterType: once each
        if (type_count >= TYPES_MAX) break;
        snprintf(types[type_count++], TYPE_NAME_MAX, "%s", text);
    }
    if (logging()) {
        fprintf(stderr, "ares: EVATypes: %d past the game's three", type_count);
        for (int i = 0; i < type_count; ++i) fprintf(stderr, " %s=%d", types[i], i + 3);
        fprintf(stderr, "\n");
    }
}

// VoxClass::LoadFromINI (Antares 0x752FDC): the dialog's file for each extra set (8 characters).
void eva_read_vox(VoxClass *vox, INIClass &ini)
{
    if (!type_count) { voxes.remove(vox); return; }
    VoxFiles &f = *voxes.find_or_make(vox);
    for (int i = 0; i < TYPES_MAX; ++i) {
        f.name[i][0] = 0;
        if (i >= type_count) continue;
        char text[0x20] = "";
        ini.Get_String(vox->Name, types[i], "", text, sizeof text);
        strncpy(f.name[i], text, FILE_MAX - 1);
        f.name[i][FILE_MAX - 1] = 0;
    }
}

// ~VoxClass (Antares VoxClass_DeleteAll 0x7531CF deletes them as VoxClass2).
void eva_vox_removed(VoxClass const *vox) { voxes.remove(vox); }

// VoxClass::GetFilename (Antares VoxClass_GetFilename 0x753380): the file for the voice set in use.
char const *eva_filename(VoxClass const *vox, int index)
{
    switch (index) {
    case -1: return "";
    case 0: return vox->Files[2];   // Allied
    case 1: return vox->Files[1];   // Russian
    case 2: return vox->Files[0];   // Yuri
    }
    int i = index - 3;
    if (i < 0 || i >= type_count) return "";
    VoxFiles const *f = voxes.find(vox);
    char const *name = f ? f->name[i] : "";
    static int told = 0;
    if (logging() && told < 5) {
        ++told;
        fprintf(stderr, "ares: EVA %s in the %s set: %s\n", vox->Name, types[i], name[0] ? name : "(none)");
    }
    return name;
}

// Set_EVA_Index (Antares VoxClass_SetEVAIndex 0x7534E0): the side's EVA.Tag; the voice set to use.
int eva_side_index(int side, int current)
{
    if (side < 0) return -1;
    if (side >= Sides.Count() || !Sides[side]) return current;
    char const *name = Sides[side]->Name();
    int index = 0;   // Antares SideExt::Initialize
    if (!strcasecmp(name, "Nod")) index = 1;
    else if (!strcasecmp(name, "ThirdSide")) index = 2;
    char text[TYPE_NAME_MAX] = "";
    if (RuleINI && RuleINI->Get_String(name, "EVA.Tag", "", text, sizeof text) && text[0]) {
        int found = find_index(text);
        if (found >= 0) index = found;
        else if (logging()) fprintf(stderr, "ares: [%s] EVA.Tag=%s is no EVA type\n", name, text);
    }
    if (logging()) fprintf(stderr, "ares: side %s EVA voice set %d\n", name, index);
    return index;
}
// The number of [EVATypes] past the game's three (Antares EVAVoices::Types.size(), the trigger action SetEVAVoice).
int eva_type_count() { return type_count; }
}  // namespace ares
