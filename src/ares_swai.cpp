// SPDX-License-Identifier: BSD-4-Clause
// Ares's superweapon behaviour shared by every superweapon type in the native Yuri's Revenge (ares/README.md),
// above all how the computer picks a target and fires: ported from Antares (vendor/antares/src/Ext/SWType/
// Body.cpp, Hooks.cpp, Hooks.Targeting.cpp, Hooks.Update.cpp; Misc/SWTypes.cpp NewSWType::GetTargetingData /
// CanFireAt; Misc/SWTypes/*.cpp Initialize, the per-type defaults; Ext/Team/Body.cpp FireIronCurtain;
// the game's TechnoClass::GetIonCannonValue, 0x50CBF0), Copyright (c) 2008+, All Ares Contributors.
//   The AI (HouseClass::AI_Super_Weapons, Antares HouseClass_Update_AI_TryFireSW 0x5098F0): every ready
//   superweapon (not one draining) of a computer house, and a human's SW.AutoFire=yes ones, picks a target by
//   SW.AITargeting= (none, nuke, lightningstorm, psychicdominator, paradrop, geneticmutator, forceshield,
//   notarget, offensive, stealth, self, base, multimissile, hunterseeker, enemybase, ironcurtain, attack,
//   lowpower, lowpowerattack, droppod, lightningrandom; the default is the type's own, e.g. ParaDrop for
//   UnitDelivery, Offensive for GenericWarhead) when SW.AITargeting.Constraints= (offensive_cell_clear,
//   defensive_cell_clear, enemy, lightningstorm_inactive, dominator_inactive, attacked, lowpower,
//   offensive_cell_set, defensive_cell_set) and SW.AITargeting.Preference= are met and it can pay
//   Money.Amount, then fires it there. The cell must suit SW.AIRequiresTarget= / SW.AIRequiresHouse= (the
//   mode's own by default), be in range of a launch site (SW.RangeMinimum/Maximum; EMPulse: the cannon's
//   weapon), within DesignatorRange of one of the owner's SW.Designators=, and out of InhibitorRange of every
//   enemy SW.Inhibitors= ([TechnoType] DesignatorRange= / InhibitorRange=, default Sight=).
//   The player: SW.RequiresTarget= / SW.RequiresHouse=, designators and inhibitors decide where a click may
//   fire (with SW.FireIntoShroud in ares_cursor.cpp); SW.ManualFire=no: the cameo does not fire; SW.Unstoppable:
//   a draining charge-drain superweapon cannot be switched off; SW.UseAITargeting=yes: clicking the cameo fires
//   it at the AI's target (no aiming), or Message.CannotFire if it cannot.
//   SW.Group= with SW.AITargeting=IronCurtain: the AI team script action "Iron Curtain" (its argument is the
//   group) fires such a superweapon at the team (Antares TeamClass_IronCurtain 0x6EFC70).
//   SW.ShowCameo=no: no sidebar cameo; SW.InitialReady=yes: ready as soon as it is first granted; SW.Shots=:
//   fired that often, the house loses it for good; SW.ChargeToDrainRatio= (else [General]'s);
//   SW.CreateRadarEvent= and SW.Sound= at the launch; SW.ActivationSound= and Message.Activate= when a
//   UnitDelivery arrives (others: super_activation_sound / super_print_activate for the per-type code);
//   Message.Abort= when a Lightning Storm or Psychic Dominator cannot start; Text.Ready= / Text.Charging= /
//   Text.Active= / Text.Preparing= / Text.Hold= on the cameo; SW.Range= and SW.AffectsTarget= kept for the
//   per-type effects (super_range, super_techno_affected). SW.TimerVisibility= (all): whose countdown the
//   player sees by the superweapon owner's relation to the player (Antares TacticalClass_Draw_TimerVisibility
//   0x6D49D1, SWTypeExt::IsTimerVisible; Mental Omega's campaign maps EHEAD, FREMNANT, SMELT).
//   EVA.Impatient= (clicking a cameo that is not ready; none by default), EVA.InsufficientFunds= and
//   Message.InsufficientFunds= (clicking one the player cannot pay for, or a drain that runs out of money),
//   EVA.SelectTarget= (picking the target); Money.DrainAmount= every Money.DrainDelay= frames while a
//   charge-drain superweapon drains (paid or, if negative, charged; out of money: it stops, Antares
//   SuperClass_Update_DrainMoney 0x6CBD6B); SW.AlwaysGranted=yes: the house has it without a building
//   (Antares GetSuperWeaponStatuses); SW.AnimationVisibility= (all; a Chronosphere's: team): who sees its
//   SW.Animation.
//   SW.VirtualCharge=yes: granted again, it counts as having charged ever since it was last fired (or since
//   the game began) (Antares SuperClass_Grant_InitialReady 0x6CB70C). SuperClass::SetOnHold is Ares's
//   (0x6CB4D0): a charge-drain superweapon put on hold while draining is switched off and its remaining drain
//   turns back into charge time; back on, it charges from the start (or is ready with SW.InitialReady= until
//   first fired). The per-type AbortFire of Ares's NewSWTypes is the Lightning Storm's and the Psychic
//   Dominator's (Message.Abort= above); the other types never abort.
// Not ported: SW.AITargeting.Preference's use by the per-type code beyond the AI.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "factory.h"
#include "foot.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "lightstorm.h"
#include "ion.h"
#include "map.h"
#include "revent.h"
#include "scheme.h"
#include "session.h"
#include "stringtable.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "aircraft.h"
#include "airctype.h"
#include "voc.h"
#include "vox.h"
#include "weapon.h"
#include "ccrand.h"
#include "ext_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

extern int DAT_007ED3D0[];   // CellSpread: how many cells each radius has (Antares CellSpread::NumCells)
namespace Unsorted { extern Cell CellSpreadTable[]; extern int CurrentFrame; }

