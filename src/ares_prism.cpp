// SPDX-License-Identifier: BSD-4-Clause
// Ares's prism forwarding in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/BuildingType/PrismForward.cpp, Ext/Building/PrismForward.cpp,
// Ext/Building/Hooks.Prism.cpp BuildingClass_Mi_Attack_IsPrism 0x44B2FE, BuildingClass_CanFire_PrismForward
// 0x447FAE, BuildingClass_Update_Prism 0x4503F0, BuildingClass_FireLaser 0x44ABD0, and the clean-up hooks
// 0x4424EF, 0x447113, 0x448277, 0x71AF76, 0x70FD9A, 0x454B3D, 0x44EBF0; Ext/WeaponType/Hooks.cpp
// TechnoClass_Fire_IsLaser 0x6FF4DE's prism part), Copyright (c) 2008+, All Ares Contributors.
//   [BuildingType]
//   PrismForwarding=yes|no|forward|attack   a prism tower: yes both fires and supports, forward only
//                       supports, attack only fires (default: yes for [General] PrismType=, else no).
//   PrismForwarding.Targets=<types>          the building types it supports (default: its own type).
//   PrismForwarding.MaxFeeds=                how many towers may feed this one directly (-1 no limit;
//                                            default [General] PrismSupportMax=).
//   PrismForwarding.MaxChainLength=          the longest branch behind the firing tower (1; -1 no limit).
//   PrismForwarding.MaxNetworkSize=          the most towers in one network ([General] PrismSupportMax=).
//   PrismForwarding.SupportModifier=         % damage each supporting tower adds ([General]
//                                            PrismSupportModifier=).
//   PrismForwarding.DamageAdd=               flat damage each supporting tower adds (0).
//   PrismForwarding.Intensity=               beam thickness change when supported: negative adds its
//                                            absolute value once, positive adds it per chain link (-2).
//   PrismForwarding.ChargeDelay=             frames to delay charging per backward chain link (1).
//   PrismForwarding.ToAllies=yes             may support allied towers (no).
//   PrismForwarding.BreakSupport=yes         a charging support tower may break off and fire itself (no).
//   PrismForwarding.SupportWeapon=, .EliteSupportWeapon=  the support beam's weapon (laser, rad beam or
//                                            electric bolt, its Report and ROF and Range/MinimumRange);
//                                            put in the first free weapon slot from 3 up. Unset: the
//                                            game's house-coloured laser, [General] PrismSupportDuration/
//                                            PrismSupportDelay, range Primary + 1 cell.
// Mental Omega: ATESLA (the [General] PrismType, so enabled without PrismForwarding=; chain 3) and GAHYBR
// (Hybrid Tower, PrismForwarding=yes, chain 6, electric bolt support beam); both ToAllies, BreakSupport.
// With Ares on, the game's own prism code never runs: a building is a prism tower only through this.
// Not ported: Operator= (not in this port: every tower counts as operated), the support bolt's link to
// its tower (Ares TechnoExt MyBolt), Beam.IsHouseColor on a support rad beam. The networks are not saved:
// prism_clear() drops them after a load (a charging master then fires unboosted, a slave goes idle).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "rules.h"
#include "_rules.h"
#include "scenario.h"
#include "object.h"
#include "techno.h"
#include "techtype.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "house.h"
#include "weapon.h"
#include "warhead.h"
#include "laser.h"
#include "ebolt.h"
#include "radbeam.h"
#include "voc.h"
#include "rgb.h"
#include "ext_map.h"
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { PRISM_NO, PRISM_YES, PRISM_FORWARD, PRISM_ATTACK };
enum { STAGE_IDLE = 0, STAGE_MASTER = 1, STAGE_SLAVE = 2 };
int const UNSET = INT_MIN;

struct PrismType {
    int enabled = PRISM_NO;
    BuildingTypeClass const **targets = nullptr;
    int target_count = 0;
    int max_feeds = UNSET;
    int max_chain_length = 1;
    int max_network_size = UNSET;
    int support_modifier = UNSET;
    int damage_add = 0;
    int intensity = -2;
    int charge_delay = 1;
    bool to_allies = false;
    bool break_support = false;
    int support_index = -1;
    int elite_support_index = -1;

