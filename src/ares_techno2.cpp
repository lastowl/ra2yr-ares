// SPDX-License-Identifier: BSD-4-Clause
// Ares's initial payloads, kill experience, self-healing rate, local power drain and airstrike voice in the
// native Yuri's Revenge (ares/README.md): ported from Antares (vendor/antares/src/Ext/TechnoType/Body.cpp
// LoadFromINIFile; Ext/Techno/Body.cpp CreateInitialPayload, GetSelfHealAmount; Ext/Techno/Hooks.cpp
// BuildingClass_Place_InitialPayload 0x446EE2, FootClass_Put_InitialPayload 0x4D718C,
// TechnoClass_ShouldSelfHealOneStep 0x70BE80, AirstrikeClass_Fire_AirstrikeAttackVoice 0x41D940;
// Ext/Techno/Hooks.Veterancy.cpp TechnoClass_RegisterDestruction_Veterancy 0x702E9D; Ext/House/Hooks.cpp
// HouseClass_UpdatePower_LocalDrain1 0x508D32 / LocalDrain2 0x508D4A), Copyright (c) 2008+, All Ares
// Contributors.
//   [TechnoType] InitialPayload.Types= / InitialPayload.Nums=: what a new vehicle carries, or a new building
//   holds (infantry only: as occupants, absorbed by a bio reactor, or as passengers), the first time it is put
//   on the map. Mental Omega: SUNB, MAGNET, NAUT, DRACO, GHTNK (3 KNIGHT), CYCL, SALA (3 SALA_1, 1 SALA_2),
//   NABNKRR (2 E2), YAPOWRB (5 INIT).
//   [TechnoType] Experience.SpawnOwnerModifier= (a carrier's share of its spawns' kills; Ares default 0),
//   Experience.MindControlSelfModifier= (a mind controller's share of its slaves' kills; default 0),
//   Experience.FromAirstrike= (an airstrike designator gets its planes' kills), with the rest of Ares's
//   veterancy rule (Experience.PromotePassengers / FromPassengers / PassengerModifier /
//   MindControlVictimModifier / SpawnModifier / AirstrikeModifier read for it). Mental Omega: carriers 75%
//   (DEST, CARRIER, VCARR, YAHCR, LEVI, QUETZ, FAGUAR), YAHIVE 0%; Yuri, Yuri Prime, mastermind and the
//   psychic towers 100%; MORALES, AIMORA and CBRIS from airstrikes.
//   [TechnoType] SelfHealing.Rate= minutes between self-heal steps (default [General] RepairRate). Mental
//   Omega: ASSN .01, ZORB_N .015, GOTTER .02, ORCINX .01. SelfHealing.Amount= (and .RookieAmount/
//   .VeteranAmount/.EliteAmount; default 1) points a step, up to SelfHealing.Max= (and per rank; default
//   1.0) of its strength; SelfHealing.CombatDelay= frames without self-healing after damage lands (Red
//   Resurrection: 201 types).
//   [TechnoType] Drain.Local= (and Drain.Amount=): a drained power plant loses only its own output instead
//   of blacking out the house. Mental Omega: DISK.
//   [TechnoType] VoiceAirstrikeAttack= the voice when an airstrike starts (the designator's, else the
//   plane's, else [AudioVisual] AirstrikeAttackVoice). Mental Omega: BLIGHT.
// Not ported: CanBeDriven= (Antares reads it, on types and countries, and
// never uses it; Mental Omega sets it on the Special and Neutral countries), Refinery.UseStorage= (Mental
// Omega sets only the default "no": the money goes to the bank, which the decomp's Give_Tiberium already
// does; the decomp has no refinery storage to choose), promoting a gunner or occupant at once after
// a kill (the rank shows when it leaves).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "rules.h"
#include "_rules.h"
#include "abstract.h"
#include "airstrike.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "techno.h"
#include "techtype.h"
#include "unittype.h"
#include "airctype.h"
#include "voc.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace Unsorted { extern int CurrentFrame; }

