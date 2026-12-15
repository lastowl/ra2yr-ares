// SPDX-License-Identifier: BSD-4-Clause
// Ares's techno odds and ends in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Ext/Techno/Hooks.cpp), Copyright (c) 2008+, All Ares Contributors.
//   Weapon managers per slot (TechnoClass_Init_1 0x6F407D, TechnoClass_Init_2 0x6F4103): a mind control,
//     parasite or temporal weapon in any weapon slot, elite ones included, gets its manager, not just the
//     primary; the parasite fires the slot it was made for (ParasiteClass_Update 0x62A020,
//     Parasite_ExitUnit 0x62A7B1, ParasiteClass_UpdateSquiddy 0x629804).
//   Gunners and temporal weapons (UnitClass_ReceiveGunner 0x74642C, UnitClass_RemoveGunner 0x74653C): an
//     IFV's own temporal weapon lets go and is kept while a temporal gunner rides, and is given back when
//     the gunner leaves; the unit takes it with it when it dies.
//   Carryall drops (AircraftClass_Carryall_Unload_DestroyCargo 0x416C4D, _UpdateCargo 0x416C94,
//     _Guard 0x416CF4): cargo that cannot be put down is destroyed with the carryall (C4Warhead), not
//     carried on forever; a dropped unit takes its cell (bridges, tiberium, crates), an unpowered one stays
//     off, and it guards where it landed, back in its team.
//   [TechnoType] DamageSmokeParticleSystems= / DamageSparksParticleSystems= (TechnoClass_ReceiveDamage_
//     SmokeParticles 0x702894, TechnoClass_Update_SparkParticles 0x6FAD49): the damage smoke and sparks to
//     pick from, any behaviour; by default the DamageParticleSystems= of the right behaviour, as the game.
//   [TechnoType] TiberiumRemains= (TechnoClass_ReceiveDamage_TiberiumHeal 0x702216; default TiberiumHeal=
//     with [General] TiberiumHealEnabled=): a destroyed techno leaves ore in its cell and the four next to it.
//   [CombatDamage] TiberiumExplosiveWarhead=, [AudioVisual] TiberiumExplosiveAnim= (UnitClass_Destroy_
//     TiberiumExplosive 0x738749): with TiberiumExplosive=yes a destroyed harvester explodes with the power of
//     its ore (the game adds it up and throws it away).
//   Visceroids (UnitClass_UpdatePosition_Visceroid 0x739F21): two small visceroids that meet in a cell become
//     one LargeVisceroid=, as in Tiberian Sun.
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "aircraft.h"
#include "anim.h"
#include "animtype.h"
#include "capmgr.h"
#include "cell.h"
#include "combat.h"
#include "foot.h"
#include "house.h"
#include "map.h"
#include "_map.h"
#include "parasite.h"
#include "partsys.h"
#include "psystype.h"
#include "airctype.h"
#include "partsys.hh"
#include "scenario.h"
#include "special.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"
#include "temporal.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
bool logging()
{
    static int on = -1;
    if (on < 0) on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return on;
}

struct SystemList {
    bool set = false;
    int count = 0;
    ParticleSystemTypeClass const *items[16];
};
struct HookType {
    SystemList smoke, sparks;
    int remains = -1;  // TiberiumRemains=: -1 unset
};
ExtMap<TechnoTypeClass, HookType> types;
ExtMap<TechnoClass, TemporalClass *> stashed;  // UnitClass_ReceiveGunner's MyOriginalTemporal

bool heal_enabled = false;
WarheadTypeClass const *explosive_warhead = nullptr;
AnimTypeClass const *explosive_anim = nullptr;

bool has(CCINIClass &ini, char const *section, char const *key)
{
    char text[32];
    return ini.Get_String(section, key, "", text, sizeof text) > 0;
}

void read_systems(CCINIClass &ini, char const *section, char const *key, SystemList &list)
{
    char text[512];
    if (!ini.Get_String(section, key, "", text, sizeof text)) return;
    list.set = true;
    list.count = 0;
    for (char *save = nullptr, *tok = strtok_r(text, ",", &save); tok && list.count < 16; tok = strtok_r(nullptr, ",", &save)) {
        while (*tok == ' ' || *tok == '\t') ++tok;
        char *end = tok + strlen(tok);
        while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
        if (!*tok || !strcasecmp(tok, "none") || !strcasecmp(tok, "<none>")) continue;
        list.items[list.count++] = ParticleSystemTypeClass::Find_Or_Make(tok);
    }
}