    ~PrismType() { free(targets); }
    bool can_attack() const { return enabled == PRISM_YES || enabled == PRISM_ATTACK; }
    bool can_forward() const { return enabled == PRISM_YES || enabled == PRISM_FORWARD; }
    int feeds() const { return max_feeds != UNSET ? max_feeds : Rule->PrismSupportMax; }
    int network() const { return max_network_size != UNSET ? max_network_size : Rule->PrismSupportMax; }
    int modifier() const { return support_modifier != UNSET ? support_modifier : Rule->PrismSupportModifier; }
    bool targets_type(BuildingTypeClass const *type) const
    {
        for (int i = 0; i < target_count; ++i)
            if (targets[i] == type) return true;
        return false;
    }
    void add_target(BuildingTypeClass const *type)
    {
        targets = (BuildingTypeClass const **)realloc(targets, sizeof *targets * (target_count + 1));
        targets[target_count++] = type;
    }
};
ExtMap<BuildingTypeClass, PrismType> types;

// One tower's place in a network (Antares BuildingExt::cPrismForwarding).
struct PrismLink {
    BuildingClass **senders = nullptr;  // the towers feeding this one
    int sender_count = 0, sender_cap = 0;
    BuildingClass *support_target = nullptr;  // the tower this one feeds
    int charge_delay = 0;
    int damage_reserve = 0;
    double modifier_reserve = 0.0;

    ~PrismLink() { free(senders); }
    int find(BuildingClass const *b) const
    {
        for (int i = 0; i < sender_count; ++i)
            if (senders[i] == b) return i;
        return -1;
    }
    void add(BuildingClass *b)
    {
        if (sender_count == sender_cap) {
            sender_cap = sender_cap ? sender_cap * 2 : 8;
            senders = (BuildingClass **)realloc(senders, sizeof *senders * sender_cap);
        }
        senders[sender_count++] = b;
    }
    bool remove(BuildingClass const *b)
    {
        int i = find(b);
        if (i < 0) return false;
        memmove(&senders[i], &senders[i + 1], sizeof *senders * (sender_count - i - 1));
        --sender_count;
        return true;
    }
};
ExtMap<BuildingClass, PrismLink> links;

bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

