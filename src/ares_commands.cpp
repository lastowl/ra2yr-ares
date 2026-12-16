// SPDX-License-Identifier: BSD-4-Clause
// Ares's development hotkey commands in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Commands/AIControl.h, AIBasePlan.h, DumpTypes.h, FPSCounter.h, Ares.Commands.cpp,
// Misc/Surfaces.cpp TacticalClass_Draw_TheDarkSideOfTheMoon), Copyright (c) 2008+, All Ares Contributors.
//   In the Development category of the keyboard options; with [GlobalControls] DebugKeysEnabled=no they only
//   say so (TXT_COMMAND_DISABLED):
//   - AIControl: the computer takes over the player's house (full IQ, hard), and gives it back. Ares lists it
//     only when started with -AI-CONTROL; here it is listed with the others.
//   - AIBasePlan: each computer house's base plan (its nodes, where, attempts, placed) to the log.
//   - DumpTypes: the rules' type lists to the log.
//   - FPSCounter: the frame rate in the tactical view's corner.
//   Not ported: MapSnapshot (writing the map back to a .yrm, which the port's scenario writer does not do)
//   and MemoryDump (a Windows minidump).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "_command.h"
#include "command.h"
#include "base.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "session.h"
#include "stringtable.h"
#include "abstract.h"
#include "objtype.h"
#include "weapon.h"
#include "warhead.h"
#include "dialog.h"
#include "dsurface.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include "ares_hooks.h"

namespace FPSCounter { extern unsigned CurrentFrameRate; }
extern DynamicVectorClass<WeaponTypeClass *> Weapons;
extern DynamicVectorClass<WarheadTypeClass *> Warheads;