HookType const *of(TechnoTypeClass const *type) { return type ? types.find(type) : nullptr; }

// The type's own list, else DamageParticleSystems= of the behaviour.
void systems(TechnoTypeClass const *type, SystemList const HookType::*which, int behaviour,
             DynamicVectorClass<ParticleSystemTypeClass const *> &out)
{
    HookType const *e = of(type);
    if (e && (e->*which).set) {
        for (int i = 0; i < (e->*which).count; ++i) out.Add((e->*which).items[i]);
        static int told = 0;
        if (logging() && told < 10) {
            ++told;
            fprintf(stderr, "ares: %s damage %s from its own list (%d)\n", type->Name(), behaviour ? "sparks" : "smoke", (e->*which).count);
        }
        return;
    }
    for (int i = 0; i < type->DamageParticleSystems.Count(); ++i)
        if (type->DamageParticleSystems[i]->BehavesLike == behaviour) out.Add(type->DamageParticleSystems[i]);
}

// The slot of the first weapon (normal or elite) whose warhead does what test asks.
template <class F> int slot_of(TechnoTypeClass const *type, F test)
{
    if (!type) return -1;
    for (int i = 0; i < TechnoTypeClass::MAX_WEAPONS; ++i) {
        WeaponTypeClass const *w = type->Weapons[i].Weapon;
        if (w && w->WarheadPtr && test(w->WarheadPtr)) return i;
        w = type->EliteWeapons[i].Weapon;
        if (w && w->WarheadPtr && test(w->WarheadPtr)) return i;
    }
    return -1;
}
}  // namespace

void technohooks_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *s = type.Name();
    bool any = has(ini, s, "DamageSmokeParticleSystems") || has(ini, s, "DamageSparksParticleSystems")
               || has(ini, s, "TiberiumRemains");
    if (!any && !types.find(&type)) return;
    HookType &e = *types.find_or_make(&type);
    read_systems(ini, s, "DamageSmokeParticleSystems", e.smoke);
    read_systems(ini, s, "DamageSparksParticleSystems", e.sparks);
    if (has(ini, s, "TiberiumRemains")) e.remains = ini.Get_Bool(s, "TiberiumRemains", false) ? 1 : 0;
}

void technohooks_type_removed(AbstractTypeClass const *type) { types.remove((TechnoTypeClass const *)type); }

void technohooks_read_rules(CCINIClass &ini)
{
    heal_enabled = ini.Get_Bool("General", "TiberiumHealEnabled", heal_enabled);
    char text[64];
    if (ini.Get_String("CombatDamage", "TiberiumExplosiveWarhead", "", text, sizeof text))
        explosive_warhead = (!text[0] || !strcasecmp(text, "none")) ? nullptr : WarheadTypeClass::Find_Or_Make(text);
    if (ini.Get_String("AudioVisual", "TiberiumExplosiveAnim", "", text, sizeof text))
        explosive_anim = (!text[0] || !strcasecmp(text, "none")) ? nullptr : AnimTypeClass::Find_Or_Make(text);
}

// ---- weapon managers per slot ----------------------------------------------------------------------

// TechnoClass::Init (0x6F407D..0x6F41C0): the capture, parasite and temporal managers of any slot.
void techno_init_managers(TechnoClass *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    if (!type) return;
    bool foot = techno->Fetch_RTTI() != RTTI_BUILDING;
    for (int i = 0; i < TechnoTypeClass::MAX_WEAPONS; ++i) {
        for (int elite = 0; elite < 2; ++elite) {
            WeaponTypeClass const *w = elite ? type->EliteWeapons[i].Weapon : type->Weapons[i].Weapon;
            if (!w || !w->WarheadPtr) continue;
            WarheadTypeClass const *wh = w->WarheadPtr;
            if (wh->MindControl && !techno->CaptureManager)
                techno->CaptureManager = new CaptureManagerClass(techno, w->Attack, w->InfiniteMindControl);
            if (wh->Temporal && !techno->TemporalImUsing) {
                techno->TemporalImUsing = new TemporalClass(techno);
                techno->TemporalImUsing->WarpPerStep = w->Attack;
            }
            if (wh->Parasite && foot && !static_cast<FootClass *>(techno)->ParasiteImUsing)
                static_cast<FootClass *>(techno)->ParasiteImUsing = new ParasiteClass(static_cast<FootClass *>(techno));
            if (i > 0 && (wh->MindControl || wh->Temporal || wh->Parasite) && logging()) {
                static int told = 0;
                if (told++ < 10) fprintf(stderr, "ares: %s gets the %s manager of weapon slot %d\n", type->Name(),
                    wh->MindControl ? "capture" : wh->Temporal ? "temporal" : "parasite", i);
            }
        }
    }
}