void say(int &told, int most, char const *format, ...) __attribute__((format(printf, 3, 4)));
void say(int &told, int most, char const *format, ...)
{
    if (!logging() || told >= most) return;
    ++told;
    va_list args;
    va_start(args, format);
    fputs("ares: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}
int told_read, told_master, told_support, told_fire, told_break, told_remove;

PrismType const *type_of(BuildingClass const *b) { return b ? types.find(b->Class) : nullptr; }
PrismLink *link_of(BuildingClass const *b) { return links.find(b); }
PrismLink *make_link(BuildingClass const *b) { return links.find_or_make(b); }

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[8];
    return ini.Get_String(section, key, "", text, sizeof text) > 0;
}

double distance(Coord const &a, Coord const &b)
{
    double dx = (double)a.X - b.X, dy = (double)a.Y - b.Y, dz = (double)a.Z - b.Z;
    return sqrt(dx * dx + dy * dy + dz * dz);
}

// The special (charging) animation, as BuildingClass::Start_Delayed_Fire plays it (Ares
// DestroyNthAnim(Active) + PlayNthAnim(Special), only when the type has one).
void start_charge_anim(BuildingClass *b)
{
    BuildingTypeClass const *type = b->Class;
    if (!type->AnimData[BANIM_SPECIAL_ONE].Anim[0]) return;
    b->End_Anim(BANIM_ACTIVE_ONE);
    bool damaged = b->HealthRatio <= Rule->ConditionYellow;
    char const *name = damaged ? type->AnimData[BANIM_SPECIAL_ONE].AnimDamaged : type->AnimData[BANIM_SPECIAL_ONE].Anim;
    if (name && *name) b->PlayAnim(name, BANIM_SPECIAL_ONE, damaged, false, 0);
}

// Antares cPrismForwarding::SetSupportTarget.
void set_support_target(BuildingClass *b, BuildingClass *target)
{
    PrismLink *link = link_of(b);
    BuildingClass *old = link ? link->support_target : nullptr;
    if (old == target) return;
    if (old) {
        PrismLink *old_link = link_of(old);
        if (!old_link || !old_link->remove(b) ) say(told_remove, 4, "prism %p was not a sender of %p", (void *)b, (void *)old);
    }
    if (!link) link = make_link(b);
    link->support_target = target;
    if (target) {
        PrismLink *t = make_link(target);
        if (t->find(b) < 0) t->add(b);
    }
}

// Antares cPrismForwarding::RemoveAllSenders.
void remove_all_senders(BuildingClass *b)
{
    PrismLink *link = link_of(b);
    if (!link) return;
    for (int i = link->sender_count; i; --i) {
        if (i > link->sender_count) continue;
        if (BuildingClass *sender = link->senders[i - 1]) set_support_target(sender, nullptr);
    }
    link->sender_count = 0;
}

// Antares cPrismForwarding::RemoveFromNetwork.
void remove_from_network(BuildingClass *b, bool cease)
{
    PrismLink *link = link_of(b);
    if ((link && link->charge_delay) || cease) {
        if (link) {
            link->charge_delay = 0;
            link->modifier_reserve = 0.0;
            link->damage_reserve = 0;
        }
        b->PrismStage = STAGE_IDLE;
        b->DelayBeforeFiring = 0;
    }
    if (!link) return;
    set_support_target(b, nullptr);
    for (int i = link->sender_count; i; --i) {
        if (i > link->sender_count) continue;
        if (BuildingClass *sender = link->senders[i - 1]) remove_from_network(sender, false);
    }
}

// The support weapon slot for this tower's veterancy (Ares: the slot is per veterancy, the weapon is
// always taken from the type's non-elite list).
WeaponTypeClass *support_weapon(BuildingClass const *b, PrismType const *pt, int *index)
{
    int idx = -1;
    if (pt) idx = b->Veterancy.Is_Elite() ? pt->elite_support_index : pt->support_index;
    if (index) *index = idx;
    return idx >= 0 && idx < TechnoTypeClass::MAX_WEAPONS ? (WeaponTypeClass *)b->Class->Weapons[idx].Weapon : nullptr;
}

// Antares cPrismForwarding::ValidateSupportTower.
bool validate_support(BuildingClass *master, BuildingClass *target, BuildingClass *slave)
{
    if (!slave->IsActive) return false;
    PrismType const *st = type_of(slave);
    if (!st || !st->can_forward()) return false;
    MissionType mission = slave->Get_Mission();
    if ((int)slave->Arm > 0 || slave == target || slave->DelayBeforeFiring || slave->IsBeingDrained() ||
        slave->IsBeingWarpedOut() || mission == MISSION_ATTACK || mission == MISSION_CONSTRUCTION ||
        mission == MISSION_DECONSTRUCTION || !slave->IsPowerOnline() || slave->IsUnderEMP())
        return false;
    // Ares TechnoExt::IsPowered: a PoweredUnit needs a live building that powers its type.
    if (slave->Class->PoweredUnit) {
        bool powered = false;
        DynamicVectorClass<BuildingClass *> &own = slave->House->Buildings;
        for (int i = 0; i < own.Count() && !powered; ++i) {
            BuildingClass *p = own[i];
            powered = p && p->Class->PowersUnit == (void const *)slave->Class && p->RegisteredAsPoweredUnitSource && !p->IsUnderEMP();
        }
        if (!powered) return false;
    }
    if (!st->targets_type(target->Class)) return false;
    HouseClass *mh = master->House, *th = target->House, *sh = slave->House;
    if (!((sh == th && sh == mh) || (st->to_allies && sh->Is_Ally(th) && sh->Is_Ally(mh)))) return false;
    int dist = (int)distance(target->Render_Coord(), slave->Render_Coord());
    int range = 0;
    if (WeaponTypeClass *w = support_weapon(slave, st, nullptr)) {
        if (dist < w->MinimumRange) return false;
        range = w->Range;
    }
    if (range == 0) {
        if (WeaponTypeClass const *primary = slave->Class->Weapons[0].Weapon) range = primary->Range + 256;
    }
    return range < 0 || dist <= range;
}

struct Candidate { BuildingClass *tower; int distance; };

// Antares cPrismForwarding::AcquireSlaves_SingleStage.
int acquire_single(BuildingClass *master, BuildingClass *target, int chain, int &network_size, int &longest)
{
    PrismType const *mt = type_of(master);
    PrismType const *tt = type_of(target);
    int max_feeds = tt ? tt->feeds() : Rule->PrismSupportMax;
    int max_network = mt->network();
    int max_chain = mt->max_chain_length;
    if (max_feeds == 0 || (max_chain != -1 && max_chain < chain) || (max_network != -1 && max_network <= network_size))
        return 0;

    Coord mine = target->Render_Coord();
    int count = ::Buildings.Count();
    Candidate *list = (Candidate *)malloc(sizeof(Candidate) * (count ? count : 1));
    int n = 0;
    for (int i = 0; i < count; ++i) {
        BuildingClass *slave = ::Buildings[i];
        if (!slave || !validate_support(master, target, slave)) continue;
        int d = (int)distance(mine, slave->Render_Coord());
        int at = n;  // stable insertion by distance
        while (at > 0 && list[at - 1].distance > d) {
            list[at] = list[at - 1];
            --at;
        }
        list[at].tower = slave;
        list[at].distance = d;
        ++n;
    }

    int feeds = 0;
    for (int i = 0; i < n; ++i) {
        if (max_feeds != -1 && feeds >= max_feeds) break;
        if (max_network != -1 && network_size >= max_network) break;
        BuildingClass *slave = list[i].tower;
        ++feeds;
        ++network_size;
        Coord flh = target->Fire_Coord(0, Coord(0, 0, 0));
        slave->DelayBeforeFiring = slave->Class->DelayedFireDelay;
        slave->PrismStage = STAGE_SLAVE;
        slave->PrismTargetCoords = flh;
        set_support_target(slave, target);
        say(told_support, 8, "prism %s supports %s (chain %d)", slave->Class->Name(), target->Class->Name(), chain);
    }
    free(list);
    if (feeds != 0 && chain > longest) ++longest;
    return feeds;
}

// Antares cPrismForwarding::AcquireSlaves_MultiStage: one stage over every branch at once, so the
// network prefers several short chains to one long one.
int acquire_multi(BuildingClass *master, BuildingClass *target, int stage, int chain, int &network_size, int &longest)
{
    if (stage == 0) return acquire_single(master, target, chain + 1, network_size, longest);
    int slaves = 0;
    PrismLink *link = link_of(target);
    // by index: senders grow while this runs.
    for (int i = 0; link && i < link->sender_count; ++i)
        slaves += acquire_multi(master, link->senders[i], stage - 1, chain + 1, network_size, longest);
    return slaves;
}

// Antares cPrismForwarding::SetChargeDelay_Get / _Set / SetChargeDelay.
void charge_delay_get(BuildingClass *tower, int chain, int end, int longest, unsigned *cdelay, unsigned *fdelay)
{
    if (chain == end) {
        if (chain != longest) {
            PrismType const *pt = type_of(tower);
            unsigned delay = (pt ? pt->charge_delay : 1) + cdelay[chain + 1];
            if (delay > cdelay[chain]) cdelay[chain] = delay;
        }
        if ((unsigned)tower->DelayBeforeFiring > fdelay[chain]) fdelay[chain] = tower->DelayBeforeFiring;
    } else if (PrismLink *link = link_of(tower)) {
        for (int i = 0; i < link->sender_count; ++i) charge_delay_get(link->senders[i], chain + 1, end, longest, cdelay, fdelay);
    }
}

void charge_delay_set(BuildingClass *tower, int chain, unsigned const *cdelay, unsigned const *fdelay, int longest)
{
    PrismLink *link = make_link(tower);
    link->charge_delay = (int)((fdelay[chain] - tower->DelayBeforeFiring) + cdelay[chain]);
    tower->SupportingPrisms = longest - chain;
    if (link->charge_delay == 0) start_charge_anim(tower);
    for (int i = 0; i < link->sender_count; ++i) charge_delay_set(link->senders[i], chain + 1, cdelay, fdelay, longest);
}

void set_charge_delay(BuildingClass *master, int longest)
{
    unsigned *cdelay = (unsigned *)calloc(longest + 1, sizeof(unsigned));
    unsigned *fdelay = (unsigned *)calloc(longest + 1, sizeof(unsigned));
    for (int end = longest; end >= 0; --end) charge_delay_get(master, 0, end, longest, cdelay, fdelay);
    charge_delay_set(master, 0, cdelay, fdelay, longest);
    free(cdelay);
    free(fdelay);
}

// Antares cPrismForwarding::GetUnusedWeaponSlot: slots 3 to 13 (2..12). A slot already holding this
// weapon is taken again (the port re-reads types after a load, when the slot is already filled).
int unused_weapon_slot(BuildingTypeClass *type, bool elite, WeaponTypeClass const *weapon)
{
    for (int i = 2; i < 13; ++i) {
        WeaponTypeClass const *w = elite ? type->EliteWeapons[i].Weapon : type->Weapons[i].Weapon;
        if (!w || w == weapon) return i;
    }
    return -1;
}

void read_support_weapon(BuildingTypeClass *type, CCINIClass &ini, int &setting, char const *key, bool elite)
{
    char name[64];
    if (!ini.Get_String(type->Name(), key, "", name, sizeof name) || !name[0]) return;
    WeaponTypeClass *weapon = WeaponTypeClass::Find_Or_Make(name);
    if (!weapon) return;
    int idx = setting != -1 ? setting : unused_weapon_slot(type, elite, weapon);
    if (idx == -1) {
        fprintf(stderr, "ares: BuildingType [%s] is a Prism Tower however there are no free weapon slots to assign the %ssupport weapon to.\n",
                type->Name(), elite ? "elite " : "");
        return;
    }
    setting = idx;
    if (!weapon->WarheadPtr) {
        WarheadTypeClass const *super = Rule->C4Warhead;
        if (!super) super = WarheadTypeClass::From_Name("Super");
        weapon->WarheadPtr = super;
    }
    weapon->NeverUse = true;
    YRWeaponDataStruct &slot = elite ? type->EliteWeapons[idx] : type->Weapons[idx];
    slot.Weapon = weapon;
    // Ares: Weapon[13 + elite]'s FLH (taken as AlternateFLH0/1), else [Elite]Primary's.
    TPoint3D<int> flh = type->Weapons[13 + (elite ? 1 : 0)].FireFLH;
    if (flh.X == 0 && flh.Y == 0 && flh.Z == 0) flh = elite ? type->EliteWeapons[0].FireFLH : type->Weapons[0].FireFLH;
    slot.FireFLH = flh;
}
}  // namespace