namespace ares {
namespace {
// Antares Utilities/Enums.h.
enum Mode {
    M_NONE, M_NUKE, M_LIGHTNING_STORM, M_PSYCHIC_DOMINATOR, M_PARA_DROP, M_GENETIC_MUTATOR, M_FORCE_SHIELD,
    M_NO_TARGET, M_OFFENSIVE, M_STEALTH, M_SELF, M_BASE, M_MULTI_MISSILE, M_HUNTER_SEEKER, M_ENEMY_BASE,
    M_IRON_CURTAIN, M_ATTACK, M_LOW_POWER, M_LOW_POWER_ATTACK, M_DROP_POD, M_LIGHTNING_RANDOM, M_COUNT
};
char const *const mode_names[M_COUNT] = {
    "none", "nuke", "lightningstorm", "psychicdominator", "paradrop", "geneticmutator", "forceshield",
    "notarget", "offensive", "stealth", "self", "base", "multimissile", "hunterseeker", "enemybase",
    "ironcurtain", "attack", "lowpower", "lowpowerattack", "droppod", "lightningrandom"};
enum {
    C_OFFENSIVE_CELL_CLEAR = 0x1, C_DEFENSIVE_CELL_CLEAR = 0x2, C_ENEMY = 0x4, C_LIGHTNING_INACTIVE = 0x8,
    C_DOMINATOR_INACTIVE = 0x10, C_ATTACKED = 0x20, C_LOW_POWER = 0x40, C_OFFENSIVE_CELL_SET = 0x80,
    C_DEFENSIVE_CELL_SET = 0x100
};
enum { P_NONE, P_OFFENSIVE, P_DEFENSIVE };
enum {
    T_NONE = 0, T_LAND = 0x1, T_WATER = 0x2, T_EMPTY = 0x4, T_INFANTRY = 0x8, T_UNIT = 0x10, T_BUILDING = 0x20,
    T_ALL = 0xFF, T_CELLS = T_LAND | T_WATER, T_TECHNOS = T_INFANTRY | T_UNIT | T_BUILDING,
    T_CONTENTS = T_EMPTY | T_TECHNOS
};
enum { H_NONE = 0, H_OWNER = 1, H_ALLIES = 2, H_ENEMIES = 4, H_TEAM = 3, H_OTHERS = 6, H_ALL = 7 };

// Antares SWTypeExt::AITargetingModes, indexed by the mode.
struct ModeInfo { unsigned constraints; int preference; int target; int house; };
ModeInfo const modes[M_COUNT] = {
    {0, P_NONE, T_NONE, H_NONE},
    {C_ENEMY, P_OFFENSIVE, T_TECHNOS, H_ENEMIES},
    {C_ENEMY | C_LIGHTNING_INACTIVE, P_OFFENSIVE, T_TECHNOS, H_ENEMIES},
    {C_OFFENSIVE_CELL_CLEAR | C_ENEMY | C_DOMINATOR_INACTIVE, P_NONE, T_INFANTRY | T_UNIT, H_ALL},
    {0, P_OFFENSIVE, T_NONE, H_NONE},
    {C_OFFENSIVE_CELL_CLEAR, P_NONE, T_INFANTRY, H_ALL},
    {0, P_DEFENSIVE, T_NONE, H_NONE},
    {0, P_NONE, T_NONE, H_NONE},
    {C_ENEMY, P_NONE, T_TECHNOS, H_ENEMIES},
    {0, P_NONE, T_TECHNOS, H_ENEMIES},
    {0, P_NONE, T_NONE, H_NONE},
    {0, P_NONE, T_NONE, H_NONE},
    {C_ENEMY, P_OFFENSIVE, T_BUILDING, H_ENEMIES},
    {C_ENEMY, P_NONE, T_NONE, H_NONE},
    {C_ENEMY, P_NONE, T_NONE, H_NONE},
    {0, P_NONE, T_NONE, H_NONE},
    {C_ATTACKED, P_NONE, T_NONE, H_NONE},
    {C_LOW_POWER, P_NONE, T_NONE, H_NONE},
    {C_ATTACKED | C_LOW_POWER, P_NONE, T_NONE, H_NONE},
    {C_ENEMY, P_NONE, T_NONE, H_NONE},
    {0, P_NONE, T_NONE, H_NONE},
};

// The Ares type (NewSWType) that handles the superweapon: the game's own types are redirected to one too.
enum Kind {
    K_NONE, K_NUKE, K_IRON_CURTAIN, K_LIGHTNING, K_CHRONO_SPHERE, K_CHRONO_WARP, K_PARA_DROP, K_DOMINATOR,
    K_SPY_PLANE, K_GENETIC, K_FORCE_SHIELD, K_REVEAL, K_SONAR, K_UNIT_DELIVERY, K_GENERIC_WARHEAD, K_FIRESTORM,
    K_PROTECT, K_HUNTER_SEEKER, K_DROP_POD, K_EMPULSE, K_BATTERY
};
struct KindName { char const *name; Kind kind; };
KindName const kind_names[] = {
    {"SonarPulse", K_SONAR}, {"UnitDelivery", K_UNIT_DELIVERY}, {"GenericWarhead", K_GENERIC_WARHEAD},
    {"Firestorm", K_FIRESTORM}, {"Protect", K_PROTECT}, {"HunterSeeker", K_HUNTER_SEEKER},
    {"DropPod", K_DROP_POD}, {"EMPulse", K_EMPULSE}, {"Battery", K_BATTERY},
    // Not Ares type names, but ares_super.cpp takes them: the same handlers.
    {"Reveal", K_REVEAL}, {"Nuke", K_NUKE}, {"ParaDrop", K_PARA_DROP}, {"Dominator", K_DOMINATOR},
    {"ChronoSphere", K_CHRONO_SPHERE}, {"ChronoWarp", K_CHRONO_WARP}, {"EMPField", K_NONE},
};

enum { SWAI_NAME_MAX = 32, LIST_MAX = 24, LABEL_MAX = 48 };
enum { TX_PREPARING, TX_HOLD, TX_READY, TX_CHARGING, TX_ACTIVE, TEXTS };

struct SwaiExt {
    Kind kind = K_NONE;
    int mode = M_NONE;
    unsigned constraints = 0; bool constraints_set = false;
    int preference = P_NONE; bool preference_set = false;
    int requires_target = T_NONE, affects_target = T_ALL;
    int ai_requires_target = T_NONE; bool ai_requires_target_set = false;
    int requires_house = H_NONE, affects_house = H_ALL, timer_visibility = H_ALL;
    int ai_requires_house = H_NONE; bool ai_requires_house_set = false;
    bool use_ai = false, auto_fire = false, manual_fire = true, show_cameo = true, radar_event = true;
    bool unstoppable = false, initial_ready = false, virtual_charge = false;
    int group = 0, shots = -1;
    double charge_ratio = 0.0; bool charge_ratio_set = false;
    int sound = -1; bool sound_set = false;
    int activation_sound = -1; bool activation_sound_set = false;
    float range_width = -1.0f; int range_height = -1;
    double range_min = -1.0, range_max = -1.0;
    char designators[LIST_MAX][SWAI_NAME_MAX]; int designator_count = 0; bool any_designator = false;
    char inhibitors[LIST_MAX][SWAI_NAME_MAX]; int inhibitor_count = 0; bool any_inhibitor = false;
    int money = 0;
    bool emp_target_self = false;
    char cannons[16][SWAI_NAME_MAX]; int cannon_count = 0;
    char text[TEXTS][LABEL_MAX];
    char msg_abort[LABEL_MAX], msg_activate[LABEL_MAX], msg_cannot_fire[LABEL_MAX];
    bool firer_color = false; char scheme[24];
    char eva_impatient[SWAI_NAME_MAX], eva_funds[SWAI_NAME_MAX], eva_select[SWAI_NAME_MAX], msg_funds[LABEL_MAX];
    int drain_amount = 0, drain_delay = 0;
    bool always_granted = false;
    int anim_visibility = H_ALL;
    SwaiExt()
    {
        eva_impatient[0] = msg_funds[0] = 0;
        strcpy(eva_funds, "EVA_InsufficientFunds");
        strcpy(eva_select, "EVA_SelectTarget");
        strcpy(text[TX_PREPARING], "");
        strcpy(text[TX_HOLD], "TXT_HOLD");
        strcpy(text[TX_READY], "TXT_READY");
        strcpy(text[TX_CHARGING], "TXT_CHARGING");
        strcpy(text[TX_ACTIVE], "TXT_FIRESTORM_ON");
        msg_abort[0] = msg_activate[0] = 0;
        strcpy(msg_cannot_fire, "MSG:CannotFire");
        scheme[0] = 0;
    }
};
// [TechnoType] DesignatorRange / InhibitorRange (unset: Sight).
struct RangeExt { int designator = 0, inhibitor = 0; bool designator_set = false, inhibitor_set = false; };
// Per house: how often each superweapon was fired (Antares HouseExt::SWShotCounts).
struct ShotExt {
    int *counts = nullptr; int size = 0;
    int *fired = nullptr;   // Antares ShotStuff::LastCheckedFrame: the frame it was last fired (0: never)
    ~ShotExt() { free(counts); free(fired); }
    int get(int i) const { return i >= 0 && i < size ? counts[i] : 0; }
    int last(int i) const { return i >= 0 && i < size && fired ? fired[i] : 0; }
    bool grow(int i)
    {
        if (i < size) return true;
        int n = i + 16;
        int *c = (int *)realloc(counts, n * sizeof(int));
        if (!c) return false;
        counts = c;
        int *f = (int *)realloc(fired, n * sizeof(int));
        if (!f) return false;
        fired = f;
        for (int k = size; k < n; ++k) counts[k] = fired[k] = 0;
        size = n;
        return true;
    }
    void add(int i)
    {
        if (i < 0 || !grow(i)) return;
        ++counts[i];
    }
    void fire(int i, int frame)
    {
        if (i < 0 || !grow(i)) return;
        ++counts[i];
        fired[i] = frame;
    }
};
ExtMap<AbstractTypeClass, SwaiExt> types;
ExtMap<AbstractTypeClass, RangeExt> ranges;
ExtMap<HouseClass, ShotExt> shots;
int logged = 0;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 200; }

// ---- reading

void copy_name(char *to, char const *from, int size) { strncpy(to, from, size - 1); to[size - 1] = 0; }

bool parse_mode(char const *text, int &mode)
{
    for (int i = 0; i < M_COUNT; ++i) if (!strcmpi(text, mode_names[i])) { mode = i; return true; }
    return false;
}

bool parse_constraints(char *text, unsigned &value)
{
    static struct { char const *name; unsigned bit; } const names[] = {
        {"offensive_cell_clear", C_OFFENSIVE_CELL_CLEAR}, {"defensive_cell_clear", C_DEFENSIVE_CELL_CLEAR},
        {"enemy", C_ENEMY}, {"lightningstorm_inactive", C_LIGHTNING_INACTIVE},
        {"dominator_inactive", C_DOMINATOR_INACTIVE}, {"attacked", C_ATTACKED}, {"lowpower", C_LOW_POWER},
        {"offensive_cell_set", C_OFFENSIVE_CELL_SET}, {"defensive_cell_set", C_DEFENSIVE_CELL_SET}};
    unsigned parsed = 0;
    for (char *cur = strtok(text, ", \t"); cur; cur = strtok(NULL, ", \t")) {
        bool found = false;
        for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
            if (!strcmpi(cur, names[i].name)) { parsed |= names[i].bit; found = true; }
        if (!found && strcmpi(cur, "none")) return false;
    }
    value = parsed;
    return true;
}

bool parse_target(char *text, int &value)
{
    static struct { char const *name; int bits; } const names[] = {
        {"land", T_LAND}, {"water", T_WATER}, {"empty", T_EMPTY}, {"infantry", T_INFANTRY}, {"units", T_UNIT},
        {"buildings", T_BUILDING}, {"all", T_ALL}};
    int parsed = 0;
    for (char *cur = strtok(text, ", \t"); cur; cur = strtok(NULL, ", \t")) {
        bool found = false;
        for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
            if (!strcmpi(cur, names[i].name)) { parsed |= names[i].bits; found = true; }
        if (!found && strcmpi(cur, "none")) return false;
    }
    value = parsed;
    return true;
}

bool parse_house(char *text, int &value)
{
    static struct { char const *name; int bits; } const names[] = {
        {"owner", H_OWNER}, {"allies", H_ALLIES}, {"enemies", H_ENEMIES}, {"team", H_TEAM}, {"others", H_OTHERS},
        {"all", H_ALL}};
    int parsed = 0;
    for (char *cur = strtok(text, ", \t"); cur; cur = strtok(NULL, ", \t")) {
        bool found = false;
        for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
            if (!strcmpi(cur, names[i].name)) { parsed |= names[i].bits; found = true; }
        if (!found && strcmpi(cur, "none")) return false;
    }
    value = parsed;
    return true;
}

int read_names(char *text, char (*list)[SWAI_NAME_MAX], int max)
{
    int count = 0;
    for (char *name = strtok(text, ", \t"); name && count < max; name = strtok(NULL, ", \t"))
        if (*name) copy_name(list[count++], name, SWAI_NAME_MAX);
    return count;
}

bool read_sound(CCINIClass &ini, char const *section, char const *key, int &sound)
{
    char text[128];
    if (!ini.Get_String(section, key, "", text, sizeof text) || !text[0]) return false;
    sound = strcmpi(text, "none") ? VocClass::FindIndex(text) : -1;
    return true;
}

Kind kind_of(SuperWeaponTypeClass const &type, CCINIClass &ini)
{
    switch (type.Type) {
    case SUPER_MULTI_MISSILE: return K_NUKE;
    case SUPER_IRON_CURTAIN: return K_IRON_CURTAIN;
    case SUPER_LIGHTNING_STORM: return K_LIGHTNING;
    case SUPER_CHRONO_SPHERE: return K_CHRONO_SPHERE;
    case SUPER_CHRONO_WARP: return K_CHRONO_WARP;
    case SUPER_PARA_DROP: case SUPER_AMER_PARA_DROP: return K_PARA_DROP;
    case SUPER_PSYCHIC_DOMINATOR: return K_DOMINATOR;
    case SUPER_SPY_PLANE: return K_SPY_PLANE;
    case SUPER_GENETIC_CONVERTER: return K_GENETIC;
    case SUPER_FORCE_SHIELD: return K_FORCE_SHIELD;
    case SUPER_PSYCHIC_REVEAL: return K_REVEAL;
    default: break;
    }
    char text[64];
    if (ini.Get_String(type.Name(), "Type", "", text, sizeof text) && text[0])
        for (unsigned i = 0; i < sizeof kind_names / sizeof *kind_names; ++i)
            if (!strcmpi(text, kind_names[i].name)) return kind_names[i].kind;
    return K_NONE;
}

// Antares NewSWType::Initialize for each type: the defaults the keys then override.
void initialize(SwaiExt &ext, SuperWeaponTypeClass const &type)
{
    switch (ext.kind) {
    case K_NUKE: ext.mode = M_NUKE; break;
    case K_LIGHTNING:
        ext.mode = M_LIGHTNING_STORM;
        strcpy(ext.msg_activate, "TXT_LIGHTNING_STORM");
        strcpy(ext.msg_abort, "Msg:LightningStormActive");
        break;
    case K_DOMINATOR:
        ext.mode = M_PSYCHIC_DOMINATOR;
        ext.affects_target = T_INFANTRY | T_UNIT;
        strcpy(ext.msg_abort, "Msg:DominatorActive");
        break;
    case K_GENETIC: ext.mode = M_GENETIC_MUTATOR; break;
    case K_PARA_DROP: case K_SPY_PLANE: case K_REVEAL: ext.mode = M_PARA_DROP; ext.radar_event = false; break;
    case K_FORCE_SHIELD:
        ext.mode = M_FORCE_SHIELD;
        ext.radar_event = false;
        ext.affects_house = H_TEAM;
        ext.affects_target = T_BUILDING;
        ext.requires_house = H_TEAM;
        ext.requires_target = T_BUILDING;
        break;
    case K_CHRONO_SPHERE: ext.affects_target = T_INFANTRY | T_UNIT; ext.anim_visibility = H_TEAM; break;
    case K_SONAR:
        ext.mode = M_STEALTH;
        ext.radar_event = false;
        ext.affects_house = H_ENEMIES;
        ext.affects_target = T_WATER;
        ext.requires_target = T_WATER;
        ext.ai_requires_target = T_WATER; ext.ai_requires_target_set = true;
        break;
    case K_UNIT_DELIVERY: case K_DROP_POD: ext.mode = M_PARA_DROP; break;
    case K_GENERIC_WARHEAD: ext.mode = M_OFFENSIVE; break;
    case K_EMPULSE: ext.mode = M_NONE; ext.range_max = -1.0; ext.range_min = 0.0; break;
    case K_BATTERY: ext.mode = M_LOW_POWER; break;
    case K_HUNTER_SEEKER:
        ext.mode = M_HUNTER_SEEKER;
        ext.affects_house = H_ENEMIES;
        strcpy(ext.text[TX_READY], "TXT_RELEASE");
        ext.radar_event = false;
        break;
    default: break;  // iron curtain, protect, chrono warp, firestorm: no AI targeting of their own
    }
    (void)type;
}

// ---- helpers

SwaiExt *ext_of(SuperWeaponTypeClass const *type) { return type ? types.find(type) : nullptr; }

int super_index(SuperWeaponTypeClass const *type)
{
    for (int i = 0; i < SuperWeaponTypes.Count(); ++i) if (SuperWeaponTypes[i] == type) return i;
    return -1;
}

TechnoTypeClass const *techno_type_named(char const *name)
{
    int i;
    if ((i = BuildingTypeClass::From_Name(name)) >= 0 && i < BuildingTypes.Count()) return BuildingTypes[i];
    if ((i = UnitTypeClass::From_Name(name)) >= 0 && i < UnitTypes.Count()) return UnitTypes[i];
    if ((i = InfantryTypeClass::From_Name(name)) >= 0 && i < InfantryTypes.Count()) return InfantryTypes[i];
    if ((i = AircraftTypeClass::From_Name(name)) >= 0 && i < AircraftTypes.Count()) return AircraftTypes[i];
    return nullptr;
}

int resolve(char const (*names)[SWAI_NAME_MAX], int count, TechnoTypeClass const **out)
{
    int n = 0;
    for (int i = 0; i < count; ++i) if (TechnoTypeClass const *t = techno_type_named(names[i])) out[n++] = t;
    return n;
}

bool in_list(TechnoTypeClass const *const *list, int count, TechnoTypeClass const *type)
{
    for (int i = 0; i < count; ++i) if (list[i] == type) return true;
    return false;
}

// HouseClass::CanTransactMoney.
bool can_pay(HouseClass *house, int amount) { return amount >= 0 || house->Available_Money() >= -amount; }

void play_eva(char const *name)
{
    if (name && name[0] && strcmpi(name, "none")) VoxClass::Play(name);
}

// The building grants the superweapon (Antares BuildingExt::HasSuperWeapon(index, true)).
bool grants(BuildingClass const *b, int index)
{
    if (b->FirstActiveSWIdx() == index || b->SecondActiveSWIdx() == index || building_has_super(b, index)) return true;
    for (int k = 0; k < 3; ++k) {
        BuildingTypeClass const *u = b->Upgrades[k];
        if (u && (u->SuperWeapon == index || u->SuperWeapon2 == index || building_type_has_super(u, index))) return true;
    }
    return false;
}

bool alive(TechnoClass const *t) { return t && t->IsActive && t->Strength > 0 && !t->IsInLimbo; }

bool cloaked(TechnoClass const *t)
{
    if (t->Cloak == CLOAKED) return true;
    return t->Fetch_RTTI() == RTTI_BUILDING && ((BuildingClass const *)t)->TranslucencyLevel == 15;
}

double cell_distance(Cell const &a, Cell const &b)
{
    int dx = a.X - b.X, dy = a.Y - b.Y;
    return sqrt((double)(dx * dx + dy * dy));
}

int cell_distance_sq(Cell const &a, Cell const &b)
{
    int dx = a.X - b.X, dy = a.Y - b.Y;
    return dx * dx + dy * dy;
}

int relation(HouseClass const *firer, HouseClass const *house)
{
    if (firer == house) return H_OWNER;
    if (firer && firer->Is_Ally(house)) return H_ALLIES;
    return H_ENEMIES;
}

bool house_affected(HouseClass const *firer, HouseClass const *house, int value)
{
    int r = relation(firer, house);
    return (value & r) == r;
}

bool cell_eligible(CellClass const &cell, int allowed)
{
    if (allowed & T_CELLS) return (allowed & (cell.Land_Type() == LAND_WATER ? T_WATER : T_LAND)) != 0;
    return true;
}

bool techno_eligible(TechnoClass const *techno, int allowed)
{
    if (!(allowed & T_CONTENTS)) return true;
    if (!techno) return (allowed & T_EMPTY) != 0;
    switch (techno->Fetch_RTTI()) {
    case RTTI_INFANTRY: return (allowed & T_INFANTRY) != 0;
    case RTTI_UNIT: case RTTI_AIRCRAFT: return (allowed & T_UNIT) != 0;
    case RTTI_BUILDING: return (allowed & T_BUILDING) != 0;
    default: return true;
    }
}

// CellClass::GetContent (Antares): the first object, on the bridge if there is one.
TechnoClass *cell_techno(CellClass const &cell)
{
    ObjectClass *object = cell.Cell_Occupier(cell.IsUnderBridge != 0);
    return object && object->Is_Techno() ? (TechnoClass *)object : nullptr;
}

int ai_target(SwaiExt const &ext) { return ext.ai_requires_target_set ? ext.ai_requires_target : modes[ext.mode].target; }
int ai_house(SwaiExt const &ext) { return ext.ai_requires_house_set ? ext.ai_requires_house : modes[ext.mode].house; }
unsigned constraints(SwaiExt const &ext) { return ext.constraints_set ? ext.constraints : modes[ext.mode].constraints; }
int preference(SwaiExt const &ext) { return ext.preference_set ? ext.preference : modes[ext.mode].preference; }

// SWTypeExt::MeetsAITargetingConstraints.
bool meets_constraints(SwaiExt const &ext, HouseClass const *owner, bool manual)
{
    unsigned flags = constraints(ext);
    bool offensive = owner->PreferredTargetCell != CELL_NONE;
    if ((flags & C_OFFENSIVE_CELL_CLEAR) && offensive) return false;
    if ((flags & C_OFFENSIVE_CELL_SET) && !offensive) return false;
    bool defensive = owner->PreferredDefensiveCell2 != CELL_NONE;
    if ((flags & C_DEFENSIVE_CELL_CLEAR) && defensive) return false;
    if ((flags & C_DEFENSIVE_CELL_SET) && !defensive) return false;
    if ((flags & C_ENEMY) && owner->Enemy == HOUSE_NONE) return false;
    if (!manual) {
        if ((flags & C_LIGHTNING_INACTIVE) && LightningStorm::Active) return false;
        if ((flags & C_DOMINATOR_INACTIVE) && PsyDom::Active()) return false;
        if (flags & C_ATTACKED) {
            int frame = owner->LATime;
            if (frame && frame + 75 < Frame) return false;
        }
        if ((flags & C_LOW_POWER) && !(owner->Drain > owner->Power)) return false;
    }
    return true;
}

// ---- NewSWType::GetTargetingData / CanFireAt

struct LaunchSite { Cell center; double min, max; };
struct Ranged { int range_sq; Cell center; };
enum { SITES_MAX = 64, RANGED_MAX = 128 };
struct Targeting {
    SuperWeaponTypeClass const *type;
    SwaiExt const *ext;
    HouseClass *owner;
    int index;
    bool needs_site, needs_designator;
    LaunchSite sites[SITES_MAX]; int site_count;
    Ranged designators[RANGED_MAX]; int designator_count;
    Ranged inhibitors[RANGED_MAX]; int inhibitor_count;
};

bool is_launch_site(Targeting const &t, BuildingClass const *b, BuildingTypeClass const *const *cannons, int cannon_count)
{
    if (t.ext->kind == K_EMPULSE && t.ext->cannon_count) {
        for (int i = 0; i < cannon_count; ++i)
            if (b->Class == cannons[i]) return alive(b) && b->IsPowerOnline();
        return false;
    }
    if (!alive(b) || !b->IsPowerOnline() || !grants(b, t.index)) return false;
    if (t.ext->kind == K_EMPULSE) return b->Class->IsEMPulseCannon;
    if (t.ext->kind == K_NUKE) return b->Class->IsNukeSilo;
    return true;
}

// NewSWType::GetLaunchSiteRange (and SW_EMPulse's): no building, whether any site is needed at all.
void launch_site_range(SwaiExt const &ext, BuildingClass const *b, double &min, double &max)
{
    min = ext.range_min;
    max = ext.range_max;
    if (ext.kind != K_EMPULSE) return;
    if (ext.emp_target_self) { min = max = -1.0; return; }
    if (!b) { min = max = 0.0; return; }
    if (WeaponTypeClass const *weapon = ((BuildingClass *)b)->PrimaryWeapon) {
        if (max < 0.0) max = weapon->Range / 256.0;
        if (min < 0.0) min = weapon->MinimumRange / 256.0;
    }
}

int techno_range(TechnoClass const *techno, bool designator)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    RangeExt const *r = ranges.find(type);
    if (r && designator && r->designator_set) return r->designator;
    if (r && !designator && r->inhibitor_set) return r->inhibitor;
    return type->SightRange;
}

