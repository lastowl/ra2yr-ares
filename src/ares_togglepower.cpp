// SPDX-License-Identifier: BSD-4-Clause
// Ares's power toggling by the computer and its TogglePower command in the native Yuri's Revenge
// (ares/README.md): ported from Antares (vendor/antares/src/Ext/House/Body.cpp UpdateTogglePower,
// Ext/House/Hooks.cpp HouseClass_Update_TogglePower, Commands/TogglePower.h, Ares.Commands.cpp,
// Misc/Bugfixes.cpp DisplayClass_ChooseAction_TogglePower, Ext/Rules/Body.cpp), Copyright (c) 2008+, All Ares
// Contributors.
//   [General] TogglePowerAllowed= (no), TogglePowerDelay= (45 frames), [IQ] TogglePower= (-1: never): a
//     computer house of at least that IQ looks every TogglePowerDelay frames: on low power it turns off its
//     most expendable buildings that drain power (superweapons first, then what is not a base defence, then by
//     drain) until the power is enough; with power to spare it turns the least expendable ones back on while
//     the power lasts (0x4F8440).
//   The TogglePower command ("Toggle Power", Interface) enters the power mode with TogglePowerAllowed=yes.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "building.h"
#include "builtype.h"
#include "_command.h"
#include "command.h"
#include "display.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "ares_hooks.h"

namespace ares {
namespace {
bool allowed = false;
int delay = 45;
int min_iq = -1;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

struct Expendable { BuildingClass *building; int value; };

// The higher, the sooner it goes off: superweapons first (a defenceless base is worse than one without
// superweapons), then what is not a base defence, then by drain.
int expendability(BuildingClass const *b)
{
    BuildingTypeClass const *t = b->Class;
    if (t->SuperWeapon != SUPER_NONE || t->SuperWeapon2 != SUPER_NONE) return t->Drain * 20 / 10;
    if (!t->IsBaseDefense) return t->Drain * 15 / 10;
    return t->Drain;
}

// value, then the object's ID as the tie breaker (no desync from equal values)
bool before(Expendable const &a, Expendable const &b, bool descending)
{
    if (a.value != b.value) return descending ? a.value > b.value : a.value < b.value;
    return descending ? a.building->ID > b.building->ID : a.building->ID < b.building->ID;
}

void sort(Expendable *list, int count, bool descending)
{
    for (int i = 1; i < count; ++i) {
        Expendable e = list[i];
        int j = i - 1;
        while (j >= 0 && before(e, list[j], descending)) { list[j + 1] = list[j]; --j; }
        list[j + 1] = e;
    }
}

bool can_toggle(BuildingTypeClass const *t) { return t->IsCanTogglePower && (t->Drain > 0 || t->IsPowered); }

class TogglePowerCommand : public CommandClass {
  public:
    char const *Get_Unique_Name(void) const override { return "TogglePower"; }
    wchar_t const *Get_Category(void) const override { return L"Interface"; }
    wchar_t const *Get_Description(void) const override { return L"Toggle Power"; }
    void Execute(int) const override
    {
        if (!allowed) return;
        Map.Power_Mode_Control(-1);
        if (logging()) fprintf(stderr, "ares: TogglePower command: power mode %s\n", Map.IsPowerMode ? "on" : "off");
    }
};
}  // namespace

void togglepower_read_rules(CCINIClass &ini)
{
    allowed = ini.Get_Bool("General", "TogglePowerAllowed", allowed);
    delay = ini.Get_Int("General", "TogglePowerDelay", delay);
    min_iq = ini.Get_Int("IQ", "TogglePower", min_iq);
}

bool togglepower_allowed() { return allowed; }

// Ares::RegisterCommands (0x533058): the gameplay command; the development ones are not ported.
void togglepower_register_commands() { AllCommands.Add(new TogglePowerCommand); }

// HouseClass::AI (Antares HouseClass_Update_TogglePower 0x4F8440; HouseExt::UpdateTogglePower).
void togglepower_update(HouseClass *house)
{
    if (!allowed || delay <= 0 || min_iq < 0 || min_iq > house->IQ || house->Buildings.Count() == 0
        || house->IsBeingDrained || house->IsHuman || house->IsPlayerControl || house->PowerBlackoutTimer.Value() > 0)
        return;
    if (Frame % delay) return;
    bool low = house->Power < house->Drain;
    int count = 0;
    Expendable *list = (Expendable *)malloc(sizeof(Expendable) * house->Buildings.Count());
    if (!list) return;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass *b = house->Buildings[i];
        if (!b || !can_toggle(b->Class) || b->Class->Drain <= 0) continue;
        // on low power the ones on, with power to spare the ones off
        if (b->IsOn == low) list[count++] = Expendable{b, expendability(b)};
    }
    int surplus = house->Power - house->Drain;
    int changed = 0;
    if (low) {
        sort(list, count, true);
        for (int i = 0; i < count; ++i) {
            list[i].building->Turn_Off();
            ++changed;
            if (logging()) fprintf(stderr, "ares: TogglePower: h%d turns %s off\n", house->HeapID, list[i].building->Class->Name());
            surplus += list[i].building->Class->Drain;
            if (surplus >= 0) break;
        }
    } else {
        sort(list, count, false);
        for (int i = 0; i < count; ++i) {
            int drain = list[i].building->Class->Drain;
            if (surplus - drain >= 0) {
                list[i].building->Turn_On();
                surplus -= drain;
                ++changed;
                if (logging()) fprintf(stderr, "ares: TogglePower: h%d turns %s on\n", house->HeapID, list[i].building->Class->Name());
            }
        }
    }
    free(list);
}

}  // namespace ares