// TechnoTypeClass::Read_INI's end, for building types (Antares cPrismForwarding::Initialize and
// LoadFromINIFile).
void prism_read_type(TechnoTypeClass const &techno, CCINIClass &ini)
{
    if (techno.Fetch_RTTI() != RTTI_BUILDINGTYPE) return;
    BuildingTypeClass *type = (BuildingTypeClass *)&techno;
    char const *section = type->Name();
    PrismType *pt = types.find(type);
    if (!pt) {
        if (type != Rule->PrismType && !has(ini, section, "PrismForwarding")) return;
        pt = types.find_or_make(type);
        pt->enabled = type == Rule->PrismType ? PRISM_YES : PRISM_NO;
        pt->add_target(type);
    }
    char text[32];
    if (ini.Get_String(section, "PrismForwarding", "", text, sizeof text) && text[0]) {
        if (!strcasecmp(text, "yes") || !strcasecmp(text, "true")) pt->enabled = PRISM_YES;
        else if (!strcasecmp(text, "forward")) pt->enabled = PRISM_FORWARD;
        else if (!strcasecmp(text, "attack")) pt->enabled = PRISM_ATTACK;
        else if (!strcasecmp(text, "no") || !strcasecmp(text, "false")) pt->enabled = PRISM_NO;
    }
    if (pt->enabled == PRISM_NO) return;

    char list[512];
    if (ini.Get_String(section, "PrismForwarding.Targets", "", list, sizeof list) && list[0]) {
        pt->target_count = 0;
        for (char *p = list; *p;) {
            char *end = strchr(p, ',');
            if (end) *end = 0;
            while (*p == ' ' || *p == '\t') ++p;
            for (char *q = p + strlen(p); q > p && (q[-1] == ' ' || q[-1] == '\t');) *--q = 0;
            if (*p && strcasecmp(p, "<none>") && strcasecmp(p, "none")) {
                if (BuildingTypeClass *t = BuildingTypeClass::Find_Or_Make(p)) pt->add_target(t);
            }
            if (!end) break;
            p = end + 1;
        }
    }
    pt->max_feeds = ini.Get_Int(section, "PrismForwarding.MaxFeeds", pt->max_feeds);
    pt->max_chain_length = ini.Get_Int(section, "PrismForwarding.MaxChainLength", pt->max_chain_length);
    pt->max_network_size = ini.Get_Int(section, "PrismForwarding.MaxNetworkSize", pt->max_network_size);
    pt->support_modifier = ini.Get_Int(section, "PrismForwarding.SupportModifier", pt->support_modifier);
    pt->damage_add = ini.Get_Int(section, "PrismForwarding.DamageAdd", pt->damage_add);
    pt->to_allies = ini.Get_Bool(section, "PrismForwarding.ToAllies", pt->to_allies);
    pt->break_support = ini.Get_Bool(section, "PrismForwarding.BreakSupport", pt->break_support);
    pt->intensity = ini.Get_Int(section, "PrismForwarding.Intensity", pt->intensity);
    pt->charge_delay = ini.Get_Int(section, "PrismForwarding.ChargeDelay", pt->charge_delay);
    if (pt->charge_delay < 1) {
        fprintf(stderr, "ares: [Developer Error] %s has an invalid PrismForwarding.ChargeDelay (%d), overriding to 1.\n", section, pt->charge_delay);
        pt->charge_delay = 1;
    }
    read_support_weapon(type, ini, pt->support_index, "PrismForwarding.SupportWeapon", false);
    read_support_weapon(type, ini, pt->elite_support_index, "PrismForwarding.EliteSupportWeapon", true);
    say(told_read, 6, "prism tower %s: mode %d, chain %d, allies %d, break %d, support slot %d/%d", section, pt->enabled,
        pt->max_chain_length, pt->to_allies, pt->break_support, pt->support_index, pt->elite_support_index);
}