void targeting_data(Targeting &t, SuperWeaponTypeClass const *type, SwaiExt const &ext, HouseClass *owner)
{
    t.type = type;
    t.ext = &ext;
    t.owner = owner;
    t.index = super_index(type);
    t.needs_site = t.needs_designator = false;
    t.site_count = t.designator_count = t.inhibitor_count = 0;

    double min, max;
    launch_site_range(ext, nullptr, min, max);
    if (min >= 0.0 || max >= 0.0) {
        t.needs_site = true;
        BuildingTypeClass const *cannons[16];
        int cannon_count = 0;
        for (int i = 0; i < ext.cannon_count; ++i) {
            int b = BuildingTypeClass::From_Name(ext.cannons[i]);
            if (b >= 0 && b < BuildingTypes.Count()) cannons[cannon_count++] = BuildingTypes[b];
        }
        for (int i = 0; i < owner->Buildings.Count() && t.site_count < SITES_MAX; ++i) {
            BuildingClass const *b = owner->Buildings[i];
            if (!b || !is_launch_site(t, b, cannons, cannon_count)) continue;
            LaunchSite &s = t.sites[t.site_count++];
            launch_site_range(ext, b, s.min, s.max);
            s.center = b->Center_Coord().As_Cell();
        }
    }

    TechnoTypeClass const *list[LIST_MAX];
    if (ext.designator_count || ext.any_designator) {
        t.needs_designator = true;
        int n = resolve(ext.designators, ext.designator_count, list);
        for (int i = 0; i < Technos.Count() && t.designator_count < RANGED_MAX; ++i) {
            TechnoClass const *techno = Technos[i];
            if (!alive(techno) || techno->Deactivated || techno->House != owner) continue;
            if (!ext.any_designator && !in_list(list, n, techno->Techno_Type_Class())) continue;
            int range = techno_range(techno, true);
            if (range > 0) {
                Ranged &r = t.designators[t.designator_count++];
                r.range_sq = range * range;
                r.center = techno->Center_Coord().As_Cell();
            }
        }
    }
    if (ext.inhibitor_count || ext.any_inhibitor) {
        int n = resolve(ext.inhibitors, ext.inhibitor_count, list);
        for (int i = 0; i < Technos.Count() && t.inhibitor_count < RANGED_MAX; ++i) {
            TechnoClass const *techno = Technos[i];
            if (!alive(techno) || techno->Deactivated) continue;
            if (owner && owner->Is_Ally(techno->House)) continue;
            if (techno->Fetch_RTTI() == RTTI_BUILDING && !techno->IsPowerOnline()) continue;
            if (!ext.any_inhibitor && !in_list(list, n, techno->Techno_Type_Class())) continue;
            int range = techno_range(techno, false);
            if (range > 0) {
                Ranged &r = t.inhibitors[t.inhibitor_count++];
                r.range_sq = range * range;
                r.center = techno->Center_Coord().As_Cell();
            }
        }
    }
}

