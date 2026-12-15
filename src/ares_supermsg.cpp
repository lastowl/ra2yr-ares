// SPDX-License-Identifier: BSD-4-Clause
// Ares's superweapon EVA lines and messages in the native Yuri's Revenge (ares/README.md): ported from
// Antares (vendor/antares/src/Ext/SWType/Hooks.cpp SuperClass_AnnounceReady 0x6CBDD7, SuperClass_AnnounceQuantity
// 0x6CC0EA, BuildingClass_Place_AnnounceSW 0x4468F4; Ext/SWType/Body.cpp Launch, PrintMessage), Copyright (c)
// 2008+, All Ares Contributors.
//   [SuperWeaponType] EVA.Ready= / EVA.Activated= / EVA.Detected= (none: silent; unset: the game's own line, and
//   none for Ares's new types), Message.Ready= / Message.Launch= / Message.Detected= (string table labels),
//   Message.FirerColor= (the firing house's colour), Message.ColorScheme= (else the player's colour).
// Not ported: Message.Activate / Message.Abort / Message.InsufficientFunds / Message.CannotFire (they belong to
// Ares's own superweapon state machines).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "builtype.h"
#include "building.h"
#include "house.h"
#include "_rules.h"
#include "rules.h"
#include "scheme.h"
#include "session.h"
#include "stringtable.h"
#include "super.h"
#include "suprtype.h"
#include "vox.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

int __fastcall FUN_00753250(char const * name);   // VoxClass's index by name
namespace Unsorted { extern int MuteSWLaunches; }

namespace ares {
namespace {
enum { READY, ACTIVATED, DETECTED, EVAS };
enum { M_READY, M_LAUNCH, M_DETECTED, MESSAGES };
struct SuperMsg {
    char eva[EVAS][40];        // "" unset; "none" silent
    char message[MESSAGES][40];
    bool firer_color = false;
    char scheme[24] = "";
    bool ares_type = false;    // one of Ares's new types: the game has no line of its own for it
};
ExtMap<AbstractTypeClass, SuperMsg> types;
int logged = 0;

void log(char const *what, SuperWeaponTypeClass const *type, char const *text)
{
    if (getenv("RA2_NATIVE_ARES_LOG") && logged++ < 40)
        fprintf(stderr, "ares: [%s] %s %s\n", type->Name(), what, text);
}

void print(SuperMsg const &m, int which, SuperWeaponTypeClass const *type, HouseClass const *firer)
{
    if (!m.message[which][0]) return;
    int color = PlayerPtr ? PlayerPtr->Scheme : 0;
    if (m.firer_color) { if (firer) color = firer->Scheme; }
    else if (m.scheme[0]) { int s = Fetch_Scheme_Index_By_Name(m.scheme); if (s >= 0) color = s; }
    wchar_t const *text = StringTable::LoadString(m.message[which], NULL, __FILE__, __LINE__);
    if (!text) return;
    Session.Messages.Add_Message(NULL, 0, text, color, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
        Rule->MessageDelay * TICKS_PER_MINUTE, false);
    log("message", type, m.message[which]);
}

// true: an override (or an Ares type, which has no line of its own) decided it.
bool play(SuperMsg const &m, int which, SuperWeaponTypeClass const *type)
{
    if (!m.eva[which][0]) return m.ares_type;
    if (strcmpi(m.eva[which], "none")) { VoxClass::Play(m.eva[which]); log("EVA", type, m.eva[which]); }
    return true;
}
}  // namespace

void supermsg_read_type(SuperWeaponTypeClass &type, CCINIClass &ini, bool ares_type)
{
    static char const *const evas[EVAS] = {"EVA.Ready", "EVA.Activated", "EVA.Detected"};
    static char const *const messages[MESSAGES] = {"Message.Ready", "Message.Launch", "Message.Detected"};
    char const *s = type.Name();
    SuperMsg &m = *types.find_or_make(&type);
    m.ares_type = ares_type;
    char text[40];
    for (int i = 0; i < EVAS; ++i) if (ini.Get_String(s, evas[i], "", text, sizeof text) && text[0]) strcpy(m.eva[i], text);
    for (int i = 0; i < MESSAGES; ++i) if (ini.Get_String(s, messages[i], "", text, sizeof text) && text[0]) strcpy(m.message[i], text);
    m.firer_color = ini.Get_Bool(s, "Message.FirerColor", m.firer_color);
    if (ini.Get_String(s, "Message.ColorScheme", "", text, sizeof text) && text[0]) snprintf(m.scheme, sizeof m.scheme, "%s", text);
}

void supermsg_type_removed(AbstractTypeClass const *type) { types.remove(type); }

// SuperClass::AI / Forced_Charge, ready for the player: true when the game's own line is replaced.
bool super_ready_eva(SuperWeaponTypeClass const *type)
{
    SuperMsg const *m = type ? types.find(type) : NULL;
    if (!m) return false;
    print(*m, M_READY, type, PlayerPtr);
    return play(*m, READY, type);
}

// SuperClass::Launch's start: the launch message, Ares's types' EVA.Activated, and the player's ready line
// silenced (it just went off).
void super_launch_messages(SuperClass const &super, bool player)
{
    SuperMsg const *m = types.find(super.Class);
    if (!m) return;
    if (m->ares_type && !Unsorted::MuteSWLaunches) play(*m, ACTIVATED, super.Class);
    print(*m, M_LAUNCH, super.Class, super.House);
    if (player && m->eva[READY][0] && strcmpi(m->eva[READY], "none")) VoxClass::SilenceIndex(FUN_00753250(m->eva[READY]));
}

// SuperClass::Launch, the game's own types: their activation line, or the type's EVA.Activated.
void super_activated_eva(SuperWeaponTypeClass const *type, char const *line)
{
    SuperMsg const *m = type ? types.find(type) : NULL;
    if (m && m->eva[ACTIVATED][0]) { play(*m, ACTIVATED, type); return; }
    VoxClass::Play(line);
}

// BuildingClass::Grand_Opening, an enemy's superweapon building placed: true when the game's own line is replaced.
bool super_detected(BuildingClass const *building)
{
    int index = building->Class->SuperWeapon;
    if (index < 0) index = building->Class->SuperWeapon2;
    if (index < 0 || index >= SuperWeaponTypes.Count()) return false;
    SuperWeaponTypeClass const *type = SuperWeaponTypes[index];
    SuperMsg const *m = types.find(type);
    if (!m) return false;
    print(*m, M_DETECTED, type, building->House);
    return play(*m, DETECTED, type);
}
}  // namespace ares