namespace ares {
namespace {
enum { PAYLOADS = 16, NAME = 32 };

struct TypeExt {
    // InitialPayload.Types / .Nums; -1: unset
    int payload_count = -1;
    char payload[PAYLOADS][NAME];
    int num_count = 0;
    int nums[PAYLOADS];
    // veterancy (Antares TechnoTypeExt defaults)
    bool gain_passengers = false;   // Experience.PromotePassengers
    bool from_passengers = true;    // Experience.FromPassengers
    double passenger_mod = 1.0;     // Experience.PassengerModifier
    double mc_self = 0.0;           // Experience.MindControlSelfModifier
    double mc_victim = 1.0;         // Experience.MindControlVictimModifier
    double spawn_owner = 0.0;       // Experience.SpawnOwnerModifier
    double spawn_mod = 1.0;         // Experience.SpawnModifier
    bool from_airstrike = false;    // Experience.FromAirstrike
    double airstrike_mod = 1.0;     // Experience.AirstrikeModifier
    // SelfHealing.Rate (minutes)
    bool heal_rate_set = false;
    double heal_rate = 0.0;
    // SelfHealing.Amount / .Max (Rookie, Veteran, Elite) and .CombatDelay
    int heal_amount[3] = {1, 1, 1};
    double heal_max[3] = {1.0, 1.0, 1.0};
    int heal_combat_delay = 0;
    // Drain.Local / Drain.Amount
    bool drain_local = false;
    int drain_amount = 0;
    // VoiceAirstrikeAttack ("" unset)
    char airstrike_voice[NAME];
    TypeExt()
    {
        memset(payload, 0, sizeof payload);
        memset(nums, 0, sizeof nums);
        airstrike_voice[0] = '\0';
    }
};
TypeExt const defaults;
ExtMap<TechnoTypeClass, TypeExt> types;

// SelfHealing.CombatDelay: the frame until which a techno counts as in combat.
struct Combat { int until = 0; };
ExtMap<TechnoClass, Combat> combat;

// The objects whose payload was made (Antares TechnoExt PayloadCreated); only those of a type with one.
struct Made { char unused; };
ExtMap<TechnoClass, Made> made;

int logged = 0;
bool log_on() { return getenv("RA2_NATIVE_ARES_LOG") != NULL && logged < 40; }

TypeExt const &ext_of(TechnoTypeClass const *type)
{
    TypeExt const *e = type ? types.find(type) : NULL;
    return e ? *e : defaults;
}

bool text_of(CCINIClass &ini, char const *section, char const *key, char *out, int size)
{
    return ini.Get_String(section, key, "", out, size) > 0 && out[0];
}

// Ares's Parser<double>: a number, a percentage when it has '%'.
bool read_double(CCINIClass &ini, char const *section, char const *key, double &value)
{
    char text[64];
    double v = 0.0;
    if (!text_of(ini, section, key, text, sizeof text) || sscanf(text, "%lf", &v) != 1) return false;
    if (strchr(text, '%')) v *= 0.01;
    value = v;
    return true;
}

bool read_bool(CCINIClass &ini, char const *section, char const *key, bool &value)
{
    char text[16];
    if (!text_of(ini, section, key, text, sizeof text)) return false;
    value = ini.Get_Bool(section, key, value);
    return true;
}

// Ares's Parser<int>: "$hex", "hexh" or decimal.
bool parse_int(char const *text, int &value)
{
    unsigned u = 0;
    size_t n = strlen(text);
    if (!n) return false;
    if (text[0] == '$') {
        if (sscanf(text, "$%x", &u) != 1) return false;
        value = (int)u;
    } else if (text[n - 1] == 'h' || text[n - 1] == 'H') {
        if (sscanf(text, "%x", &u) != 1) return false;
        value = (int)u;
    } else if (sscanf(text, "%d", &value) != 1) {
        return false;
    }
    return true;
}

char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') ++s;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) *--e = '\0';
    return s;
}

TechnoTypeClass const *techno_type_named(char const *name)
{
    for (int i = 0; i < InfantryTypes.Count(); ++i)
        if (InfantryTypes[i] && !strcasecmp(InfantryTypes[i]->Name(), name)) return InfantryTypes[i];
    for (int i = 0; i < UnitTypes.Count(); ++i)
        if (UnitTypes[i] && !strcasecmp(UnitTypes[i]->Name(), name)) return UnitTypes[i];
    for (int i = 0; i < AircraftTypes.Count(); ++i)
        if (AircraftTypes[i] && !strcasecmp(AircraftTypes[i]->Name(), name)) return AircraftTypes[i];
    for (int i = 0; i < BuildingTypes.Count(); ++i)
        if (BuildingTypes[i] && !strcasecmp(BuildingTypes[i]->Name(), name)) return BuildingTypes[i];
    return NULL;
}

// Antares's AddExperience: the receiver's own cost against the weighted victim's.
void add_experience(TechnoClass *techno, int victim_cost, double factor)
{
    int cost = techno->Techno_Type_Class()->Cost_Of(techno->House);
    int weighted = (int)(victim_cost * factor);
    if (cost > 0 && weighted > 0) techno->Veterancy.Made_A_Kill(cost, weighted);
}
}  // namespace