// SWTypeExt::CanFireAt then NewSWType::CanFireAt.
bool can_fire_at(Targeting const &t, Cell const &cell, bool manual)
{
    SwaiExt const &ext = *t.ext;
    CellClass const &c = Map[cell];
    int allowed = manual ? ext.requires_target : ai_target(ext);
    if (!cell_eligible(c, allowed)) return false;
    TechnoClass *techno = cell_techno(c);
    int house = manual ? ext.requires_house : ai_house(ext);
    if (techno && house != H_NONE && !house_affected(t.owner, techno->House, house)) return false;
    if (!techno_eligible(techno, allowed)) return false;

    if (t.needs_site) {
        bool any = false;
        for (int i = 0; i < t.site_count && !any; ++i) {
            double d = cell_distance(cell, t.sites[i].center);
            any = (t.sites[i].min < 0.0 || d >= t.sites[i].min) && (t.sites[i].max < 0.0 || d <= t.sites[i].max);
        }
        if (!any) return false;
    }
    if (t.needs_designator) {
        bool any = false;
        for (int i = 0; i < t.designator_count && !any; ++i)
            any = cell_distance_sq(cell, t.designators[i].center) <= t.designators[i].range_sq;
        if (!any) return false;
    }
    for (int i = 0; i < t.inhibitor_count; ++i)
        if (cell_distance_sq(cell, t.inhibitors[i].center) <= t.inhibitors[i].range_sq) return false;
    return true;
}

// ---- the target pickers (Hooks.Targeting.cpp)

// HouseClass::IsIonCannonEligibleTarget.
bool ion_eligible(HouseClass const *owner, TechnoClass const *techno)
{
    if (techno->In_Which_Layer() == LAYER_GROUND && techno->IsActive && !techno->IsInLimbo) return true;
    if (owner->Difficulty == (DiffType)0) {   // Ares AIDifficulty::Hard: the tank in the factory
        for (int i = 0; i < Factories.Count(); ++i) {
            FactoryClass *f = Factories[i];
            if (f && f->Get_Object() == techno && f->Is_Building()) return true;
        }
    }
    return false;
}

int list_value(TypeList<int> const &list, int difficulty, int fallback)
{
    return difficulty >= 0 && difficulty < list.Count() ? list[difficulty] : fallback;
}

// TechnoClass::GetIonCannonValue (the game's own picks, 0x50CBF0).
int ion_value(TechnoClass const *techno, int d)
{
    switch (techno->Fetch_RTTI()) {
    case RTTI_UNIT: {
        UnitTypeClass const *type = ((UnitClass const *)techno)->Class;
        if (type->Harvester) return list_value(Rule->AIIonCannonHarvesterValue, d, 1);
        if (Rule->BuildConst.Is_In_List(type->DeploysInto)) return list_value(Rule->AIIonCannonMCVValue, d, 1);
        if (type->MaxPassengers > 0) return list_value(Rule->AIIonCannonAPCValue, d, 1);
        return 2;
    }
    case RTTI_BUILDING: {
        BuildingTypeClass const *type = ((BuildingClass const *)techno)->Class;
        if (type->ToBuild == RTTI_BUILDINGTYPE) return list_value(Rule->AIIonCannonConYardValue, d, 1);
        if (type->ToBuild == RTTI_UNITTYPE && !type->Naval) return list_value(Rule->AIIonCannonWarFactoryValue, d, 1);
        if (type->Power > type->Drain) return list_value(Rule->AIIonCannonPowerValue, d, 1);
        if (type->IsBaseDefense) return list_value(Rule->AIIonCannonBaseDefenseValue, d, 1);
        if (type->IsPlug) return list_value(Rule->AIIonCannonPlugValue, d, 1);
        if (type->IsTemple) return list_value(Rule->AIIonCannonTempleValue, d, 1);
        if (type->IsHoverPad) return list_value(Rule->AIIonCannonHelipadValue, d, 1);
        if (Rule->BuildTech.Is_In_List(type)) return list_value(Rule->AIIonCannonTechCenterValue, d, 1);
        return 4;
    }
    case RTTI_INFANTRY: {
        InfantryTypeClass const *type = ((InfantryClass const *)techno)->Class;
        if (type->IsEngineer) return list_value(Rule->AIIonCannonEngineerValue, d, 1);
        if (type->IsVehicleThief) return list_value(Rule->AIIonCannonThiefValue, d, 1);
        return 2;
    }
    default: return 1;
    }
}

// SWTypeExt::GetPotentialAITargets: which list to look through.
enum { POOL_TECHNOS, POOL_BUILDINGS, POOL_HOUSE_BUILDINGS, POOL_INFANTRY, POOL_FEET };
int pool_of(SwaiExt const &ext, HouseClass const *target)
{
    int require = ai_target(ext) & T_TECHNOS;
    if (require == T_NONE || (require & T_BUILDING)) {
        if (require == T_BUILDING) return target ? POOL_HOUSE_BUILDINGS : POOL_BUILDINGS;
        return POOL_TECHNOS;
    }
    if (require == T_INFANTRY) return POOL_INFANTRY;
    return POOL_FEET;
}
int pool_count(int pool, HouseClass const *target)
{
    switch (pool) {
    case POOL_BUILDINGS: return Buildings.Count();
    case POOL_HOUSE_BUILDINGS: return target->Buildings.Count();
    case POOL_INFANTRY: return Infantry.Count();
    case POOL_FEET: return Feet.Count();
    default: return Technos.Count();
    }
}
TechnoClass *pool_item(int pool, HouseClass const *target, int i)
{
    switch (pool) {
    case POOL_BUILDINGS: return Buildings[i];
    case POOL_HOUSE_BUILDINGS: return target->Buildings[i];
    case POOL_INFANTRY: return Infantry[i];
    case POOL_FEET: return Feet[i];
    default: return Technos[i];
    }
}

