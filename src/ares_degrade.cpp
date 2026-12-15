// SPDX-License-Identifier: BSD-4-Clause
// Ares's building degradation on low power and the silos-needed message in the native Yuri's Revenge
// (ares/README.md): ported from Antares (vendor/antares/src/Ext/House/Hooks.cpp HouseClass_Update_DamageDelay
// 0x4F8B08, HouseClass_Update_SilosNeededEVA 0x4F8C23; Ext/House/Body.cpp HouseClass_InitFromINI 0x50114D;
// Ext/HouseType/Body.cpp, Ext/BuildingType/Body.cpp, Ext/Rules/Body.cpp), Copyright (c) 2008+,
// All Ares Contributors.
//   [General] Degrade.Enabled= (no), Degrade.Percentage= (ConditionYellow=), Degrade.AmountNormal= (0),
//   Degrade.AmountConsumer= (1): every DamageDelay= minutes a house that degrades and is short of power
//   damages each of its buildings (a consumer, PowerDrain>0, by AmountConsumer, else AmountNormal) with the
//   C4Warhead= while its health is above the percentage. [BuildingType] Degrade.Amount= and
//   Degrade.Percentage= override them. [Country] Degrades= (default: not MultiplayPassive), and a map's
//   house section's Degrades= over its country's (kept in a saved game).
//   [General] Message.SilosNeeded=: a CSF label shown with EVA_SilosNeeded when the silos are nearly full
//   (Ares plays EVA_SilosNeeded there, as Tiberian Sun did).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "_rules.h"
#include "rules.h"
#include "session.h"
#include "stringtable.h"
#include "vox.h"
#include "timer.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
struct Degrade { int amount = 0; bool amount_set = false; double percentage = 0.0; bool percentage_set = false; };
struct Flag { bool value = false; };
ExtMap<BuildingTypeClass, Degrade> buildings;
ExtMap<HouseTypeClass, Flag> countries;
ExtMap<HouseClass, Flag> houses;
bool enabled_rule = false;
bool percentage_set = false;
double percentage_rule = 0.0;
int amount_normal = 0, amount_consumer = 1;
char silos_message[32] = "";

bool log_on()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

bool present(CCINIClass &ini, char const *section, char const *key, char *text, int size)
{
    return ini.Get_String(section, key, "", text, size) && text[0];
}

bool degrades(HouseClass const *house)
{
    Flag const *h = houses.find(house);
    if (h) return h->value;
    Flag const *c = house->Class ? countries.find(house->Class) : NULL;
    if (c) return c->value;
    return house->Class && !house->Class->IsMultiplayPassive;
}
}  // namespace

// RulesClass::Objects (Antares RulesExt): [General] Degrade.* and Message.SilosNeeded.
void degrade_read_rules(CCINIClass &ini)
{
    rulesmisc_read_rules(ini);
    togglepower_read_rules(ini); technohooks_read_rules(ini);
    char text[64];
    enabled_rule = ini.Get_Bool("General", "Degrade.Enabled", enabled_rule);
    if (present(ini, "General", "Degrade.Percentage", text, sizeof text)) {
        percentage_set = true;
        percentage_rule = atof(text);
        if (strchr(text, '%')) percentage_rule /= 100.0;
    }
    amount_normal = ini.Get_Int("General", "Degrade.AmountNormal", amount_normal);
    amount_consumer = ini.Get_Int("General", "Degrade.AmountConsumer", amount_consumer);
    if (ini.Get_String("General", "Message.SilosNeeded", "", text, sizeof text)) {
        strncpy(silos_message, text, sizeof silos_message - 1);
        silos_message[sizeof silos_message - 1] = 0;
        if (!strcasecmp(silos_message, "none")) silos_message[0] = 0;
    }
}