void techno2_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    TypeExt e;
    bool any = false;
    char text[512];

    if (text_of(ini, s, "InitialPayload.Types", text, sizeof text)) {
        any = true;
        e.payload_count = 0;
        for (char *tok = strtok(text, ","); tok && e.payload_count < PAYLOADS; tok = strtok(NULL, ",")) {
            char *name = trim(tok);
            if (!*name || !strcasecmp(name, "none") || !strcasecmp(name, "<none>")) continue;
            snprintf(e.payload[e.payload_count++], NAME, "%s", name);
        }
    }
    bool has_nums = false;
    if (text_of(ini, s, "InitialPayload.Nums", text, sizeof text)) {
        any = has_nums = true;
        for (char *tok = strtok(text, ","); tok && e.num_count < PAYLOADS; tok = strtok(NULL, ",")) {
            int v = 0;
            if (parse_int(trim(tok), v)) e.nums[e.num_count++] = v;
        }
    }
    bool b[4] = {};
    double d[7] = {};
    bool has_b[4], has_d[7];
    has_b[0] = read_bool(ini, s, "Experience.PromotePassengers", b[0] = defaults.gain_passengers);
    has_b[1] = read_bool(ini, s, "Experience.FromPassengers", b[1] = defaults.from_passengers);
    has_b[2] = read_bool(ini, s, "Experience.FromAirstrike", b[2] = defaults.from_airstrike);
    has_b[3] = read_bool(ini, s, "Drain.Local", b[3] = defaults.drain_local);
    has_d[0] = read_double(ini, s, "Experience.PassengerModifier", d[0]);
    has_d[1] = read_double(ini, s, "Experience.MindControlSelfModifier", d[1]);
    has_d[2] = read_double(ini, s, "Experience.MindControlVictimModifier", d[2]);
    has_d[3] = read_double(ini, s, "Experience.SpawnOwnerModifier", d[3]);
    has_d[4] = read_double(ini, s, "Experience.SpawnModifier", d[4]);
    has_d[5] = read_double(ini, s, "Experience.AirstrikeModifier", d[5]);
    has_d[6] = read_double(ini, s, "SelfHealing.Rate", d[6]);
    // Ares's Promotable: "SelfHealing.Amount" for all ranks, then SelfHealing.RookieAmount etc.
    static char const *const ranks[3] = {"Rookie", "Veteran", "Elite"};
    int heal_amount[3];
    double heal_max[3];
    bool has_heal = false;
    {
        TypeExt const *had = types.find(&type);
        TypeExt const &h = had ? *had : defaults;
        for (int r = 0; r < 3; ++r) { heal_amount[r] = h.heal_amount[r]; heal_max[r] = h.heal_max[r]; }
        char key[64], t[32];
        if (text_of(ini, s, "SelfHealing.Amount", t, sizeof t)) { has_heal = true; for (int &a : heal_amount) a = atoi(t); }
        double v;
        if (read_double(ini, s, "SelfHealing.Max", v)) { has_heal = true; for (double &m : heal_max) m = v; }
        for (int r = 0; r < 3; ++r) {
            snprintf(key, sizeof key, "SelfHealing.%sAmount", ranks[r]);
            if (text_of(ini, s, key, t, sizeof t)) { has_heal = true; heal_amount[r] = atoi(t); }
            snprintf(key, sizeof key, "SelfHealing.%sMax", ranks[r]);
            if (read_double(ini, s, key, v)) { has_heal = true; heal_max[r] = v; }
        }
    }
    char delay_text[32];
    bool has_delay = text_of(ini, s, "SelfHealing.CombatDelay", delay_text, sizeof delay_text);
    any |= has_heal || has_delay;
    char amount[32], voice[NAME];
    bool has_amount = text_of(ini, s, "Drain.Amount", amount, sizeof amount);
    bool has_voice = text_of(ini, s, "VoiceAirstrikeAttack", voice, sizeof voice);
    for (int i = 0; i < 4; ++i) any |= has_b[i];
    for (int i = 0; i < 7; ++i) any |= has_d[i];
    any |= has_amount || has_voice;
    if (!any) return;

    // Only the keys given change (a map's rules read again over the game's).
    TypeExt &x = *types.find_or_make(&type);
    if (has_heal) for (int r = 0; r < 3; ++r) { x.heal_amount[r] = heal_amount[r]; x.heal_max[r] = heal_max[r]; }
    if (has_delay) x.heal_combat_delay = atoi(delay_text);
    if (e.payload_count >= 0) {
        x.payload_count = e.payload_count;
        memcpy(x.payload, e.payload, sizeof x.payload);
    }
    if (has_nums) {
        x.num_count = e.num_count;
        memcpy(x.nums, e.nums, sizeof x.nums);
    }
    if (has_b[0]) x.gain_passengers = b[0];
    if (has_b[1]) x.from_passengers = b[1];
    if (has_b[2]) x.from_airstrike = b[2];
    if (has_b[3]) x.drain_local = b[3];
    if (has_d[0]) x.passenger_mod = d[0];
    if (has_d[1]) x.mc_self = d[1];
    if (has_d[2]) x.mc_victim = d[2];
    if (has_d[3]) x.spawn_owner = d[3];
    if (has_d[4]) x.spawn_mod = d[4];
    if (has_d[5]) x.airstrike_mod = d[5];
    if (has_d[6]) { x.heal_rate_set = true; x.heal_rate = d[6]; }
    if (has_amount) parse_int(trim(amount), x.drain_amount);
    if (has_voice) {
        if (!strcasecmp(voice, "none") || !strcasecmp(voice, "<none>")) x.airstrike_voice[0] = '\0';
        else snprintf(x.airstrike_voice, NAME, "%s", voice);
    }
}