// DiscreteSelectionClass: the items with the best rating (at least 0), one picked at random.
struct Selection {
    enum { MAX = 512 };
    TechnoClass *items[MAX]; int count = 0; int rating = 0;
    void add(TechnoClass *item, int value)
    {
        if (value < rating) return;
        if (value > rating) { count = 0; rating = value; }
        if (count < MAX) items[count++] = item;
    }
    TechnoClass *select() const { return count ? items[Random_Pick(0, count - 1)] : nullptr; }
};

enum Cloak { CLOAK_RANDOMIZE, CLOAK_AGNOSTIC, CLOAK_IGNORE, CLOAK_REQUIRE };

// PickIonCannonTarget.
Cell pick_ion_cannon(Targeting const &t, HouseClass *enemy, Cloak cloak = CLOAK_IGNORE)
{
    HouseClass *owner = t.owner;
    int pool = pool_of(*t.ext, enemy);
    static Selection selection;
    selection.count = selection.rating = 0;
    for (int i = 0, n = pool_count(pool, enemy); i < n; ++i) {
        TechnoClass *techno = pool_item(pool, enemy, i);
        if (!techno) continue;
        int value = -1;
        if ((!enemy || techno->House == enemy) && ion_eligible(owner, techno)) {
            Cell cell = techno->Center_Coord().As_Cell();
            if (Map.In_Local_Radar(cell, true)) {
                value = ion_value(techno, owner->Difficulty);
                if (cloak != CLOAK_AGNOSTIC) {
                    bool c = cloaked(techno);
                    if (cloak == CLOAK_RANDOMIZE) { if (c) value = Random_Pick(0, selection.rating + 10); }
                    else if (cloak == CLOAK_IGNORE) { if (c) value = -1; }
                    else if (!c) value = -1;
                }
                if (value >= 0 && !(value >= selection.rating && can_fire_at(t, cell, false))) value = -1;
            }
        }
        selection.add(techno, value);
    }
    TechnoClass *result = selection.select();
    return result ? result->Center_Coord().As_Cell() : CELL_NONE;
}

HouseClass *enemy_of(HouseClass const *owner)
{
    return owner->Enemy != HOUSE_NONE && owner->Enemy < Houses.Count() ? Houses[owner->Enemy] : nullptr;
}

Cell pick_preferred_or_ion(Targeting const &t)
{
    if (t.owner->PreferredTarget == QUARRY_ANYTHING) return pick_ion_cannon(t, enemy_of(t.owner));
    return t.owner->PickTargetByType(t.owner->PreferredTarget);
}

// PsychicDominatorTargetSelector / GeneticMutatorTargetSelector: the first cell with the most victims around.
Cell pick_crowd(Targeting const &t, bool dominator)
{
    int pool = pool_of(*t.ext, nullptr);
    int radius = dominator ? 3 : 1;
    int best = 0;
    Cell target = CELL_NONE;
    for (int i = 0, n = pool_count(pool, nullptr); i < n; ++i) {
        TechnoClass *techno = pool_item(pool, nullptr, i);
        if (!techno || techno->IsInLimbo) continue;
        Cell center = techno->Get_Cell_Ptr()->CellID;
        int value = 0;
        for (int j = 0; j < DAT_007ED3D0[radius]; ++j) {
            CellClass const &c = Map[center + Unsorted::CellSpreadTable[j]];
            if (dominator) {
                for (ObjectClass *o = c.Cell_Occupier(); o && o->Is_Foot(); o = o->Next) {
                    FootClass *foot = (FootClass *)o;
                    if (!t.owner->Is_Ally(foot) && !foot->In_Air() && foot->CanBePermaMindControlled()
                        && foot->Cloak != CLOAKED) ++value;
                }
            } else {
                for (ObjectClass *o = c.Cell_Infantry(techno->IsOnBridge); o && o->Fetch_RTTI() == RTTI_INFANTRY; o = o->Next) {
                    InfantryClass *inf = (InfantryClass *)o;
                    if (!t.owner->Is_Ally(inf) && !inf->In_Air() && inf->Cloak != CLOAKED) ++value;
                }
            }
        }
        if (value <= best || !can_fire_at(t, center, false)) continue;
        best = value;
        target = center;
    }
    return target;
}

Cell pick_para_drop(Targeting const &t)
{
    HouseClass *owner = t.owner;
    Cell target = CELL_NONE;
    if (owner->PreferredTarget == QUARRY_ANYTHING) {
        HouseClass *player = enemy_of(owner);
        if (!player) player = owner;
        target = Map.Nearby_Location(player->Get_Base_Center(), SPEED_FOOT, -1, MZONE_NORMAL, false, Point2D(5, 5),
            false, false, false, true, CELL_NONE, false, false);
        if (target != CELL_NONE) { target.X += 5 / 2; target.Y += 5 / 2; }
    } else {
        target = owner->PickTargetByType(owner->PreferredTarget);
    }
    return can_fire_at(t, target, false) ? target : CELL_NONE;
}

Cell pick_force_shield(Targeting const &t)
{
    HouseClass const *owner = t.owner;
    if (owner->PreferredDefensiveCell != CELL_NONE
        && Rule->AISuperDefenseFrames + owner->PreferredDefensiveCellStartTime > Frame
        && can_fire_at(t, owner->PreferredDefensiveCell, false)) return owner->PreferredDefensiveCell;
    return CELL_NONE;
}

Cell pick_self(Targeting const &t)
{
    HouseClass const *owner = t.owner;
    for (int i = 0; i < owner->Buildings.Count(); ++i) {
        BuildingClass *b = owner->Buildings[i];
        if (!b || !grants(b, t.index) || !b->IsPowerOnline()) continue;
        Cell cell = b->Get_Cell();
        if (!can_fire_at(t, cell, false)) continue;
        cell.X += b->Class->Width() / 2;
        cell.Y += b->Class->Height(false) / 2;
        return cell;
    }
    return CELL_NONE;
}

Cell pick_multi_missile(Targeting const &t)
{
    HouseClass *enemy = enemy_of(t.owner);
    if (!enemy) return CELL_NONE;
    int pool = pool_of(*t.ext, enemy);
    int best = 0;
    Cell target = CELL_NONE;
    for (int i = 0, n = pool_count(pool, enemy); i < n; ++i) {
        TechnoClass *techno = pool_item(pool, enemy, i);
        if (!techno) continue;
        Cell cell = techno->Center_Coord().As_Cell();
        int value = cloaked(techno) ? Random_Pick(0, 100) : Map.GetThreatPosed(cell, t.owner);
        if (value <= best || !can_fire_at(t, cell, false)) continue;
        best = value;
        target = cell;
    }
    return target;
}

Cell pick_drop_pod(Targeting const &t)
{
    int zone = Random_Pick(1, 4);
    Cell origin = t.owner->Random_Cell_In_Zone((ZoneType)zone);
    Cell target = Map.Nearby_Location(origin, SPEED_FOOT, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false,
        false, true, CELL_NONE, false, false);
    return target != CELL_NONE && can_fire_at(t, target, false) ? target : CELL_NONE;
}

bool pick_lightning_random(Targeting const &t, Cell &out)
{
    int width = Map.MapRect.Width + Map.MapRect.Height;
    for (int i = 0; i < 5; ++i) {
        Cell cell = CELL_NONE;
        for (int tries = 0; tries < 1000 && !Map.In_Radar(cell); ++tries) {
            cell.X = (short)Random_Pick(0, width);
            cell.Y = (short)Random_Pick(0, width);
        }
        if (Map.In_Radar(cell) && can_fire_at(t, cell, false)) { out = cell; return true; }
    }
    return false;
}

// PickSuperWeaponTarget: the cell, and whether no cell is fine too (allow_empty).
Cell pick_target(Targeting const &t, bool &allow_empty)
{
    allow_empty = false;
    HouseClass *owner = t.owner;
    switch (preference(*t.ext)) {
    case P_OFFENSIVE:
        if (owner->PreferredTargetCell != CELL_NONE) { allow_empty = true; return owner->PreferredTargetCell; }
        break;
    case P_DEFENSIVE:
        if (owner->PreferredDefensiveCell2 != CELL_NONE) { allow_empty = true; return owner->PreferredDefensiveCell2; }
        break;
    }
    switch (t.ext->mode) {
    case M_NUKE: case M_LIGHTNING_STORM: return pick_preferred_or_ion(t);
    case M_PSYCHIC_DOMINATOR: return pick_crowd(t, true);
    case M_GENETIC_MUTATOR: return pick_crowd(t, false);
    case M_PARA_DROP: return pick_para_drop(t);
    case M_FORCE_SHIELD: return pick_force_shield(t);
    case M_NO_TARGET: case M_HUNTER_SEEKER: case M_ATTACK: case M_LOW_POWER: case M_LOW_POWER_ATTACK:
        allow_empty = true;
        return CELL_NONE;
    case M_OFFENSIVE: return pick_ion_cannon(t, enemy_of(owner));
    case M_STEALTH: return pick_ion_cannon(t, nullptr, CLOAK_REQUIRE);
    case M_SELF: return pick_self(t);
    case M_BASE: {
        Cell cell = owner->Get_Base_Center();
        return can_fire_at(t, cell, false) ? cell : CELL_NONE;
    }
    case M_MULTI_MISSILE: return pick_multi_missile(t);
    case M_ENEMY_BASE: {
        HouseClass *enemy = enemy_of(owner);
        if (!enemy) return CELL_NONE;
        Cell cell = enemy->Get_Base_Center();
        return can_fire_at(t, cell, false) ? cell : CELL_NONE;
    }
    case M_DROP_POD: return pick_drop_pod(t);
    case M_LIGHTNING_RANDOM: {
        Cell cell = CELL_NONE;
        if (pick_lightning_random(t, cell)) allow_empty = true;
        return cell;
    }
    default: return CELL_NONE;   // none, ironcurtain (the team script fires those)
    }
}