// ParasiteClass: the weapon of the slot the parasite was made for.
WeaponTypeClass *parasite_weapon(FootClass const *owner)
{
    if (!enabled) return owner->Get_Class_Weapon_Data(0)->Weapon;
    int slot = slot_of(owner->Techno_Type_Class(), [](WarheadTypeClass const *wh) { return wh->Parasite; });
    WeaponDataStruct const *data = owner->Get_Class_Weapon_Data(slot < 0 ? 0 : slot);
    if (!data || !data->Weapon) data = owner->Get_Class_Weapon_Data(0);
    return data->Weapon;
}

// ---- gunners -----------------------------------------------------------------------------------------

// UnitClass::ReceiveGunner's start: the unit's own temporal lets go and is put aside.
void gunner_received(UnitClass *unit)
{
    TemporalClass *own = unit->TemporalImUsing;
    if (!own) return;
    own->LetGo();
    *stashed.find_or_make(unit) = own;
    unit->TemporalImUsing = nullptr;
    if (logging()) fprintf(stderr, "ares: %s keeps its own temporal while a gunner rides\n", unit->Class->Name());
}

// UnitClass::RemoveGunner: the unit's own temporal back (none if it had none).
TemporalClass *gunner_removed(UnitClass *unit)
{
    TemporalClass **own = stashed.find(unit);
    TemporalClass *back = own ? *own : nullptr;
    if (own) stashed.remove(unit);
    if (back && logging()) fprintf(stderr, "ares: %s gets its own temporal back\n", unit->Class->Name());
    return back;
}

// ~TechnoClass: the temporal a dead IFV kept goes with it (by address only).
void gunner_techno_removed(TechnoClass const *techno)
{
    if (!stashed.size()) return;
    TemporalClass **own = stashed.find(techno);
    if (!own) return;
    TemporalClass *t = *own;
    stashed.remove(techno);
    delete t;
}

void technohooks_after_load() { stashed.clear(); }

int technohooks_save(SaveOut &out)
{
    int count = 0;
    stashed.each([&](TechnoClass const *, TemporalClass **t) { if (*t) ++count; });
    out.i32(count);
    stashed.each([&](TechnoClass const *techno, TemporalClass **t) {
        if (!*t) return;
        int index = -1;
        for (int i = 0; i < Temporals.Count(); ++i)
            if (Temporals[i] == *t) { index = i; break; }
        out.techno(techno);
        out.i32(index);
    });
    return count;
}

int technohooks_load(SaveIn &in)
{
    int count = in.i32(), restored = 0;
    for (int n = 0; n < count && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        int index = in.i32();
        if (!techno || !in.ok || index < 0 || index >= Temporals.Count()) continue;
        *stashed.find_or_make(techno) = Temporals[index];
        ++restored;
    }
    return restored;
}

// ---- carryalls ---------------------------------------------------------------------------------------

// AircraftClass::Drop_Off_Cargo: cargo that cannot be put down dies with the carryall.
void carryall_drop_failed(AircraftClass *carryall, FootClass *cargo)
{
    if (logging()) fprintf(stderr, "ares: %s cannot put down %s: both destroyed\n", carryall->Class->Name(), cargo->Techno_Type_Class()->Name());
    int damage = cargo->Strength;
    cargo->Take_Damage(damage, 0, Rule->C4Warhead, nullptr, true, true, nullptr);
    damage = carryall->Strength;
    carryall->Take_Damage(damage, 0, Rule->C4Warhead, nullptr, true, true, nullptr);
}