void prism_type_removed(AbstractTypeClass const *type) { types.remove((BuildingTypeClass const *)type); }

// BuildingClass::Do_MISSION_ATTACK, FIRE_OK (Antares BuildingClass_Mi_Attack_IsPrism 0x44B2FE): true when
// the building is an Ares prism tower that may fire (the caller then runs prism_mission_attack).
bool prism_can_attack(BuildingTypeClass const *type)
{
    PrismType const *pt = types.find(type);
    return pt && pt->can_attack();
}

void prism_mission_attack(BuildingClass *b)
{
    BuildingTypeClass const *type = b->Class;
    if (b->PrismStage == STAGE_IDLE) {
        b->PrismStage = STAGE_MASTER;
        b->DelayBeforeFiring = type->DelayedFireDelay;
        b->PrismTargetCoords.X = (type->Weapons[1].Weapon && b->IsOverpowered) ? 1 : 0;
        b->PrismTargetCoords.Y = b->PrismTargetCoords.Z = 0;
        PrismLink *link = make_link(b);
        link->modifier_reserve = 0.0;
        link->damage_reserve = 0;
        int longest = 0, network = 0, stage = 0;
        while (acquire_multi(b, b, stage++, 0, network, longest) != 0) {}
        set_charge_delay(b, longest);
        say(told_master, 8, "prism %s charges as master: %d supporting towers, longest chain %d", type->Name(), network, longest);
    } else if (b->PrismStage == STAGE_SLAVE) {
        // a supporting tower breaks off at the last moment to fire itself (BreakSupport).
        b->PrismStage = STAGE_MASTER;
        b->PrismTargetCoords.X = (type->Weapons[1].Weapon && b->IsOverpowered) ? 1 : 0;
        b->PrismTargetCoords.Y = b->PrismTargetCoords.Z = 0;
        PrismLink *link = make_link(b);
        link->modifier_reserve = 0.0;
        link->damage_reserve = 0;
        set_support_target(b, nullptr);
        say(told_break, 4, "prism %s breaks support to fire itself", type->Name());
    }
}