void print(SwaiExt const &ext, char const *label, HouseClass const *firer)
{
    if (!label || !label[0]) return;
    int color = PlayerPtr ? PlayerPtr->Scheme : 0;
    if (ext.firer_color) { if (firer) color = firer->Scheme; }
    else if (ext.scheme[0]) { int s = Fetch_Scheme_Index_By_Name(ext.scheme); if (s >= 0) color = s; }
    wchar_t const *text = StringTable::LoadString(label, NULL, __FILE__, __LINE__);
    if (!text) return;
    Session.Messages.Add_Message(NULL, 0, text, color, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
        Rule->MessageDelay * TICKS_PER_MINUTE, false);
}

// SWTypeExt::TryFire.
bool try_fire(SuperClass *super, bool manual)
{
    HouseClass *owner = super->House;
    SuperWeaponTypeClass const *type = super->Class;
    SwaiExt const *ext = ext_of(type);
    if (!ext || !owner) return false;
    if (!can_pay(owner, ext->money)) return false;
    if (!meets_constraints(*ext, owner, manual)) return false;
    if (ext->kind == K_NONE) return false;   // no Ares type handles it
    static Targeting t;
    targeting_data(t, type, *ext, owner);
    if (t.index < 0) return false;
    bool allow_empty;
    Cell target = pick_target(t, allow_empty);
    if (target == CELL_NONE && !allow_empty) return false;
    if (logging()) {
        ++logged;
        fprintf(stderr, "ares: %s house %d fires [%s] (SW.AITargeting=%s) at %d,%d\n", manual ? "player" : "AI",
            owner->ID_Number(), type->Name(), mode_names[ext->mode], target.X, target.Y);
    }
    return owner->Place_Special_Blast((SuperWeaponType)t.index, target);
}
}  // namespace

// ---- reading (dispatch: ares_super.cpp super_read_type, ares_techtype.cpp)

void super_ai_read_type(SuperWeaponTypeClass &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[512];
    SwaiExt *found = types.find(&type);
    SwaiExt &ext = found ? *found : *types.find_or_make(&type);
    if (!found) {
        ext.kind = kind_of(type, ini);
        initialize(ext, type);
    }
    if (ini.Get_String(section, "SW.AITargeting", "", text, sizeof text) && text[0] && !parse_mode(text, ext.mode)
        && logging()) fprintf(stderr, "ares: [%s] SW.AITargeting=%s: not a targeting mode\n", section, text);
    if (ini.Get_String(section, "SW.AITargeting.Constraints", "", text, sizeof text) && text[0]
        && parse_constraints(text, ext.constraints)) ext.constraints_set = true;
    if (ini.Get_String(section, "SW.AITargeting.Preference", "", text, sizeof text) && text[0]) {
        static char const *const prefs[] = {"none", "offensive", "defensive"};
        for (int i = 0; i < 3; ++i) if (!strcmpi(text, prefs[i])) { ext.preference = i; ext.preference_set = true; }
    }
    if (ini.Get_String(section, "SW.AffectsTarget", "", text, sizeof text) && text[0]) parse_target(text, ext.affects_target);
    if (ini.Get_String(section, "SW.RequiresTarget", "", text, sizeof text) && text[0]) parse_target(text, ext.requires_target);
    if (ini.Get_String(section, "SW.AIRequiresTarget", "", text, sizeof text) && text[0]
        && parse_target(text, ext.ai_requires_target)) ext.ai_requires_target_set = true;
    if (ini.Get_String(section, "SW.AffectsHouse", "", text, sizeof text) && text[0]) parse_house(text, ext.affects_house);
    if (ini.Get_String(section, "SW.TimerVisibility", "", text, sizeof text) && text[0]) parse_house(text, ext.timer_visibility);
    if (ini.Get_String(section, "SW.RequiresHouse", "", text, sizeof text) && text[0]) parse_house(text, ext.requires_house);
    if (ini.Get_String(section, "SW.AIRequiresHouse", "", text, sizeof text) && text[0]
        && parse_house(text, ext.ai_requires_house)) ext.ai_requires_house_set = true;
    ext.use_ai = ini.Get_Bool(section, "SW.UseAITargeting", ext.use_ai);
    ext.auto_fire = ini.Get_Bool(section, "SW.AutoFire", ext.auto_fire);
    ext.manual_fire = ini.Get_Bool(section, "SW.ManualFire", ext.manual_fire);
    ext.radar_event = ini.Get_Bool(section, "SW.CreateRadarEvent", ext.radar_event);
    ext.show_cameo = ini.Get_Bool(section, "SW.ShowCameo", ext.show_cameo);
    ext.unstoppable = ini.Get_Bool(section, "SW.Unstoppable", ext.unstoppable);
    ext.initial_ready = ini.Get_Bool(section, "SW.InitialReady", ext.initial_ready);
    ext.virtual_charge = ini.Get_Bool(section, "SW.VirtualCharge", ext.virtual_charge);
    ext.group = ini.Get_Int(section, "SW.Group", ext.group);
    ext.shots = ini.Get_Int(section, "SW.Shots", ext.shots);
    if (ini.Get_String(section, "SW.ChargeToDrainRatio", "", text, sizeof text) && text[0]) {
        ext.charge_ratio = atof(text);
        ext.charge_ratio_set = true;
    }
    if (read_sound(ini, section, "SW.Sound", ext.sound)) ext.sound_set = true;
    if (read_sound(ini, section, "SW.ActivationSound", ext.activation_sound)) ext.activation_sound_set = true;
    if (ini.Get_String(section, "SW.Range", "", text, sizeof text) && text[0]) {
        char *p = strtok(text, ", \t");
        if (p && *p) {
            ext.range_width = (float)atof(p);
            ext.range_height = 0;
            p = strtok(NULL, ", \t");
            if (p && *p) ext.range_height = atoi(p);
        }
    }
    ext.range_min = ini.Get_Float(section, "SW.RangeMinimum", ext.range_min);
    ext.range_max = ini.Get_Float(section, "SW.RangeMaximum", ext.range_max);
    if (ini.Get_String(section, "SW.Designators", "", text, sizeof text) && text[0])
        ext.designator_count = read_names(text, ext.designators, LIST_MAX);
    ext.any_designator = ini.Get_Bool(section, "SW.AnyDesignator", ext.any_designator);
    if (ini.Get_String(section, "SW.Inhibitors", "", text, sizeof text) && text[0])
        ext.inhibitor_count = read_names(text, ext.inhibitors, LIST_MAX);
    ext.any_inhibitor = ini.Get_Bool(section, "SW.AnyInhibitor", ext.any_inhibitor);
    ext.money = ini.Get_Int(section, "Money.Amount", ext.money);
    ext.emp_target_self = ini.Get_Bool(section, "EMPulse.TargetSelf", ext.emp_target_self);
    if (ini.Get_String(section, "EMPulse.Cannons", "", text, sizeof text) && text[0])
        ext.cannon_count = read_names(text, ext.cannons, 16);
    static char const *const text_keys[TEXTS] = {"Text.Preparing", "Text.Hold", "Text.Ready", "Text.Charging", "Text.Active"};
    for (int i = 0; i < TEXTS; ++i)
        if (ini.Get_String(section, text_keys[i], "", text, sizeof text) && text[0]) copy_name(ext.text[i], text, LABEL_MAX);
    if (ini.Get_String(section, "Message.Abort", "", text, sizeof text) && text[0]) copy_name(ext.msg_abort, text, LABEL_MAX);
    if (ini.Get_String(section, "Message.Activate", "", text, sizeof text) && text[0]) copy_name(ext.msg_activate, text, LABEL_MAX);
    if (ini.Get_String(section, "Message.CannotFire", "", text, sizeof text) && text[0]) copy_name(ext.msg_cannot_fire, text, LABEL_MAX);
    ext.firer_color = ini.Get_Bool(section, "Message.FirerColor", ext.firer_color);
    if (ini.Get_String(section, "EVA.Impatient", "", text, sizeof text) && text[0]) copy_name(ext.eva_impatient, text, SWAI_NAME_MAX);
    if (ini.Get_String(section, "EVA.InsufficientFunds", "", text, sizeof text) && text[0]) copy_name(ext.eva_funds, text, SWAI_NAME_MAX);
    if (ini.Get_String(section, "EVA.SelectTarget", "", text, sizeof text) && text[0]) copy_name(ext.eva_select, text, SWAI_NAME_MAX);
    if (ini.Get_String(section, "Message.InsufficientFunds", "", text, sizeof text) && text[0]) copy_name(ext.msg_funds, text, LABEL_MAX);
    ext.drain_amount = ini.Get_Int(section, "Money.DrainAmount", ext.drain_amount);
    ext.drain_delay = ini.Get_Int(section, "Money.DrainDelay", ext.drain_delay);
    ext.always_granted = ini.Get_Bool(section, "SW.AlwaysGranted", ext.always_granted);
    if (ini.Get_String(section, "SW.AnimationVisibility", "", text, sizeof text) && text[0]) parse_house(text, ext.anim_visibility);
    if (ini.Get_String(section, "Message.Color", "", text, sizeof text) && text[0]) copy_name(ext.scheme, text, 24);
}

void super_ai_type_removed(AbstractTypeClass const *type) { types.remove(type); }

