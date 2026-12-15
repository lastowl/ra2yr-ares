// SPDX-License-Identifier: BSD-4-Clause
// Small Ares gameplay hooks in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src), Copyright (c) 2008+, All Ares Contributors.
//   [Country] StartInMultiplayer.Types= the vehicles and infantry the country's starting units are picked from
//   (an empty list: none), instead of every AllowedToStartInMultiplayer= type it owns
//   (Ext/House/Hooks.BasePlan.cpp MPGameMode_SpawnStartingUnits_Types 0x5D7163).
//   [General] StartInMultiplayerUnitCost= the credits one starting unit is worth (the game: the average cost of
//   the types; Antares derives it from the countries' lists when any has one: MPGameModeClass_
//   CreateStartingUnits_UnitCost 0x5D6D9A). A country without a [General] BaseUnit= it can build is logged
//   (MPGameMode_SpawnBaseUnit_BaseUnit 0x5D705E).
//   An upgrade with ProduceCashAmount= and ProduceCashDelay= pays on its own timer as the building does
//   (Ext/Building/Hooks.cpp BuildingClass_Put_ProduceCash 0x4409F4, BuildingClass_Update_ProduceCash 0x43FD2C).
//   [SuperWeaponType] Deliver.BaseNormal=no: a building a UnitDelivery superweapon places does not count as base:
//   nothing is built off it and the AI's base area leaves it out (Misc/SWTypes/UnitDelivery.cpp SkipBaseNormal;
//   Ext/Building/Hooks.cpp MapClass_CanBuildingTypeBePlacedHere_Ignore 0x4A8FF5; BuildingExt::IsBaseNormal).
//   [BuildingType] Fake=yes: its owner and allies read "FAKE" over it when it is selected; a spied refinery or
//   silo shows its owner's money; Primary/Pri only for allies (Ext/TechnoType/Hooks.UIName.cpp
//   TechnoClass_DrawExtraInfo 0x70AA60).
//   An overlay's radar colour is its RadarColor= (Misc/RMG.cpp OverlayTypeClass_GetRadarColor 0x5FED00).
//   NewTheater=yes renames any image whose first letter is a letter and whose second is A or T (the game:
//   only G, N, C and Y first; Ext/TechnoType/Hooks.Art.cpp ObjectTypeClass_TheaterSpecificID 0x5F96B0).
//   A factory serves a type only if BuiltAt= / Factory.ExplicitOnly= let it (Ext/House/Hooks.Queue.cpp
//   ObjectTypeClass_FindFactory 0x5F7900, HouseExt::HasFactory).
//   Temporal weapons: the warp a step is the damage of the weapon slot whose warhead is Temporal=yes, not the
//   one the owner would fire at nothing; a techno with the UNWARPABLE ability is not warped, and a unit in a
//   naval yard can be (Ext/Techno/Hooks.Temporal.cpp TemporalClass_GetWarpPerStep 0x71AB10,
//   TemporalClass_CanWarpTarget 0x71AE50, TechnoExt::IsWarpable).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "infatype.h"
#include "overtype.h"
#include "session.h"
#include "stringtable.h"
#include "techno.h"
#include "techtype.h"
#include "temporal.h"
#include "unittype.h"
#include "weapon.h"
#include "warhead.h"
#include "ext_map.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"