namespace ares {
namespace {
// wchar_t is 16 bits here (-fshort-wchar): text is made narrow and widened, never through the C library's
// wide printf.
void widen(wchar_t *out, int size, char const *text)
{
    int i = 0;
    for (; text[i] && i < size - 1; ++i) out[i] = (wchar_t)(unsigned char)text[i];
    out[i] = 0;
}

void print_wide(wchar_t const *wide, char const *text)
{
    if (PlayerPtr)
        Session.Messages.Add_Message(NULL, 0, wide, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
            Rule->MessageDelay * TICKS_PER_MINUTE, false);
    fprintf(stderr, "ares: command: %s\n", text);
}

void print(char const *text)
{
    wchar_t wide[160];
    widen(wide, 160, text);
    print_wide(wide, text);
}

// AresCommandClass::CheckDebugDeactivated: TXT_COMMAND_DISABLED ("The %s command is not available."), its
// %s the command's name.
bool disabled(char const *name)
{
    if (debug_keys_enabled()) return false;
    wchar_t const *format = StringTable::LoadString("TXT_COMMAND_DISABLED", NULL, __FILE__, __LINE__);
    wchar_t wide[256];
    int at = 0;
    bool named = false;
    for (int i = 0; format && format[i] && at < 255; ++i) {
        if (!named && format[i] == '%' && format[i + 1] == 's') {
            for (char const *p = name; *p && at < 255; ++p) wide[at++] = (wchar_t)(unsigned char)*p;
            named = true;
            ++i;
        } else {
            wide[at++] = format[i];
        }
    }
    wide[at] = 0;
    char text[128];
    snprintf(text, sizeof text, "%s: TXT_COMMAND_DISABLED", name);
    print_wide(wide, text);
    return true;
}

class DevCommand : public CommandClass {
  public:
    wchar_t const *Get_Category(void) const override { return L"Development"; }
};

class AIControlCommand : public DevCommand {
  public:
    char const *Get_Unique_Name(void) const override { return "AIControl"; }
    wchar_t const *Get_Description(void) const override { return L"AI Control"; }
    void Execute(int) const override
    {
        if (disabled("AI Control") || !PlayerPtr) return;
        HouseClass *player = PlayerPtr;
        if (player->IsHuman && player->IsPlayerControl) {
            player->IsHuman = player->IsPlayerControl = false;
            player->IsStarted = player->IsAlerted = true;   // YRpp Production, AutocreateAllowed
            player->Control.IQ = player->IQ = Rule->MaxIQ;
            player->Difficulty = DiffType(0);               // YRpp AIDifficulty::Hard
            print("AI assumed control!");
        } else {
            player->IsHuman = player->IsPlayerControl = true;
            player->IsStarted = player->IsAlerted = false;
            player->Control.IQ = player->IQ = 0;
            player->Difficulty = DiffType(1);               // AIDifficulty::Normal
            print("Player assumed control!");
        }
    }
};

class AIBasePlanCommand : public DevCommand {
  public:
    char const *Get_Unique_Name(void) const override { return "AIBasePlan"; }
    wchar_t const *Get_Description(void) const override { return L"Dump AI Base Plan"; }
    void Execute(int) const override
    {
        if (disabled("Dump AI Base Plan")) return;
        fprintf(stderr, "AI Base Plans:\n");
        for (int i = 0; i < Houses.Count(); ++i) {
            HouseClass const *house = Houses[i];
            if (!house || house->Is_Human_Player()) continue;
            fprintf(stderr, "#%02d: country %25s:\n", i, ((AbstractTypeClass const *)house->Class)->Name());
            DynamicVectorClass<BaseNodeClass> const &nodes = house->Base.Nodes;
            for (int j = 0; j < nodes.Count(); ++j) {
                BaseNodeClass const &n = nodes[j];
                int index = (int)n.Type;
                if (index >= 0 && index < BuildingTypes.Count()) {
                    fprintf(stderr, "\tNode #%03d: %s @ (%05d, %05d), Attempts so far: %d, Placed: %d\n", j,
                        BuildingTypes[index]->Name(), n.CellID.X, n.CellID.Y, n.Attempts, (int)n.Placed);
                } else {
                    fprintf(stderr, "\tNode #%03d: Special %d @ (%05d, %05d), Attempts so far: %d, Placed: %d\n", j,
                        index, n.CellID.X, n.CellID.Y, n.Attempts, (int)n.Placed);
                }
            }
            fprintf(stderr, "\n");
        }
        print("Dumped AI Base Plan");
    }
};

template <typename T> void dump(char const *section, DynamicVectorClass<T *> const &list)
{
    fprintf(stderr, "[%s]\n", section);
    for (int i = 0; i < list.Count(); ++i)
        if (list[i]) fprintf(stderr, "%d = %s\n", i, ((AbstractTypeClass const *)list[i])->Name());
    fprintf(stderr, "\n");
}

class DumpTypesCommand : public DevCommand {
  public:
    char const *Get_Unique_Name(void) const override { return "DumpTypes"; }
    wchar_t const *Get_Description(void) const override { return L"Dump Data Types"; }
    void Execute(int) const override
    {
        if (disabled("Dump Data Types")) return;
        fprintf(stderr, "Dumping all Types\n\nDumping Rules Types\n\n");
        dump("Animations", AnimTypes);
        dump("WeaponTypes", Weapons);
        dump("Warheads", Warheads);
        dump("Projectiles", BulletTypes);
        dump("Countries", HouseTypes);
        dump("InfantryTypes", InfantryTypes);
        dump("VehicleTypes", UnitTypes);
        dump("AircraftTypes", AircraftTypes);
        dump("BuildingTypes", BuildingTypes);
        dump("SuperWeaponTypes", SuperWeaponTypes);
        fprintf(stderr, "Dumping AI Types\n\n");
        dump("ScriptTypes", ScriptTypes);
        dump("TeamTypes", TeamTypes);
        dump("TaskForces", TaskForces);
        print("Dumped Types");
    }
};

bool fps_on = false;

class FPSCounterCommand : public DevCommand {
  public:
    char const *Get_Unique_Name(void) const override { return "FPSCounter"; }
    wchar_t const *Get_Description(void) const override { return L"FPS Counter"; }
    void Execute(int) const override
    {
        fps_on = !fps_on;
        fprintf(stderr, "ares: command: FPS counter %s\n", fps_on ? "on" : "off");
    }
};
}  // namespace

// Ares::RegisterCommands (0x533058): the development commands.
void commands_register()
{
    AllCommands.Add(new AIControlCommand);
    AllCommands.Add(new AIBasePlanCommand);
    AllCommands.Add(new DumpTypesCommand);
    AllCommands.Add(new FPSCounterCommand);
}

// TacticalClass::Draw, before the screen text (Antares TacticalClass_Draw_TheDarkSideOfTheMoon 0x6D4B25): the
// frame rate and its running average above the advanced command bar, white on black.
void commands_draw_fps()
{
    if (!fps_on) return;
    static unsigned long long sum = 0, samples = 0;
    unsigned const rate = FPSCounter::CurrentFrameRate;
    sum += rate;
    ++samples;
    DSurface *surface = DSurface::Composite;
    if (!surface) return;
    char narrow[64];
    snprintf(narrow, sizeof narrow, "FPS: %-4u Avg: %.2f", rate, samples ? (double)sum / (double)samples : 0.0);
    wchar_t text[64];
    widen(text, 64, narrow);
    int const height = 10, width = 6 * (int)strlen(narrow) + 8;
    Rect rect(0, surface->Get_Height() - height - 32, width, height);
    surface->Fill_Rect(rect, 0);
    Rect bounds(0, 0, surface->Get_Width(), surface->Get_Height());
    Point2D at(0, rect.Y);
    Simple_Text_Print_Wide(text, surface, &bounds, &at, (unsigned)DSurface::Build_Hicolor_Pixel(255, 255, 255), 0,
        TextPrintType(TPF_6PT_GRAD | TPF_NOSHADOW), 1);
}
}  // namespace ares