void super_ai_read_techno(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    char text[32];
    bool d = ini.Get_String(section, "DesignatorRange", "", text, sizeof text) && text[0];
    bool i = ini.Get_String(section, "InhibitorRange", "", text, sizeof text) && text[0];
    if (!d && !i && !ranges.find(&type)) return;
    RangeExt &r = *ranges.find_or_make(&type);
    if (d) { r.designator = ini.Get_Int(section, "DesignatorRange", r.designator); r.designator_set = true; }
    if (i) { r.inhibitor = ini.Get_Int(section, "InhibitorRange", r.inhibitor); r.inhibitor_set = true; }
}

void super_ai_techno_removed(AbstractTypeClass const *type) { ranges.remove(type); }

void super_ai_house_removed(HouseClass const *house) { shots.remove(house); }

// A new game or a loaded one (ares_super.cpp super_clear): nobody has fired anything yet.
void super_ai_clear() { shots.clear(); logged = 0; }

// The saved game's shot counts (ares_save.cpp; Antares HouseExt::SWShotCounts): per house, each superweapon
// type fired at least once, by name.
int super_ai_save(SaveOut &out)
{
    int entries = 0;
    shots.each([&](HouseClass const *, ShotExt *) { ++entries; });
    out.i32(entries);
    shots.each([&](HouseClass const *house, ShotExt *s) {
        out.house(house);
        int used = 0;
        for (int i = 0; i < s->size && i < SuperWeaponTypes.Count(); ++i) if (s->counts[i] > 0) ++used;
        out.i32(used);
        for (int i = 0; i < s->size && i < SuperWeaponTypes.Count(); ++i) {
            if (s->counts[i] <= 0) continue;
            out.type(ST_SUPER, SuperWeaponTypes[i]);
            out.i32(s->counts[i]);
            out.i32(s->last(i));   // version 2
        }
    });
    return entries;
}

int super_ai_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int n = 0; n < entries && in.ok; ++n) {
        HouseClass *house = in.house();
        int used = in.i32();
        ShotExt *s = house ? shots.find_or_make(house) : nullptr;
        for (int k = 0; k < used && in.ok; ++k) {
            SuperWeaponTypeClass const *type = (SuperWeaponTypeClass const *)in.type(ST_SUPER);
            int count = in.i32();
            int frame = in.version >= 2 ? in.i32() : 0;
            int index = type ? super_index(type) : -1;
            if (!s || index < 0 || !in.ok) continue;
            for (int c = s->get(index); c < count; ++c) s->add(index);
            if (s->grow(index)) s->fired[index] = frame;
        }
        if (house && in.ok) ++restored;
    }
    return restored;
}

// ---- the AI (house.cpp rows)

// HouseClass::AI_Super_Weapons (Antares HouseClass_Update_AI_TryFireSW 0x5098F0). Called for the computer's
// houses from Expert_AI and, for SW.AutoFire, for human houses from HouseClass::AI (0x4F9004).
void super_ai_fire(HouseClass *house)
{
    bool human = house->Is_Human_Player();
    for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
        SuperClass *super = house->SuperWeapon[i];
        if (!super || !super->IsReady || super->ChargeDrainState == SuperClass::FIRESTORM_ON) continue;
        SwaiExt const *ext = ext_of(super->Class);
        if (!ext) continue;
        if (!human || ext->auto_fire) try_fire(super, false);
    }
}

// TeamClass::TMission_IRON_CURTAIN (Antares TeamExt::FireIronCurtain, 0x6EFC70): the first ready superweapon
// with SW.AITargeting=IronCurtain and SW.Group= the argument fires at the team. true: the step is done (fired,
// or none is near enough to ready to wait for).
bool super_team_iron_curtain(HouseClass *owner, int group, Cell const &cell)
{
    if (!owner) return true;
    bool power = !owner->Drain || owner->Power >= owner->Drain;
    int best = -1;
    bool found = false;
    for (int i = 0; i < SuperWeaponTypes.Count() && i < owner->SuperWeapon.Count(); ++i) {
        SwaiExt const *ext = ext_of(SuperWeaponTypes[i]);
        if (!ext || ext->mode != M_IRON_CURTAIN || ext->group != group) continue;
        SuperClass *super = owner->SuperWeapon[i];
        if (!super) continue;
        if (super->IsReady && (power || !SuperWeaponTypes[i]->IsPowered)) { best = i; found = true; break; }
        if (best >= 0 || !super->IsPresent) continue;
        int total = super->GetRechargeTime();
        double charged = (double)(total - super->Control.Value());
        if (charged >= Rule->AIMinorSuperReadyPercent * (double)total) best = i;
    }
    if (found) {
        if (logging()) {
            ++logged;
            fprintf(stderr, "ares: team of house %d fires [%s] (SW.Group=%d) at %d,%d\n", owner->ID_Number(),
                SuperWeaponTypes[best]->Name(), group, cell.X, cell.Y);
        }
        owner->Place_Special_Blast((SuperWeaponType)best, cell);
        return true;
    }
    return best < 0;
}

// ---- the player (sidebar.cpp, event.cpp rows; ares_cursor.cpp super_fire_allowed)

// SuperWeaponTypeClass::GetAction's check (manual): may the player's superweapon fire at the cell?
bool super_can_fire_at(SuperWeaponTypeClass const *type, HouseClass *house, Cell const &cell)
{
    SwaiExt const *ext = ext_of(type);
    if (!ext || !house) return true;
    static Targeting t;
    targeting_data(t, type, *ext, house);
    return can_fire_at(t, cell, true);
}

// SidebarClass::StripClass::SelectClass::Action, the cameo clicked (Antares SidebarClass_ProcessCameoClick
// 0x6AAEDF): 0 nothing happens, 1 fire now (no target to pick), 2 pick the target, -1 the game's own way.
int super_cameo_click(SuperClass *super)
{
    SwaiExt const *ext = super ? ext_of(super->Class) : nullptr;
    if (!ext || !PlayerPtr) return -1;
    bool manual = !ext->manual_fire;
    bool unstoppable = super->Class->UseChargeDrain && super->ChargeDrainState == SuperClass::FIRESTORM_ON && ext->unstoppable;
    if (!super->CanFire() && !manual) {
        play_eva(ext->eva_impatient);
        return 0;
    }
    if (!can_pay(PlayerPtr, ext->money)) {
        play_eva(ext->eva_funds);
        print(*ext, ext->msg_funds, PlayerPtr);
        return 0;
    }
    if (ext->use_ai && !meets_constraints(*ext, PlayerPtr, true)) {
        print(*ext, ext->msg_cannot_fire, PlayerPtr);
        return 0;
    }
    if (manual || unstoppable) return 0;
    if (super->Class->Action == ACTION_NONE || ext->use_ai) return 1;
    return 2;
}

// The target is to be picked (Antares SidebarClass_ProcessCameoClick_SelectTarget 0x6AAF9D): EVA.SelectTarget.
void super_select_target_eva(SuperClass *super)
{
    SwaiExt const *ext = super ? ext_of(super->Class) : nullptr;
    play_eva(ext ? ext->eva_select : "EVA_SelectTarget");
}

// SW.AlwaysGranted (Antares GetSuperWeaponStatuses).
bool super_always_granted(SuperWeaponTypeClass const *type)
{
    SwaiExt const *ext = ext_of(type);
    return ext && ext->always_granted;
}

// SW.AnimationVisibility (Antares SWTypeExt::IsAnimVisible): may the player see the animation of firer's?
bool super_anim_visible(SuperWeaponTypeClass const *type, HouseClass const *firer)
{
    SwaiExt const *ext = ext_of(type);
    if (!ext || ext->anim_visibility == H_ALL || !PlayerPtr) return true;
    int r = relation(firer, PlayerPtr);
    return (ext->anim_visibility & r) == r;
}

// SuperClass::AI, a draining charge-drain superweapon with time left (Antares SuperClass_Update_DrainMoney
// 0x6CBD6B): Money.DrainAmount every Money.DrainDelay frames. false: out of money, the drain stops.
bool super_drain_money(SuperClass *super, int time_left)
{
    if (!super || time_left <= 0 || !super->Class->UseChargeDrain || super->ChargeDrainState != SuperClass::FIRESTORM_ON) return true;
    SwaiExt const *ext = ext_of(super->Class);
    if (!ext || !ext->drain_amount || ext->drain_delay <= 0 || time_left % ext->drain_delay) return true;
    HouseClass *owner = super->House;
    if (!can_pay(owner, ext->drain_amount)) {
        if (owner->Is_Human_Player()) {
            play_eva(ext->eva_funds);
            print(*ext, ext->msg_funds, PlayerPtr);
        }
        return false;
    }
    if (ext->drain_amount > 0) owner->Refund_Money(ext->drain_amount);
    else owner->Spend_Money(-ext->drain_amount);
    return true;
}

// The cameo is darkened: ready, but the house cannot pay or SW.UseAITargeting's conditions are not met
// (Antares StripClass_Draw_SuperDarken 0x6A99B7).
bool super_cameo_darken(SuperClass *super)
{
    SwaiExt const *ext = super ? ext_of(super->Class) : nullptr;
    if (!ext || !super->IsReady || !PlayerPtr) return false;
    if (!can_pay(super->House, ext->money)) return true;
    return ext->use_ai && !meets_constraints(*ext, PlayerPtr, true);
}

// EventClass::Execute SPECIAL_PLACE (Antares Networking_RespondToEvent_SpecialPlace 0x4C78D6): an
// SW.UseAITargeting superweapon picks its own target. true: handled.
bool super_special_place(HouseClass *house, int index)
{
    if (!house || index < 0 || index >= house->SuperWeapon.Count()) return false;
    SuperClass *super = house->SuperWeapon[index];
    SwaiExt const *ext = super ? ext_of(super->Class) : nullptr;
    if (!ext || !ext->use_ai) return false;
    if (!try_fire(super, true) && house == PlayerPtr) print(*ext, ext->msg_cannot_fire, house);
    return true;
}