void techno2_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

// ---- InitialPayload ------------------------------------------------------------------------------------

// BuildingClass::Grand_Opening (0x446EE2) and FootClass::Unlimbo (0x4D718C): Antares CreateInitialPayload,
// once per object.
void payload_create(TechnoClass *techno)
{
    if (!techno) return;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    TypeExt const *e = type ? types.find(type) : NULL;
    if (!e || e->payload_count <= 0 || made.find(techno)) return;
    made.find_or_make(techno);

    BuildingClass *bld = techno->Fetch_RTTI() == RTTI_BUILDING ? (BuildingClass *)techno : NULL;
    BuildingTypeClass const *btype = bld ? bld->Class : NULL;
    int free_slots = (bld && btype->CanBeOccupied) ? btype->MaxNumberOccupants - bld->GetOccupantCount()
                                                   : type->MaxPassengers - techno->Cargo.How_Many();

    for (int i = 0; i < e->payload_count; ++i) {
        TechnoTypeClass const *what = techno_type_named(e->payload[i]);
        if (!what) continue;
        // buildings and aircraft are no payload, and a building's payload is infantry
        RTTIType kind = what->Fetch_RTTI();
        if (kind == RTTI_BUILDINGTYPE || kind == RTTI_AIRCRAFTTYPE || (bld && kind != RTTI_INFANTRYTYPE)) continue;

        // no nums: 1 each; fewer nums than types: the last one for the rest
        int num = 1;
        if (e->num_count > 0) num = e->nums[(i + 1 < e->num_count ? i + 1 : e->num_count) - 1];
        int count = num < free_slots ? num : free_slots;
        free_slots -= count;

        for (int j = 0; j < count; ++j) {
            // made from inside the carrier's own placement; ScenarioInit cleared as Antares does (else the
            // payload loses its Academy veterancy)
            int scenario_init = ScenarioInit;
            ScenarioInit = 0;
            ObjectClass *object = what->Create_One_Of(techno->House);
            ScenarioInit = scenario_init;
            if (!object) continue;

            if (bld) {
                InfantryClass *inf = (InfantryClass *)object;
                if (btype->CanBeOccupied) {
                    bld->Occupants.Add(inf);
                    bld->UpdateThreatInCell(bld->Get_Cell_Ptr());
                } else {
                    inf->Limbo();
                    if (btype->InfantryAbsorb) {
                        inf->Absorbed = true;
                        if (inf->CountedAsOwnedSpecial) {
                            --inf->House->CurInfantry;
                            inf->CountedAsOwnedSpecial = false;
                        }
                        if (btype->ExtraPower > 0) bld->House->RecalcPower = true;
                    } else {
                        inf->Transmit_Message(RADIO_HELLO, bld);
                    }
                    bld->Cargo.Attach(inf);
                    inf->AbortMotion();
                }
            } else {
                FootClass *foot = (FootClass *)object;
                foot->Set_Coord(techno->Get_Coord());
                // without this the payload counts as never on the map, and an open-topped carrier then
                // standing where the payload could not walk will not let it fire (Antares)
                foot->IsInPlayfield = true;
                foot->Limbo();
                if (type->OpenTopped) techno->EnteredOpenTopped(foot);
                foot->Transporter = techno;
                bool voices = DAT_008464AC;
                DAT_008464AC = false;
                techno->AddPassenger(foot);
                DAT_008464AC = voices;
            }
            if (log_on()) {
                ++logged;
                fprintf(stderr, "ares: initial payload %s %d/%d into %s\n", what->Name(), j + 1, count, type->Name());
            }
        }
    }
}