// TechnoTypeClass::Read_INI's end: Degrade.Amount / Degrade.Percentage of a building type.
void degrade_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char const *s = type.Name();
    char text[32];
    bool amount = present(ini, s, "Degrade.Amount", text, sizeof text);
    bool part = ini.Is_Present(s, "Degrade.Percentage");
    if (!amount && !part) return;
    Degrade &d = *buildings.find_or_make((BuildingTypeClass const *)&type);
    if (amount) { d.amount = atoi(text); d.amount_set = true; }
    if (part && present(ini, s, "Degrade.Percentage", text, sizeof text)) {
        d.percentage = atof(text);
        if (strchr(text, '%')) d.percentage /= 100.0;
        d.percentage_set = true;
    }
}

void degrade_type_removed(AbstractTypeClass const *type) { buildings.remove((BuildingTypeClass const *)type); }

// HouseTypeClass::Read_INI: the country's Degrades=.
void degrade_read_country(HouseTypeClass const &country, CCINIClass &ini)
{
    char const *section = ((AbstractTypeClass const &)country).Name();
    if (!ini.Is_Present(section, "Degrades")) return;
    Flag &f = *countries.find_or_make(&country);
    f.value = ini.Get_Bool(section, "Degrades", f.value);
}

void degrade_country_removed(HouseTypeClass const *country) { countries.remove(country); }

// HouseClass::Read_INI's end (Antares HouseClass_InitFromINI): a map house's own Degrades=.
void degrade_read_house(HouseClass *house, CCINIClass &ini, char const *section)
{
    if (!ini.Is_Present(section, "Degrades")) return;
    Flag &f = *houses.find_or_make(house);
    f.value = ini.Get_Bool(section, "Degrades", degrades(house));
}

void degrade_house_removed(HouseClass const *house) { houses.remove(house); }
void degrade_clear() { houses.clear(); }

// HouseClass::AI (Antares HouseClass_Update_DamageDelay): the DamageDelay timer, and the damage on low power.
void house_degrade(HouseClass *house, CDTimerClass<FrameTimerClass> &timer)
{
    if (timer.Value() != 0) return;
    timer = CDTimerClass<FrameTimerClass>((int)(Rule->DamageDelay * 900));
    if (!enabled_rule || !degrades(house) || house->Power_Fraction() >= 1.0) return;
    double default_part = percentage_set ? percentage_rule : Rule->ConditionYellow;
    static int told = 0;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass *b = house->Buildings[i];
        if (!b || !b->Class) continue;
        Degrade const *d = buildings.find(b->Class);
        int damage = d && d->amount_set ? d->amount : (b->Class->Drain ? amount_consumer : amount_normal);
        double part = d && d->percentage_set ? d->percentage : default_part;
        if (damage > 0 && b->Get_Health_Ratio() > part) {
            if (log_on() && told < 10) { ++told; fprintf(stderr, "ares: degrade: %s's %s takes %d\n", house->Class ? house->Class->Name() : "?", b->Class->Name(), damage); }
            b->Take_Damage(damage, 0, Rule->C4Warhead, NULL, false, false, NULL);
        }
    }
}

// HouseClass::AI, the silos nearly full (Antares HouseClass_Update_SilosNeededEVA).
void house_silos_needed(HouseClass *house)
{
    VoxClass::Play("EVA_SilosNeeded");
    if (!silos_message[0]) return;
    wchar_t const *text = StringTable::LoadString(silos_message, NULL, __FILE__, __LINE__);
    if (!text) return;
    Session.Messages.Add_Message(NULL, 0, text, house->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
        Rule->MessageDelay * TICKS_PER_MINUTE, false);
}

// A map house's Degrades= in a saved game (Antares HouseExt Degrades).
int degrade_save(SaveOut &out)
{
    int entries = 0;
    houses.each([&](HouseClass const *, Flag *) { ++entries; });
    out.i32(entries);
    houses.each([&](HouseClass const *house, Flag *f) { out.house(house); out.flag(f->value); });
    return entries;
}

int degrade_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int i = 0; i < entries && in.ok; ++i) {
        HouseClass *house = in.house();
        bool value = in.flag();
        if (!house || !in.ok) continue;
        houses.find_or_make(house)->value = value;
        ++restored;
    }
    return restored;
}
}  // namespace ares