namespace ares {

namespace {

bool small_logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

char const *type_name(void const *type) { return type ? ((AbstractTypeClass const *)type)->Name() : "none"; }

// ---- StartInMultiplayer.Types / StartInMultiplayerUnitCost ----

struct StartList {
    char names[512];
};
ExtMap<AbstractTypeClass, StartList> start_lists;
int start_unit_cost_rule = -1;

int start_list_types(StartList const &list, TechnoTypeClass const **out, int room)
{
    char text[512];
    strncpy(text, list.names, sizeof text - 1);
    text[sizeof text - 1] = 0;
    int count = 0;
    for (char *name = strtok(text, ", \t"); name && count < room; name = strtok(NULL, ", \t")) {
        ObjectTypeClass const *type = ObjectTypeClass::From_Name(name);
        if (!type) {
            if (small_logging()) fprintf(stderr, "ares: StartInMultiplayer.Types: no type %s\n", name);
            continue;
        }
        RTTIType rtti = type->Fetch_RTTI();
        if (rtti != RTTI_UNITTYPE && rtti != RTTI_INFANTRYTYPE) continue;
        out[count++] = (TechnoTypeClass const *)type;
    }
    return count;
}

int const START_MAX = 64;

// ---- upgrades' ProduceCash ----

struct CashUp {
    int due[3] = {0, 0, 0};   // the frame each upgrade pays next (0: no timer)
};
ExtMap<BuildingClass, CashUp> cash_ups;

// ---- Deliver.BaseNormal ----
ExtMap<BuildingClass, bool> not_base;

// ---- Fake= ----
ExtMap<AbstractTypeClass, bool> fakes;

}  // namespace

void small_read_country(HouseTypeClass const &country, CCINIClass &ini)
{
    char text[512];
    char const *section = ((AbstractTypeClass const &)country).Name();
    if (ini.Get_String(section, "StartInMultiplayer.Types", "", text, sizeof text) > 0 || ini.Is_Present(section, "StartInMultiplayer.Types")) {
        StartList *list = start_lists.find_or_make((AbstractTypeClass const *)&country);
        strncpy(list->names, text, sizeof list->names - 1);
        list->names[sizeof list->names - 1] = 0;
        if (small_logging()) fprintf(stderr, "ares: [%s] StartInMultiplayer.Types=%s\n", section, text);
    }
}

void small_read_rules(CCINIClass &ini)
{
    start_unit_cost_rule = ini.Get_Int("General", "StartInMultiplayerUnitCost", start_unit_cost_rule);
}

void small_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    if (type.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    char const *section = ((AbstractTypeClass const &)type).Name();
    if (ini.Is_Present(section, "Fake")) {
        bool fake = ini.Get_Bool(section, "Fake", false);
        if (fake) *fakes.find_or_make((AbstractTypeClass const *)&type) = true;
        else fakes.remove((AbstractTypeClass const *)&type);
    }
}

void small_type_removed(AbstractTypeClass const *type)
{
    start_lists.remove(type);
    fakes.remove(type);
}

// MultiplayerGameMode::Create_Starting_Objects: false leaves the game's credits for a starting unit.
bool start_unit_cost(int &cost)
{
    if (start_unit_cost_rule >= 0) {
        cost = start_unit_cost_rule;
        if (small_logging()) fprintf(stderr, "ares: StartInMultiplayerUnitCost=%d\n", cost);
        return true;
    }
    bool listed = false;
    for (int i = 0; i < Houses.Count() && !listed; ++i)
        if (Houses[i] && Houses[i]->Class && start_lists.find((AbstractTypeClass const *)Houses[i]->Class)) listed = true;
    if (!listed) return false;
    // countries with an explicit list contribute their own types, the others are looked up by owner bit
    TechnoTypeClass const *types[256];
    int count = 0;
    unsigned owners = 0;
    auto add = [&](TechnoTypeClass const *type) {
        for (int k = 0; k < count; ++k) if (types[k] == type) return;
        for (int k = 0; k < Rule->BaseUnit.Count(); ++k) if ((TechnoTypeClass const *)Rule->BaseUnit[k] == type) return;
        if (count < 256) types[count++] = type;
    };
    for (int i = 0; i < Houses.Count(); ++i) {
        HouseClass *house = Houses[i];
        if (!house || !house->Class || house->Class->IsMultiplayPassive) continue;
        StartList const *list = start_lists.find((AbstractTypeClass const *)house->Class);
        if (list) {
            TechnoTypeClass const *items[START_MAX];
            int n = start_list_types(*list, items, START_MAX);
            for (int k = 0; k < n; ++k) add(items[k]);
        } else {
            owners |= 1u << house->Class->HeapID;
        }
    }
    for (int u = 0; u < UnitTypes.Count(); ++u) {
        TechnoTypeClass const *type = UnitTypes[u];
        if (type && type->IsAllowedToStartInMultiplayer && (type->Ownable & owners) && type->Level <= BuildLevel) add(type);
    }
    for (int n = 0; n < InfantryTypes.Count(); ++n) {
        TechnoTypeClass const *type = InfantryTypes[n];
        if (type && type->IsAllowedToStartInMultiplayer && (type->Ownable & owners) && type->Level <= BuildLevel) add(type);
    }
    int total = 0;
    for (int k = 0; k < count; ++k) total += types[k]->Raw_Cost();
    int divisor = count ? count : 1;
    cost = (total + divisor / 2) / divisor;
    if (small_logging()) fprintf(stderr, "ares: unit cost of %d derived from %d units totalling %d credits\n", cost, count, total);
    return true;
}

// MultiplayerGameMode::GenerateStartingUnits: -1 when the house's country has no StartInMultiplayer.Types=.
int start_types_count(HouseClass const *house)
{
    if (!house || !house->Class) return -1;
    StartList const *list = start_lists.find((AbstractTypeClass const *)house->Class);
    if (!list) return -1;
    TechnoTypeClass const *items[START_MAX];
    int n = start_list_types(*list, items, START_MAX);
    if (small_logging()) fprintf(stderr, "ares: StartInMultiplayer.Types: %s starts from %d types\n", type_name(house->Class), n);
    return n;
}

TechnoTypeClass const *start_type(HouseClass const *house, int index)
{
    StartList const *list = house && house->Class ? start_lists.find((AbstractTypeClass const *)house->Class) : NULL;
    if (!list) return NULL;
    TechnoTypeClass const *items[START_MAX];
    int n = start_list_types(*list, items, START_MAX);
    return index >= 0 && index < n ? items[index] : NULL;
}

void start_no_base_unit(HouseClass const *house)
{
    fprintf(stderr, "ares: house of country [%s] cannot build anything from [General]BaseUnit=\n",
        house ? type_name(house->Class) : "none");
}

// ---- upgrades' ProduceCash ----

// BuildingClass::Unlimbo, an upgrade put on a building (its UpgradeLevel already raised).
void upgrade_cash_start(BuildingClass *building, BuildingTypeClass const *upgrade)
{
    if (!building || !upgrade || building->UpgradeLevel < 1 || building->UpgradeLevel > 3) return;
    int delay = upgrade->ProduceCashDelay;
    if (delay <= 0) return;
    cash_ups.find_or_make(building)->due[building->UpgradeLevel - 1] = Frame + delay;
}

// BuildingClass::AI, after the building's own cash.
void upgrade_cash_ai(BuildingClass *building)
{
    CashUp *e = cash_ups.find(building);
    if (!e) return;
    for (int i = 0; i < 3; ++i) {
        BuildingTypeClass const *upgrade = building->Upgrades[i];
        if (!upgrade || upgrade->ProduceCashDelay <= 0) { e->due[i] = 0; continue; }
        if (!e->due[i] || Frame < e->due[i]) continue;
        e->due[i] = Frame + upgrade->ProduceCashDelay;
        HouseClass *house = building->House;
        if (!house || !house->Class || house->Class->IsMultiplayPassive || !building->IsPowerOnline()) continue;
        int amount = upgrade->ProduceCashAmount;
        if (!amount) continue;
        if (amount > 0) house->Refund_Money(amount);
        else house->Spend_Money(-amount);
        buildings_cash_display(building, amount);
        static int told = 0;
        if (small_logging() && told < 5) {
            ++told;
            fprintf(stderr, "ares: %s's upgrade %s produces %d\n", building->Class->Name(), upgrade->Name(), amount);
        }
    }
}

// ---- Deliver.BaseNormal ----

void skip_base_normal(BuildingClass *building)
{
    if (!building) return;
    *not_base.find_or_make(building) = true;
    if (small_logging()) fprintf(stderr, "ares: Deliver.BaseNormal=no: %s is no base\n", building->Class ? building->Class->Name() : "?");
}

bool skips_base_normal(BuildingClass const *building)
{
    return building && not_base.size() && not_base.find(building);
}

// ---- TechnoClass::Draw_Text_Overlay ----

namespace {
// The CSF format with its %d (or %i, %u) replaced by the numbers in turn; wchar_t is 16 bits, so no swprintf.
wchar_t const *format_ints(wchar_t *out, int room, wchar_t const *format, int a, int b)
{
    int values[2] = {a, b}, used = 0, at = 0;
    for (int i = 0; format && format[i] && at < room - 1; ++i) {
        wchar_t c = format[i];
        if (c == L'%' && format[i + 1] == L'%') { out[at++] = L'%'; ++i; continue; }
        if (c == L'%') {
            int j = i + 1;
            while (format[j] && (format[j] == L'-' || format[j] == L'+' || (format[j] >= L'0' && format[j] <= L'9'))) ++j;
            if (format[j] == L'd' || format[j] == L'i' || format[j] == L'u') {
                char digits[16];
                snprintf(digits, sizeof digits, "%d", used < 2 ? values[used] : 0);
                ++used;
                for (int k = 0; digits[k] && at < room - 1; ++k) out[at++] = (wchar_t)digits[k];
                i = j;
                continue;
            }
        }
        out[at++] = c;
    }
    out[at] = 0;
    return out;
}
}  // namespace

// The text over a selected techno its owner, an ally or a spy's house sees (NULL: none).
wchar_t const *extra_info_text(TechnoClass const *techno, wchar_t *buffer, int room)
{
    if (!techno) return NULL;
    HouseClass *owner = techno->House;
    BuildingTypeClass const *type = techno->Fetch_RTTI() == RTTI_BUILDING ? ((BuildingClass const *)techno)->Class : NULL;
    bool show = PlayerPtr && owner && PlayerPtr->Is_Ally(owner);
    wchar_t const *text = NULL;
    if (type && fakes.size() && fakes.find((AbstractTypeClass const *)type)) {
        text = StringTable::LoadString("TXT_FAKE", NULL, __FILE__, __LINE__);
    } else if (type && type->Power > 0) {
        text = format_ints(buffer, room, StringTable::LoadString("TXT_POWER_DRAIN2", NULL, __FILE__, __LINE__),
            owner->Power_Output(), owner->Power_Drain());
    } else if (type && type->Capacity > 0 && !show) {
        text = format_ints(buffer, room, StringTable::LoadString("TXT_MONEY_FORMAT_1", NULL, __FILE__, __LINE__),
            owner->Available_Money(), 0);
    } else if (techno->IsLeader && show) {
        text = StringTable::LoadString(type && type->Width() == 1 ? "TXT_PRI" : "TXT_PRIMARY", NULL, __FILE__, __LINE__);
    }
    if (text && small_logging()) {
        static int told = 0;
        if (told < 5) {
            ++told;
            char narrow[64];
            int i = 0;
            for (; text[i] && i < 63; ++i) narrow[i] = text[i] < 128 ? (char)text[i] : '?';
            narrow[i] = 0;
            fprintf(stderr, "ares: extra info over %s: %s\n", type_name(techno->Techno_Type_Class()), narrow);
        }
    }
    return text;
}

// ---- OverlayTypeClass::Get_Radar_Color ----
RGBClass overlay_radar_color(OverlayTypeClass const *overlay)
{
    static int told = 0;
    if (small_logging() && told < 3) {
        ++told;
        fprintf(stderr, "ares: overlay %s radar color %d,%d,%d\n", overlay->Name(), overlay->RadarColor.Get_Red(),
            overlay->RadarColor.Get_Green(), overlay->RadarColor.Get_Blue());
    }
    return overlay->RadarColor;
}

// ---- NewTheater for any letter (FUN_005F96B0) ----
bool theater_any_letter(char const *name, char first)
{
    if (!(first >= 'a' && first <= 'z')) return false;
    char second = name && name[0] ? (char)tolower((unsigned char)name[1]) : 0;
    static int told = 0;
    if (small_logging() && told < 5 && (second == 'a' || second == 't')) {
        ++told;
        fprintf(stderr, "ares: NewTheater: %s takes the theater's letter\n", name);
    }
    return true;
}

// ---- ObjectTypeClass::Who_Can_Build_Me: BuiltAt= / Factory.ExplicitOnly= ----
bool factory_serves(ObjectTypeClass const *type, BuildingClass const *factory)
{
    if (!type || !factory || !factory->Class) return true;
    RTTIType rtti = type->Fetch_RTTI();
    if (rtti != RTTI_UNITTYPE && rtti != RTTI_INFANTRYTYPE && rtti != RTTI_AIRCRAFTTYPE && rtti != RTTI_BUILDINGTYPE) return true;
    if (rtechno_can_be_built_at((TechnoTypeClass const *)type, factory->Class)) return true;
    static int told = 0;
    if (small_logging() && told < 5) {
        ++told;
        fprintf(stderr, "ares: FindFactory: %s is not built at %s\n", type->Name(), factory->Class->Name());
    }
    return false;
}

// HouseClass::Can_Build, after the prerequisites (Antares HouseExt::PrereqValidate's HasFactory step): 1 a powered
// factory of the type's kind, navality and owners that BuiltAt= / Factory.ExplicitOnly= allow, -1 only an unpowered
// one, 0 none.
int factory_state(HouseClass const *house, TechnoTypeClass const *type)
{
    if (!house || !type) return 1;
    RTTIType rtti = type->Fetch_RTTI();
    if (rtti != RTTI_UNITTYPE && rtti != RTTI_INFANTRYTYPE && rtti != RTTI_AIRCRAFTTYPE && rtti != RTTI_BUILDINGTYPE) return 1;
    bool naval = rtti == RTTI_UNITTYPE && type->Naval;
    int owners = type->Get_Ownable();
    bool unpowered = false;
    for (int i = 0; i < house->Buildings.Count(); ++i) {
        BuildingClass *b = house->Buildings[i];
        if (!b || b->IsInLimbo || !b->Class) continue;
        if (b->Mission == MISSION_DECONSTRUCTION || b->MissionQueue == MISSION_DECONSTRUCTION) continue;
        if (b->Class->ToBuild != rtti || !(b->Class->Get_Ownable() & owners)) continue;
        if (b->Class->Naval != naval) continue;
        if (!factory_serves(type, b)) continue;
        if (!b->IsOn) { unpowered = true; continue; }
        return 1;
    }
    return unpowered ? -1 : 0;
}

// ---- temporal weapons ----

// TemporalClass::GetWarpPerStep: the damage of the owner's Temporal=yes weapon (-1: the game's choice).
int temporal_warp_damage(TechnoClass const *owner)
{
    if (!owner) return -1;
    TechnoTypeClass const *type = owner->Techno_Type_Class();
    if (!type) return -1;
    bool elite = owner->Veterancy.Is_Elite();
    for (int i = 0; i < TechnoTypeClass::MAX_WEAPONS; ++i) {
        WeaponTypeClass const *w = elite && type->EliteWeapons[i].Weapon ? type->EliteWeapons[i].Weapon : type->Weapons[i].Weapon;
        if (w && w->WarheadPtr && w->WarheadPtr->Temporal) {
            static int told = 0;
            if (small_logging() && told < 3) {
                ++told;
                fprintf(stderr, "ares: %s warps %d a step (weapon slot %d)\n", type->Name(), w->Attack, i);
            }
            return w->Attack;
        }
    }
    return -1;
}

// TemporalClass::CanWarpTarget: the UNWARPABLE ability.
bool temporal_unwarpable(TechnoClass const *target)
{
    if (!target || !techno_has_ability(target, 3)) return false;
    static int told = 0;
    if (small_logging() && told < 3) {
        ++told;
        fprintf(stderr, "ares: %s is unwarpable\n", type_name(target->Techno_Type_Class()));
    }
    return true;
}

// ---- object lifetime and saves ----

void small_techno_removed(TechnoClass const *techno)
{
    BuildingClass const *b = static_cast<BuildingClass const *>(static_cast<void const *>(techno));
    if (cash_ups.size()) cash_ups.remove(b);
    if (not_base.size()) not_base.remove(b);
}

void small_after_load()
{
    cash_ups.clear();
    not_base.clear();
}

int small_save(SaveOut &out)
{
    int count = (int)cash_ups.size() + (int)not_base.size();
    out.i32((int)cash_ups.size());
    cash_ups.each([&](BuildingClass const *b, CashUp *e) {
        out.techno(b);
        for (int i = 0; i < 3; ++i) out.i32(e->due[i] ? e->due[i] - Frame : 0);
    });
    out.i32((int)not_base.size());
    not_base.each([&](BuildingClass const *b, bool *) { out.techno(b); });
    return count;
}

int small_load(SaveIn &in)
{
    int restored = 0;
    int count = in.i32();
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        int due[3];
        for (int i = 0; i < 3; ++i) due[i] = in.i32();
        if (!techno || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        CashUp *e = cash_ups.find_or_make((BuildingClass *)techno);
        for (int i = 0; i < 3; ++i) e->due[i] = due[i] ? Frame + due[i] : 0;
        ++restored;
    }
    count = in.i32();
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        if (!techno || !in.ok || techno->Fetch_RTTI() != RTTI_BUILDING) continue;
        *not_base.find_or_make((BuildingClass *)techno) = true;
        ++restored;
    }
    return restored;
}

}  // namespace ares