void payload_techno_removed(TechnoClass const *techno) { made.remove(techno); combat.remove(techno); }

// After a load: the flags its save has (payload_load); a save without them takes everything that has been on
// the map as having its payload (a carrier still in a factory gets it when it comes out).
void payload_after_load()
{
    made.clear();
    combat.clear();
    for (int i = 0; i < Technos.Count(); ++i) {
        TechnoClass *t = Technos[i];
        if (!t) continue;
        TypeExt const *e = types.find(t->Techno_Type_Class());
        if (!e || e->payload_count <= 0) continue;
        if (!t->IsInLimbo || t->Transporter != NULL || t->IsInPlayfield) made.find_or_make(t);
    }
}

// The saved game's flags (ares_save.cpp; Antares TechnoExt PayloadCreated): they take the place of the ones
// payload_after_load inferred.
int payload_save(SaveOut &out)
{
    int entries = 0;
    made.each([&](TechnoClass const *, Made *) { ++entries; });
    out.i32(entries);
    made.each([&](TechnoClass const *techno, Made *) { out.techno(techno); });
    return entries;
}

int payload_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    if (!in.ok) return 0;
    made.clear();
    for (int i = 0; i < entries && in.ok; ++i) {
        TechnoClass *techno = in.techno();
        if (!techno || !in.ok) continue;
        made.find_or_make(techno);
        ++restored;
    }
    return restored;
}

// ---- veterancy ------------------------------------------------------------------------------------------