// ---- the superweapon itself (super.cpp, house.cpp rows)

// TacticalClass's superweapon timers (Antares 0x6D49D1): may the player see this one's countdown?
bool super_timer_visible(SuperClass const *super)
{
    if (!super || !super->Class) return true;
    SwaiExt const *ext = ext_of(super->Class);
    if (!ext || ext->timer_visibility == H_ALL) return true;
    bool visible = (ext->timer_visibility & relation(super->House, PlayerPtr)) != 0;
    static int told = 0;
    if (!visible && getenv("RA2_NATIVE_ARES_LOG") && told < 3) {
        ++told;
        fprintf(stderr, "ares: SW.TimerVisibility: %s's %s timer hidden\n",
            super->House && super->House->Class ? ((AbstractTypeClass const *)super->House->Class)->Name() : "?", super->Class->Name());
    }
    return visible;
}

bool super_show_cameo(SuperWeaponTypeClass const *type)
{
    SwaiExt const *ext = ext_of(type);
    return !ext || ext->show_cameo;
}

double super_charge_to_drain(SuperWeaponTypeClass const *type)
{
    SwaiExt const *ext = ext_of(type);
    return ext && ext->charge_ratio_set ? ext->charge_ratio : Rule->ChargeToDrainRatio;
}

// SuperClass::Grant (Antares SuperClass_Grant_InitialReady 0x6CB70C): SW.InitialReady=yes, never fired yet:
// ready at once.
// SW.VirtualCharge=yes: the charge counts from the frame it was last fired (0: never) if the house has had a
// superweapon before (Antares: its shot list exists), so it may be ready at once.
void super_granted(SuperClass &super)
{
    SwaiExt const *ext = ext_of(super.Class);
    if (!super.House) return;
    int index = super_index(super.Class);
    ShotExt *s = shots.find(super.House);
    bool known = s != nullptr;
    // Antares UpdateShotsLastCheckedFrame: the house's list is there from its first grant on
    if (!s) s = shots.find_or_make(super.House);
    if (s) s->grow(index);
    if (!ext) return;
    if (ext->initial_ready && s->get(index) == 0) {
        super.Control.Start();
        super.Control = 0;
        super.IsReady = true;
        super.ReadyFrame = Frame;
        if (super.Class->UseChargeDrain) super.ChargeDrainState = SuperClass::READY;
        return;
    }
    if (!ext->virtual_charge || !known || super.IsReady || super.Class->IsManualControl) return;
    int since = s->last(index);
    int left = (int)super.Control - (Frame - since);
    if (left <= 0) {
        super.Control.Start();
        super.Control = 0;
        super.IsReady = true;
        super.ReadyFrame = Frame;
        if (super.Class->UseChargeDrain) super.ChargeDrainState = SuperClass::READY;
    } else {
        super.Control = left;
    }
    if (logging()) fprintf(stderr, "ares: [%s] SW.VirtualCharge: charging since frame %d, %s\n", super.Class->Name(),
        since, left <= 0 ? "ready" : "still charging");
}

// SuperClass::SetOnHold rewritten (Antares SuperClass_SetOnHold 0x6CB4D0) for the charge-drain superweapons.
bool super_set_on_hold(SuperClass &super, bool on)
{
    if (!super.IsPresent || super.IsOneTime || !super.NeedsBuilding || on == super.IsSuspended) return false;
    SuperWeaponTypeClass const *type = super.Class;
    if (on || type->IsManualControl) super.Control.Stop();
    else super.Control.Start();
    super.IsSuspended = on;
    if (type->UseChargeDrain) {
        if (on) {
            if (super.ChargeDrainState == SuperClass::FIRESTORM_ON) {
                firestorm_super_deactivated(super);
                // the drain time that is left turns back into charge time
                int left = super.Control.Value();
                int duration = (int)(super.GetRechargeTime() - left / super_charge_to_drain(type));
                super.Control.Start();
                super.Control = duration;
                super.Control.Stop();
                if (logging()) fprintf(stderr, "ares: [%s] on hold while draining: switched off, %d frames to charge\n", type->Name(), duration);
            }
            super.ChargeDrainState = SuperClass::SUSPENDED;
        } else {
            super.ChargeDrainState = SuperClass::CHARGING;
            SwaiExt const *ext = ext_of(type);
            ShotExt const *s = super.House ? shots.find(super.House) : nullptr;
            if (!ext || !ext->initial_ready || (s && s->get(super_index(type)) > 0)) {
                super.Control.Start();
                super.Control = super.GetRechargeTime();
            } else {
                super.IsReady = true;
                super.ReadyFrame = Frame;
                super.ChargeDrainState = SuperClass::READY;
            }
        }
    }
    return true;
}

// After SuperClass::Discharged's launch (Antares HouseExt::UpdateShootCount).
void super_count_shot(SuperClass const &super)
{
    // every type is counted, with the frame (SW.InitialReady and SW.VirtualCharge ask too)
    if (!super.House) return;
    shots.find_or_make(super.House)->fire(super_index(super.Class), Frame);
}

// SW.Shots: may the house still fire it (Antares SWTypeExt::CanShoot; also in IsAvailable).
bool super_can_shoot(HouseClass const *house, SuperWeaponTypeClass const *type)
{
    SwaiExt const *ext = ext_of(type);
    if (!ext || ext->shots < 0 || !house) return true;
    ShotExt const *s = shots.find(house);
    return !s || s->get(super_index(type)) < ext->shots;
}

// SuperClass::NameReadiness (Antares SuperClass_NameReadiness 0x6CC2B0): Text.* on the cameo.
bool super_name_readiness(SuperClass const &super, wchar_t const *&text)
{
    SwaiExt const *ext = ext_of(super.Class);
    if (!ext) return false;
    int which = TX_PREPARING;
    if (super.IsSuspended) which = TX_HOLD;
    else if (super.Class->UseChargeDrain) {
        switch (super.ChargeDrainState) {
        case SuperClass::CHARGING: which = TX_CHARGING; break;
        case SuperClass::READY: which = TX_READY; break;
        case SuperClass::FIRESTORM_ON: which = TX_ACTIVE; break;
        default: break;
        }
    } else if (super.IsReady) which = TX_READY;
    text = ext->text[which][0] ? StringTable::LoadString(ext->text[which], NULL, __FILE__, __LINE__) : NULL;
    return true;
}

// SuperClass::Launch's start (Antares SWTypeExt::Launch): SW.Sound at the target, SW.CreateRadarEvent.
void super_launch_effects(SuperClass const &super, Cell const &cell)
{
    SwaiExt const *ext = ext_of(super.Class);
    if (!ext) return;
    Coord coord = Map[cell].Center_Coord();
    int sound = ext->sound;
    if (!ext->sound_set) {
        if (ext->kind == K_REVEAL) sound = Rule->PsychicRevealActivateSound;
        else if (ext->kind == K_GENETIC) sound = Rule->GeneticMutatorActivateSound;
    }
    if (sound >= 0) VocClass::PlayAt(sound, coord, NULL);
    bool no_event = ext->kind == K_NUKE || ext->kind == K_LIGHTNING || ext->kind == K_DOMINATOR
        || ext->kind == K_CHRONO_SPHERE || ext->kind == K_CHRONO_WARP || ext->kind == K_SONAR;
    if (ext->kind != K_NONE && ext->radar_event && !no_event) RadarEventClass::Create(RADAREVENT_SUPERWEAPON_ACTIVATED, cell);
}

// Message.Abort (a Lightning Storm or Psychic Dominator already running). true: printed.
bool super_print_abort(SuperClass const &super)
{
    SwaiExt const *ext = ext_of(super.Class);
    if (!ext || !ext->msg_abort[0]) return false;
    print(*ext, ext->msg_abort, super.House);
    return true;
}

// Message.Activate, when the superweapon's effect begins (UnitDelivery here; the per-type code for others).
void super_print_activate(SuperWeaponTypeClass const *type, HouseClass const *firer)
{
    if (SwaiExt const *ext = ext_of(type)) print(*ext, ext->msg_activate, firer);
}

// SW.ActivationSound, else the fallback (-1: none).
int super_activation_sound(SuperWeaponTypeClass const *type, int fallback)
{
    SwaiExt const *ext = ext_of(type);
    return ext && ext->activation_sound_set ? ext->activation_sound : fallback;
}

// SW.Range= as read (width < 0: not set; height < 0: a radius), for the per-type effects (SWTypeExt GetRange).
bool super_range(SuperWeaponTypeClass const *type, float &width, int &height)
{
    SwaiExt const *ext = ext_of(type);
    if (!ext || (ext->range_width < 0.0f && ext->range_height < 0)) return false;
    width = ext->range_width;
    height = ext->range_height;
    return true;
}

// SWTypeExt::IsTechnoAffected (SW.AffectsTarget) and IsHouseAffected (SW.AffectsHouse).
bool super_techno_affected(SuperWeaponTypeClass const *type, HouseClass const *firer, TechnoClass const *techno)
{
    SwaiExt const *ext = ext_of(type);
    if (!ext || !techno) return true;
    if (!house_affected(firer, techno->House, ext->affects_house)) return false;
    CellClass const *cell = techno->Get_Cell_Ptr();
    if (cell && !cell_eligible(*cell, ext->affects_target)) return false;
    return techno_eligible(techno, ext->affects_target);
}

// UnitDelivery's arrival (Antares UnitDeliveryStateMachine::Update): Message.Activate, SW.ActivationSound.
void super_delivered(SuperWeaponTypeClass const *type, HouseClass const *firer, Cell const &cell)
{
    SwaiExt const *ext = ext_of(type);
    if (!ext) return;
    print(*ext, ext->msg_activate, firer);
    if (ext->activation_sound_set && ext->activation_sound >= 0)
        VocClass::PlayAt(ext->activation_sound, Map[cell].Center_Coord(), NULL);
}
}  // namespace ares