// BuildingClass::Can_Fire's DelayBeforeFiring test (Antares BuildingClass_CanFire_PrismForward 0x447FAE):
// true while it is charging, except a supporting tower that may break support.
bool prism_busy_charging(BuildingClass const *b)
{
    if (b->DelayBeforeFiring <= 0) return false;
    PrismType const *pt = type_of(b);
    if (pt && pt->can_attack() && b->PrismStage == STAGE_SLAVE && pt->break_support) return false;
    return true;
}

// BuildingClass::Run_Delayed_Fire, all of it (Antares BuildingClass_Update_Prism 0x4503F0).
void prism_delayed_fire(BuildingClass *b)
{
    int stage = b->PrismStage;
    if (stage == STAGE_IDLE) return;
    PrismLink *link = link_of(b);
    if (link && link->charge_delay > 0) {
        // still waiting for the towers behind it; not charging yet
        if (--link->charge_delay <= 0) start_charge_anim(b);
        return;
    }
    if (--b->DelayBeforeFiring > 0) return;
    PrismType const *pt = type_of(b);
    if (stage == STAGE_SLAVE) {
        if (BuildingClass *target = link ? link->support_target : nullptr) {
            PrismLink *t = make_link(target);
            t->modifier_reserve += (pt ? pt->modifier() : Rule->PrismSupportModifier) + link->modifier_reserve;
            t->damage_reserve += (pt ? pt->damage_add : 0) + link->damage_reserve;
            b->FireLaser(Coord(b->PrismTargetCoords));
        }
    }
    if (stage == STAGE_MASTER) {
        if (AbstractClass *target = b->TarCom) {
            if (b->Can_Fire(target, b->PrismTargetCoords.X, true) == FIRE_OK) {
                if (BulletClass *bullet = b->Fire_At(target, b->PrismTargetCoords.X)) {
                    double reserve = link ? link->modifier_reserve : 0.0;
                    int add = (pt ? pt->damage_add : 0) + (link ? link->damage_reserve : 0);
                    bullet->DamageMultiplier = (int)((reserve + 100) * 256) / 100;
                    bullet->Strength += add;
                    if (reserve != 0.0 || add != 0)
                        say(told_fire, 8, "prism %s fires supported: damage x%.2f %+d (chain %d)", b->Class->Name(),
                            (reserve + 100) / 100, add, b->SupportingPrisms);
                }
            }
        }
    }
    // this tower's job is done: go idle
    if (link) {
        link->modifier_reserve = 0.0;
        link->damage_reserve = 0;
        remove_all_senders(b);
        set_support_target(b, nullptr);
    }
    b->SupportingPrisms = 0;
    b->PrismStage = STAGE_IDLE;
}