// TechnoClass::RegisterDestruction (Antares TechnoClass_RegisterDestruction_Veterancy 0x702E9D, to
// 0x702FF5): who gains experience for a kill, replacing the game's chain. `points` is the victim's
// weighted cost. Returns true (the game's chain skipped).
bool kill_experience(TechnoClass *victim, TechnoClass *killer, int points)
{
    if (!killer) return false;
    double factor = 1.0;

    // an airstrike plane's kill goes to its designator when that says so
    if (killer->Airstrike != NULL) {
        if (TechnoClass *designator = killer->Airstrike->Owner) {
            TypeExt const &d = ext_of(designator->Techno_Type_Class());
            if (d.from_airstrike) {
                if (log_on()) {
                    ++logged;
                    fprintf(stderr, "ares: airstrike kill by %s credited to designator %s\n",
                        killer->Techno_Type_Class()->Name(), designator->Techno_Type_Class()->Name());
                }
                killer = designator;
                factor *= d.airstrike_mod;
            }
        }
    }

    TechnoTypeClass const *ktype = killer->Techno_Type_Class();
    TypeExt const &k = ext_of(ktype);
    TechnoClass *transport = killer->Transporter;
    bool allied = true;
    if (transport) allied = transport->House->Is_Ally(killer);

    TechnoClass *experience = NULL;
    if (killer->InOpenToppedTransport && transport) {
        // an open-topped transport's passenger: the transport gains, unless it is elite (or not allied)
        // and its passengers may
        TechnoTypeClass const *ttype = transport->Techno_Type_Class();
        TypeExt const &t = ext_of(ttype);
        if ((!ttype->IsTrainable || t.gain_passengers) && (transport->Veterancy.Is_Elite() || !allied) && ktype->IsTrainable) {
            experience = killer;
            factor *= t.passenger_mod;
        } else if (ttype->IsTrainable && t.from_passengers && allied) {
            experience = transport;
        }
    } else if (ktype->Gunner) {
        FootClass *gunner = killer->Cargo.Is_Something_Attached() ? killer->Cargo.Attached_Object() : NULL;
        if (ktype->IsTrainable && !killer->Veterancy.Is_Elite() && (!gunner || k.from_passengers)) {
            experience = killer;
        } else if (gunner && (killer->Veterancy.Is_Elite() || !k.from_passengers)
                   && gunner->Techno_Type_Class()->IsTrainable && k.gain_passengers) {
            experience = gunner;
            factor *= k.passenger_mod;
        }
    } else if (ktype->IsTrainable) {
        experience = killer;
    } else if (ktype->MissileSpawn) {
        if (TechnoClass *spawner = killer->SpawnOwner)
            if (spawner->Techno_Type_Class()->IsTrainable) experience = spawner;
    } else if (killer->CanOccupyFire()) {
        if (killer->Fetch_RTTI() == RTTI_BUILDING) {
            BuildingClass *b = (BuildingClass *)killer;
            InfantryClass *occupant = b->Occupants[b->FiringOccupantIndex];
            if (occupant && occupant->Class->IsTrainable) experience = occupant;
        }
    }

    // no experience by proxy through an enemy
    if (!experience || !experience->House->Is_Ally(killer)) return true;

    // a non-missile spawn: the spawn gains its share, its owner its own (Experience.SpawnOwnerModifier)
    TechnoClass *spawn = NULL;
    double spawn_factor = 1.0, owner_factor = 1.0;
    if (TechnoClass *spawner = experience->SpawnOwner) {
        TechnoTypeClass const *stype = spawner->Techno_Type_Class();
        if (!stype->MissileSpawn && stype->IsTrainable) {
            TypeExt const &s = ext_of(stype);
            spawn_factor = s.spawn_mod;
            owner_factor = s.spawn_owner;
            spawn = experience;
            experience = spawner;
            if (log_on() && owner_factor > 0.0) {
                ++logged;
                fprintf(stderr, "ares: spawn %s's kill: %d%% to its owner %s\n", spawn->Techno_Type_Class()->Name(),
                    (int)(owner_factor * 100 + 0.5), stype->Name());
            }
        }
    }

    // the mind controller gains too (Experience.MindControlSelfModifier)
    if (TechnoClass *controller = experience->MindControlledBy) {
        if (!controller->House->Is_Ally(victim->House)) {
            TechnoTypeClass const *ctype = controller->Techno_Type_Class();
            TypeExt const &c = ext_of(ctype);
            if (ctype->IsTrainable) {
                add_experience(controller, points, factor * c.mc_self);
                if (log_on() && c.mc_self > 0.0) {
                    ++logged;
                    fprintf(stderr, "ares: mind controller %s gets %d%% of %s's kill\n", ctype->Name(),
                        (int)(c.mc_self * 100 + 0.5), experience->Techno_Type_Class()->Name());
                }
            }
            factor *= c.mc_victim;
        }
    }

    add_experience(experience, points, factor * owner_factor);
    if (spawn) add_experience(spawn, points, factor * spawn_factor);
    return true;
}

// ---- self-healing ---------------------------------------------------------------------------------------

// TechnoClass::Should_Self_Heal_Now (Antares GetSelfHealAmount, 0x70BE80): frames between steps.
int self_heal_frames(TechnoClass const *techno)
{
    TypeExt const &e = ext_of(techno ? techno->Techno_Type_Class() : NULL);
    double rate = e.heal_rate_set ? e.heal_rate : Rule->RepairRate;
    int frames = (int)(rate * 900.0);
    if (frames < 1) frames = 1;
    if (e.heal_rate_set && log_on() && techno->Strength < techno->Techno_Type_Class()->MaxStrength
        && techno->Strength > 0 && Unsorted::CurrentFrame % frames == 0) {
        ++logged;
        fprintf(stderr, "ares: %s self-heals every %d frames\n", techno->Techno_Type_Class()->Name(), frames);
    }
    return frames;
}