// The dropped unit takes its cell and stays off if it is unpowered.
void carryall_drop_update(FootClass *cargo)
{
    cargo->Per_Cell_Process(PCP_END);
    if (cargo->Deactivated && cargo->Locomotion && cargo->Locomotion->Is_Powered()) cargo->Locomotion->Power_Off();
}

// ... then guards where it landed, back in its team.
void carryall_drop_guard(FootClass *cargo)
{
    cargo->Transporter = nullptr;
    cargo->QueueMission(MISSION_GUARD, true);
    if (cargo->Team) cargo->Team->AddMember(cargo, false);
    if (logging()) fprintf(stderr, "ares: carryall dropped %s, guarding\n", cargo->Techno_Type_Class()->Name());
}

// ---- damage particles, tiberium ------------------------------------------------------------------------

void damage_spark_systems(TechnoClass const *techno, DynamicVectorClass<ParticleSystemTypeClass const *> &out)
{
    systems(techno->Techno_Type_Class(), &HookType::sparks, PSYS_BEHAVIOR_SPARK, out);
}

void damage_smoke_systems(TechnoClass const *techno, DynamicVectorClass<ParticleSystemTypeClass const *> &out)
{
    systems(techno->Techno_Type_Class(), &HookType::smoke, 0, out);
}

// TechnoClass::Take_Damage, destroyed: TiberiumRemains= leaves ore around the techno.
void techno_tiberium_remains(TechnoClass *techno)
{
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    HookType const *e = of(type);
    bool remains = e && e->remains >= 0 ? e->remains != 0 : (type->IsTiberiumHeal && heal_enabled);
    if (!remains) return;
    CellClass &center = Map[techno->Center_Coord()];
    static FacingType const around[] = {FACING_N, FACING_E, FACING_S, FACING_W, FACING_NONE};
    for (FacingType face : around) {
        CellClass &cell = face == FACING_NONE ? center : center.Adjacent_Cell(face);
        cell.Place_Tiberium((TiberiumType)0, Scen->RandomNumber(0, 2));
    }
    if (logging()) fprintf(stderr, "ares: %s destroyed, TiberiumRemains\n", type->Name());
}

// UnitClass::Explode: TiberiumExplosive=yes with the ore's power (the game adds it up and drops it).
void unit_tiberium_explosive(UnitClass *unit)
{
    float total = unit->Storage.Get_Total_Amount();
    if (logging() && total > 0.0f)
        fprintf(stderr, "ares: %s explodes carrying %.0f ore (TiberiumExplosive=%d, immune %d)\n", unit->Class->Name(), total,
            (int)Rule->IsExplosiveHarvester, (int)Scen->Special.IsHarvesterImmune);
    if (total <= 0.0f || !Rule->IsExplosiveHarvester || Scen->Special.IsHarvesterImmune) return;
    int power = 0;
    for (int i = 0; i < Tiberiums.Count(); ++i) power += (int)(unit->Storage.Get_Amount(i) * Tiberiums[i]->Power);
    if (power <= 0) return;
    Coord coord = unit->Center_Coord();
    if (explosive_warhead) Explosion_Damage(coord, power, unit, explosive_warhead, false, nullptr);
    if (explosive_anim) new AnimClass(explosive_anim, coord, 0, 1, ShapeFlags_Type(0x2600), -15, false);
    if (logging()) fprintf(stderr, "ares: %s explodes with its ore, power %d\n", unit->Class->Name(), power);
}

// UnitClass::Per_Cell_Process, PCP_END: a small visceroid that reached another becomes part of it.
bool visceroid_merge(UnitClass *unit)
{
    if (!unit->Class->SmallVisceroid) return false;
    UnitTypeClass const *large = Rule->LargeVisceroid;
    if (!large || !unit->NavCom || unit->NavCom->Fetch_RTTI() != RTTI_UNIT) return false;
    UnitClass *dest = static_cast<UnitClass *>(unit->NavCom);
    if (!dest->Class->SmallVisceroid || dest == unit) return false;
    if (!(unit->Get_Cell() == dest->Get_Cell())) return false;
    dest->Class = const_cast<UnitTypeClass *>(large);
    dest->Strength = large->MaxStrength;
    dest->UpdateThreatInCell(dest->Get_Cell_Ptr());
    if (logging()) fprintf(stderr, "ares: two visceroids become %s\n", large->Name());
    unit->Delete_Me();
    return true;
}
}  // namespace ares