// BuildingClass::FireLaser, all of it (Antares BuildingClass_FireLaser 0x44ABD0): the support beam.
void prism_fire_laser(BuildingClass *b, Coord const &target)
{
    PrismType const *pt = type_of(b);
    Coord source = b->Fire_Coord(0, Coord(0, 0, 0));
    RGBClass const blank(0, 0, 0);
    int idx = -1;
    WeaponTypeClass *weapon = support_weapon(b, pt, &idx);
    LaserDrawClass *laser = nullptr;
    if (weapon) {
        if (weapon->IsLaser) {
            if (weapon->IsHouseColor)
                laser = new (ra2port::factory_alloc) LaserDrawClass(source, target, 0, true, b->House->LaserColor, blank, blank, weapon->LaserDuration, false, true, 1.0f, 0.0f);
            else
                laser = new (ra2port::factory_alloc) LaserDrawClass(source, target, 0, true, weapon->LaserInnerColor, weapon->LaserOuterColor, weapon->LaserOuterSpread, weapon->LaserDuration, false, true, 1.0f, 0.0f);
            if (laser) {
                laser->IsHouseColor = weapon->IsHouseColor;
                laser->Thickness = 3;
                laser_created(laser, weapon);  // LaserThickness=, when set
            }
        }
        if (weapon->IsRadBeam) {
            if (RadBeam *beam = RadBeam::Allocate(1)) {
                beam->Set_Source(source);
                beam->Set_Target(target);
                WarheadTypeClass const *wh = weapon->WarheadPtr;
                beam->Set_Color(wh && wh->Temporal ? Rule->ChronoBeamColor : Rule->RadColor);
                beam->Set_Period(15);
                beam->Set_Amplitude(40.0);
                weapon_rad_beam(weapon, beam);  // Beam.Color/.Duration/.Amplitude, when set
            }
        }
        if (weapon->IsElectricBolt) {
            if (EBolt *bolt = new EBolt()) {
                bolt->WeaponSlot = idx;
                bolt->AlternateColor = weapon->IsAlternateColor;
                ebolt_created(bolt, weapon);
                bolt->Fire(source, target, 0);
            }
        }
        if (weapon->Sound.Count() > 0) {
            int sound = weapon->Sound[Scen->RandomNumber(0, weapon->Sound.Count() - 1)];
            if (sound != -1) VocClass::PlayAt(sound, source, NULL);
        }
        b->Arm = weapon->ROF;
    } else {
        laser = new (ra2port::factory_alloc) LaserDrawClass(source, target, 0, true, b->House->LaserColor, blank, blank, Rule->PrismSupportDuration, false, true, 1.0f, 0.0f);
        if (laser) {
            laser->IsHouseColor = true;
            laser->Thickness = 3;
        }
        b->Arm = Rule->PrismSupportDelay;
    }
    if (laser && b->SupportingPrisms && pt) {
        if (pt->intensity < 0) laser->Thickness -= pt->intensity;
        else if (pt->intensity > 0) laser->Thickness += pt->intensity * b->SupportingPrisms;
        laser->IsSupported = laser->Thickness > 5;
    }
    b->SupportingPrisms = 0;
}