// TechnoClass::Take_Damage, damage that landed (Antares TechnoClass_ReceiveDamage, SelfHealing.CombatDelay).
void self_heal_combat(TechnoClass *techno)
{
    if (!techno) return;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    TypeExt const *e = type ? types.find(type) : NULL;
    if (!e || e->heal_combat_delay <= 0) return;
    combat.find_or_make(techno)->until = Unsorted::CurrentFrame + e->heal_combat_delay;
}

// Antares TechnoExt::GetSelfHealAmount (0x70BE80, 0x6FA743): how much the techno heals this frame (0: none).
// The game's Should_Self_Heal_Now and its one point, with SelfHealing.Rate/Amount/Max/CombatDelay.
int self_heal_amount(TechnoClass const *techno)
{
    if (!techno) return 0;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (!type) return 0;
    if (Combat const *c = combat.find(techno)) if (Unsorted::CurrentFrame < c->until) return 0;
    if (!type->IsSelfHealing && !techno->Has_Ability(ABILITY_SELF_HEAL)) return 0;
    if (Unsorted::CurrentFrame % self_heal_frames(techno) != 0) return 0;
    TypeExt const &e = ext_of(type);
    int rank = techno->Veterancy.Is_Elite() ? 2 : techno->Veterancy.Is_Veteran() ? 1 : 0;
    int strength = type->MaxStrength;
    int max_health = (int)(e.heal_max[rank] * strength) + 1;
    if (max_health > strength) max_health = strength;
    if (max_health < 1) max_health = 1;
    int health = techno->Strength;
    if (!health || health >= max_health) return 0;
    int amount = e.heal_amount[rank];
    if (amount > max_health - health) amount = max_health - health;
    return amount < 0 ? 0 : amount;
}

// TechnoClass::AI's self-heal step (Antares TechnoClass_Update_SelfHeal 0x6FA743): none while crashing or sinking.
int self_heal_step(TechnoClass const *techno)
{
    if (!techno || techno->IsCrashing || techno->IsSinking) return 0;
    return self_heal_amount(techno);
}

// ---- local drain ----------------------------------------------------------------------------------------

// HouseClass::Recalc_Power_Drain, a drained building with output (Antares 0x508D32): with Drain.Local on
// the building or its drainer, only this building's output is taken off the house's power. true: local
// (the house is not blacked out for it).
bool drain_local(HouseClass *house, BuildingClass *building)
{
    if (!house || !building || !building->DrainingMe) return false;
    int output = building->Power_Output();
    if (output <= 0) return false;
    TypeExt const &b = ext_of(building->Techno_Type_Class());
    TypeExt const &d = ext_of(building->DrainingMe->Techno_Type_Class());
    if (!b.drain_local && !d.drain_local) return false;
    // the sign picks min or max; 0: the whole output
    struct L {
        static int limit(int value, int lim) { return lim <= 0 ? (value > -lim ? value : -lim) : (value < lim ? value : lim); }
    };
    int drain = L::limit(output, d.drain_amount);
    drain = L::limit(drain, b.drain_amount);
    if (drain > 0) house->Power -= drain;
    if (log_on()) {
        ++logged;
        fprintf(stderr, "ares: %s drains %d power from %s locally\n", building->DrainingMe->Techno_Type_Class()->Name(),
            drain > 0 ? drain : 0, building->Techno_Type_Class()->Name());
    }
    return true;
}

// ---- airstrike voice ------------------------------------------------------------------------------------

// AirstrikeClass::FUN_0041D860 (Antares 0x41D940): the plane's VoiceAirstrikeAttack, then the designator's.
int airstrike_attack_voice(AirstrikeClass const *strike)
{
    int index = Rule->AirstrikeAttackVoice;
    if (!strike) return index;
    TechnoClass const *sources[2] = {strike->FirstObject, strike->Owner};
    for (TechnoClass const *t : sources) {
        if (!t) continue;
        TypeExt const &e = ext_of(t->Techno_Type_Class());
        if (!e.airstrike_voice[0]) continue;
        int found = VocClass::FindIndex(e.airstrike_voice);
        if (found >= 0) index = found;
        if (log_on()) {
            ++logged;
            fprintf(stderr, "ares: airstrike voice %s (%d) from %s\n", e.airstrike_voice, found, t->Techno_Type_Class()->Name());
        }
    }
    return index;
}
}  // namespace ares