// TechnoClass::Fire's IsLaser block for a building (Antares TechnoClass_Fire_IsLaser 0x6FF4DE): a
// supported prism tower's beam is thicker (PrismForwarding.Intensity).
void prism_laser_intensity(BuildingClass const *b, LaserDrawClass *laser)
{
    PrismType const *pt = type_of(b);
    if (!laser || !pt || !pt->can_attack() || b->SupportingPrisms <= 0) return;
    if (pt->intensity < 0) laser->Thickness -= pt->intensity;
    else if (pt->intensity > 0) laser->Thickness += pt->intensity * b->SupportingPrisms;
    laser->IsSupported = true;
}

// The tower can no longer take part: destroyed, sold, limboed, warped, drained, unpowered
// (Antares RemoveFromNetwork(true) at 0x4424EF, 0x447113, 0x44EBF0, 0x71AF76, 0x70FD9A, 0x454B3D).
void prism_remove(BuildingClass *b, bool cease)
{
    if (b) remove_from_network(b, cease);
}

// BuildingClass::Captured (Antares BuildingClass_ChangeOwner_PrismForwardAndLeaveBomb 0x448277): a
// supporting tower keeps charging only if ToAllies and the new owner is allied to the tower it feeds
// and to the firing tower.
void prism_captured(BuildingClass *b, HouseClass *new_owner)
{
    PrismType const *pt = type_of(b);
    PrismLink *link = link_of(b);
    if (pt && pt->to_allies) {
        BuildingClass *first = link ? link->support_target : nullptr;
        if (!first) return;
        if (new_owner->Is_Ally(first->House)) {
            BuildingClass *last = first;
            for (PrismLink *l = link_of(last); l && l->support_target; l = link_of(last)) last = l->support_target;
            if (new_owner->Is_Ally(last->House)) return;
        }
    }
    remove_from_network(b, false);
}

// BuildingClass::~BuildingClass (Antares ~cPrismForwarding). Called whether or not Ares is on.
void prism_building_removed(BuildingClass *b)
{
    if (!link_of(b)) return;
    remove_from_network(b, true);
    // nothing else may point here now
    links.remove(b);
}

// After a load: the networks are not saved.
void prism_clear() { links.clear(); }
}  // namespace ares
