// SPDX-License-Identifier: BSD-4-Clause
// Ares's attached effects in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/AttachEffect.cpp; Ext/Techno/Body.cpp RecalculateStats; hooks
// TechnoClass_Update 0x6F9E50, TechnoClass_Remove 0x6F6AC9, TechnoClass_GetROF_AttachEffect
// 0x6FD0BF, BulletClass_Detonate's applyAttachedEffect, TemporalClass_UpdateA 0x71A84E),
// Copyright (c) 2008+, All Ares Contributors.
//   [Warhead] AttachEffect.*: what a hit puts on each techno in its CellSpread (the warhead must be
//   able to affect it and do more than nothing to its armour).
//   [TechnoType] AttachEffect.*: an effect the techno puts on itself, again each time it runs out
//   (after AttachEffect.Delay frames; AttachEffect.InitialDelay before the first), not while
//   deactivated.
//   Keys: Duration= frames (0: none), Cumulative= (no: a second hit renews the first), Animation=
//   (on the techno while the effect lasts), AnimResetOnReapply=, TemporalHidesAnim=,
//   PenetratesIronCurtain=, ForceDecloak=, DiscardOnEntry= (ends when it enters a transport or
//   building), FirepowerMultiplier=, ArmorMultiplier=, ROFMultiplier=, SpeedMultiplier=,
//   Cloakable=.
// The multipliers scale the game's FirepowerBias, ArmorBias and SpeedBias by what the effects add
// (Ares sets them from its own crate record: here a crate's bonus on top is kept). Mental Omega
// puts these on about 220 types: speed, armour and firepower changes and their animations.
// A saved game keeps the effects (attach_save/attach_load, the save's ARES stream, ares_save.cpp); a save
// without them loads with none. Not ported: carrying them across a deploy into a building and back
// (Antares Misc/Bugfixes.cpp).
#include "always.h"
#include "ccini.h"
#include "globals.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "foot.h"
#include "house.h"
#include "techno.h"
#include "techtype.h"
#include "warhead.h"
#include "ext_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
struct EffectType {
    int duration = 0;
    bool cumulative = false;
    bool force_decloak = false;
    bool discard_on_entry = false;
    AnimTypeClass *anim = nullptr;
    bool anim_reset = false;
    bool temporal_hides_anim = false;
    bool penetrates_ic = false;
    double firepower = 1.0, armor = 1.0, rof = 1.0, speed = 1.0;
    bool cloakable = false;
    int delay = 0;
    int initial_delay = 0;
};

enum { EFFECTS_MAX = 16, NOT_YET = 0x7FFFFFFF };
struct Effect {
    EffectType const *type;
    int left;
    HouseClass *invoker;
    AnimClass *anim;
};
struct TechnoEffects {
    Effect list[EFFECTS_MAX];
    int count = 0;
    bool recreate_anims = false;
    // What the effects put on the game's biases (to take it off again), and their rate of fire factor.
    double applied_firepower = 1.0, applied_armor = 1.0, applied_speed = 1.0;
    double rof = 1.0;
    bool cloak_forced = false, cloak_before = false;
    // The type's own effect: 0 not on, 1 on, 2 the type has none; frames before it goes on again.
    int own_state = 0;
    int own_delay = NOT_YET;
};

ExtMap<WarheadTypeClass, EffectType> warhead_effects;
ExtMap<TechnoTypeClass, EffectType> own_effects;
ExtMap<TechnoClass, TechnoEffects> technos;
int logged = 0;

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != nullptr; }

// Reads the keys present over e; whether any was.
bool read(EffectType &e, CCINIClass &ini, char const *section)
{
    char text[64];
    bool any = false;
#define ARES_AE_HAS(key) (ini.Get_String(section, "AttachEffect." key, "", text, sizeof text) && text[0] && (any = true))
    if (ARES_AE_HAS("Duration")) e.duration = atoi(text);
    if (ARES_AE_HAS("Cumulative")) e.cumulative = ini.Get_Bool(section, "AttachEffect.Cumulative", e.cumulative);
    if (ARES_AE_HAS("ForceDecloak")) e.force_decloak = ini.Get_Bool(section, "AttachEffect.ForceDecloak", e.force_decloak);
    if (ARES_AE_HAS("DiscardOnEntry")) e.discard_on_entry = ini.Get_Bool(section, "AttachEffect.DiscardOnEntry", e.discard_on_entry);
    if (ARES_AE_HAS("Animation")) e.anim = AnimTypeClass::Find_Or_Make(text);
    if (ARES_AE_HAS("AnimResetOnReapply")) e.anim_reset = ini.Get_Bool(section, "AttachEffect.AnimResetOnReapply", e.anim_reset);
    if (ARES_AE_HAS("TemporalHidesAnim")) e.temporal_hides_anim = ini.Get_Bool(section, "AttachEffect.TemporalHidesAnim", e.temporal_hides_anim);
    if (ARES_AE_HAS("PenetratesIronCurtain")) e.penetrates_ic = ini.Get_Bool(section, "AttachEffect.PenetratesIronCurtain", e.penetrates_ic);
    if (ARES_AE_HAS("FirepowerMultiplier")) e.firepower = ini.Get_Float(section, "AttachEffect.FirepowerMultiplier", e.firepower);
    if (ARES_AE_HAS("ArmorMultiplier")) e.armor = ini.Get_Float(section, "AttachEffect.ArmorMultiplier", e.armor);
    if (ARES_AE_HAS("ROFMultiplier")) e.rof = ini.Get_Float(section, "AttachEffect.ROFMultiplier", e.rof);
    if (ARES_AE_HAS("SpeedMultiplier")) e.speed = ini.Get_Float(section, "AttachEffect.SpeedMultiplier", e.speed);
    if (ARES_AE_HAS("Cloakable")) e.cloakable = ini.Get_Bool(section, "AttachEffect.Cloakable", e.cloakable);
    if (ARES_AE_HAS("Delay")) e.delay = atoi(text);
    if (ARES_AE_HAS("InitialDelay")) e.initial_delay = atoi(text);
#undef ARES_AE_HAS
    return any;
}

bool cloaked(TechnoClass const *techno) { return techno->Cloak == CLOAKED || techno->Cloak == CLOAKING; }

void kill_anim(Effect &effect)
{
    AnimClass *anim = effect.anim;
    effect.anim = NULL;
    if (anim) {
        anim->Attach_To(NULL);
        anim->Delete_Me();
    }
}

void create_anim(TechnoClass *owner, Effect &effect)
{
    EffectType const *type = effect.type;
    if (cloaked(owner) || (owner->TemporalTargetingMe && type->temporal_hides_anim)) return;
    if (!type->anim) return;
    kill_anim(effect);
    AnimClass *anim = new AnimClass(type->anim, owner->Center_Coord(), 0, 1);
    if (!anim) return;
    anim->Attach_To(owner);
    anim->RemainingIterations = 0xFF;
    if (effect.invoker) anim->Owner = effect.invoker;
    effect.anim = anim;
}

void recalculate(TechnoClass *techno, TechnoEffects &e)
{
    double firepower = 1.0, armor = 1.0, speed = 1.0, rof = 1.0;
    bool cloak = false;
    for (int i = 0; i < e.count; ++i) {
        EffectType const *t = e.list[i].type;
        firepower *= t->firepower;
        armor *= t->armor;
        speed *= t->speed;
        rof *= t->rof;
        cloak |= t->cloakable;
    }
    // Take off what was on and put on the new: a crate's change since stays.
    if (e.applied_firepower != 0.0) techno->FirepowerBias = techno->FirepowerBias / e.applied_firepower * firepower;
    if (e.applied_armor != 0.0) techno->ArmorBias = techno->ArmorBias / e.applied_armor * armor;
    if (techno->Is_Foot() && e.applied_speed != 0.0) {
        FootClass *foot = (FootClass *)techno;
        foot->SpeedBias = foot->SpeedBias / e.applied_speed * speed;
    }
    e.applied_firepower = firepower;
    e.applied_armor = armor;
    e.applied_speed = speed;
    e.rof = rof;
    if (cloak && !e.cloak_forced) {
        e.cloak_before = techno->IsCloakable;
        e.cloak_forced = true;
        techno->IsCloakable = true;
    } else if (!cloak && e.cloak_forced) {
        e.cloak_forced = false;
        techno->IsCloakable = e.cloak_before;
    }
}

void decloak(TechnoClass *target, EffectType const *type)
{
    if (type->force_decloak && cloaked(target)) target->Do_Uncloak(true);
}

bool attach(TechnoClass *target, EffectType const *type, int duration, HouseClass *invoker)
{
    if (!target || (target->IsIronCurtained() && !type->penetrates_ic)) return false;
    TechnoEffects &e = *technos.find_or_make(target);
    if (!type->cumulative) {
        for (int i = 0; i < e.count; ++i) {
            if (e.list[i].type != type) continue;
            e.list[i].left = type->duration;
            if (type->anim && type->anim_reset) create_anim(target, e.list[i]);
            decloak(target, type);
            return true;
        }
    }
    if (e.count >= EFFECTS_MAX) return false;
    Effect &effect = e.list[e.count++];
    effect.type = type;
    effect.left = duration;
    effect.invoker = invoker;
    effect.anim = NULL;
    create_anim(target, effect);
    recalculate(target, e);
    decloak(target, type);
    static int stat_logged = 0;
    if (logging() && type->duration != 1 && stat_logged < 40) {
        ++stat_logged;
        fprintf(stderr, "ares: AttachEffect on %s (%d now): firepower %.2f armour %.2f speed %.2f rof %.2f\n",
            target->Techno_Type_Class()->Name(), e.count, target->FirepowerBias, target->ArmorBias,
            target->Is_Foot() ? ((FootClass *)target)->SpeedBias : 1.0, e.rof);
    }
    return true;
}
}  // namespace

void attach_read_warhead(WarheadTypeClass &warhead, CCINIClass &ini)
{
    EffectType e = warhead_effects.find(&warhead) ? *warhead_effects.find(&warhead) : EffectType();
    if (read(e, ini, warhead.Name())) *warhead_effects.find_or_make(&warhead) = e;
}

void attach_warhead_removed(WarheadTypeClass const *warhead) { warhead_effects.remove(warhead); }

void attach_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    EffectType e = own_effects.find(&type) ? *own_effects.find(&type) : EffectType();
    if (read(e, ini, type.Name())) *own_effects.find_or_make(&type) = e;
}

void attach_type_removed(AbstractTypeClass const *type) { own_effects.remove((TechnoTypeClass const *)type); }

// BulletClass::Detonate: the warhead's effect on each techno in its spread.
void attach_detonate(WarheadTypeClass const *warhead, Coord const &coord, HouseClass *invoker)
{
    if (!warhead) return;
    EffectType const *type = warhead_effects.find(warhead);
    if (!type || !type->duration) return;
    int reach = (int)(warhead->SpreadFactor * 256.0f);
    if (reach < 128) reach = 128;
    int hit = 0;
    for (int i = Technos.Count() - 1; i >= 0; --i) {
        TechnoClass *techno = Technos[i];
        if (!techno || techno->IsInLimbo || !techno->IsActive || techno->Strength <= 0) continue;
        TechnoTypeClass const *ttype = techno->Techno_Type_Class();
        if (!ttype) continue;
        if (techno->Center_Coord().Distance_To(coord) > reach) continue;
        if (invoker && !warhead_can_affect(warhead, techno, invoker)) continue;
        double v = ARES_MODIFIER(warhead, ttype->Armor);
        if (v < 0.001 && v > -0.001) continue;
        if (attach(techno, type, type->duration, invoker)) ++hit;
    }
    if (hit && logging() && logged++ < 30)
        fprintf(stderr, "ares: AttachEffect %s on %d for %d frames\n", warhead->Name(), hit, type->duration);
}

// TechnoClass::AI: the effects count down and end; the type's own goes on.
void attach_update(TechnoClass *techno)
{
    if (!techno || techno->IsInLimbo || techno->IsImmobilized || techno->Transporter) return;
    TechnoTypeClass const *ttype = techno->Techno_Type_Class();
    EffectType const *own = ttype ? own_effects.find(ttype) : NULL;
    TechnoEffects *e = technos.find(techno);
    if (!e && (!own || !own->duration)) return;
    if (!e) e = technos.find_or_make(techno);

    if (e->count) {
        if (cloaked(techno)) {
            if (!e->recreate_anims) {
                for (int i = 0; i < e->count; ++i) kill_anim(e->list[i]);
                e->recreate_anims = true;
            }
        } else if (techno->TemporalTargetingMe) {
            if (!e->recreate_anims) {
                for (int i = 0; i < e->count; ++i)
                    if (e->list[i].type->temporal_hides_anim) kill_anim(e->list[i]);
                e->recreate_anims = true;
            }
        } else if (e->recreate_anims) {
            for (int i = 0; i < e->count; ++i)
                if (!e->list[i].anim) create_anim(techno, e->list[i]);
            e->recreate_anims = false;
        }

        int kept = 0;
        bool ended = false;
        for (int i = 0; i < e->count; ++i) {
            Effect &effect = e->list[i];
            int left = effect.left;
            if (left > 0) --left;
            bool own_type = own && effect.type == own;
            if (own_type && techno->Deactivated) left = 0;
            if (!left) {
                if (own_type) { e->own_state = 0; e->own_delay = own->delay; }
                kill_anim(effect);
                ended = true;
                continue;
            }
            effect.left = left;
            e->list[kept++] = effect;
        }
        e->count = kept;
        if (ended) {
            recalculate(techno, *e);
            static int end_logged = 0;
            if (logging() && end_logged < 20 && (!own || own->duration != 1)) {
                ++end_logged;
                fprintf(stderr, "ares: AttachEffect ended on %s (%d left): firepower %.3f armour %.3f speed %.3f rof %.2f\n",
                    ttype->Name(), e->count, techno->FirepowerBias, techno->ArmorBias,
                    techno->Is_Foot() ? ((FootClass *)techno)->SpeedBias : 1.0, e->rof);
            }
        }
    }

    if (e->own_state == 0) {
        if (!own || !own->duration) { e->own_state = 2; return; }
        int delay = e->own_delay;
        if (delay == NOT_YET) delay = own->initial_delay;
        if (!delay) {
            if (!techno->Deactivated && attach(techno, own, own->duration, techno->House)) e->own_state = 1;
            e->own_delay = 0;
        } else if (delay > 0) {
            e->own_delay = delay - 1;
        }
    }
}

// TechnoClass::Limbo (into a transport or building, or off the map): the animations go, and the
// effects marked DiscardOnEntry.
void attach_limbo(TechnoClass *techno)
{
    TechnoEffects *e = technos.find(techno);
    if (!e || !e->count) return;
    int kept = 0;
    bool dropped = false;
    for (int i = 0; i < e->count; ++i) {
        kill_anim(e->list[i]);
        if (e->list[i].type->discard_on_entry) { dropped = true; continue; }
        e->list[kept++] = e->list[i];
    }
    e->count = kept;
    if (dropped) recalculate(techno, *e);
    e->recreate_anims = true;
}

// TechnoClass::AnimPointerExpired: an effect's animation went on its own.
void attach_anim_gone(TechnoClass *techno, AnimClass const *anim)
{
    TechnoEffects *e = technos.find(techno);
    if (!e) return;
    for (int i = 0; i < e->count; ++i)
        if (e->list[i].anim == anim) { e->list[i].anim = NULL; e->recreate_anims = true; }
}

// The rate of fire factor (TechnoClass::Rearm_Delay).
double attach_rof(TechnoClass const *techno)
{
    TechnoEffects const *e = technos.find(techno);
    return e ? e->rof : 1.0;
}

// ~TechnoClass.
void attach_techno_removed(TechnoClass *techno)
{
    TechnoEffects *e = technos.find(techno);
    if (!e) return;
    for (int i = 0; i < e->count; ++i) kill_anim(e->list[i]);
    technos.remove(techno);
}

// A loaded game: its technos are new; attach_load puts back the effects its save has.
void attach_after_load()
{
    technos.clear();
}

// ---- the saved game (ares_save.cpp)

namespace {
// Where an effect's type is read from: 1 a warhead, 2 a techno type's own (0: not found).
int effect_source(EffectType const *type, AbstractTypeClass const *&from)
{
    int kind = 0;
    from = NULL;
    warhead_effects.each([&](WarheadTypeClass const *w, EffectType *e) { if (!kind && e == type) { kind = 1; from = w; } });
    own_effects.each([&](TechnoTypeClass const *t, EffectType *e) { if (!kind && e == type) { kind = 2; from = t; } });
    return kind;
}
}  // namespace

int attach_save(SaveOut &out)
{
    int entries = 0;
    technos.each([&](TechnoClass const *, TechnoEffects *) { ++entries; });
    out.i32(entries);
    technos.each([&](TechnoClass const *techno, TechnoEffects *e) {
        out.techno(techno);
        out.i32(e->count);
        for (int i = 0; i < e->count; ++i) {
            Effect const &effect = e->list[i];
            AbstractTypeClass const *from = NULL;
            int kind = effect_source(effect.type, from);
            out.u8(kind);
            out.type(kind == 1 ? ST_WARHEAD : ST_TECHNO, from);
            out.i32(effect.left);
            out.house(effect.invoker);
            out.anim(effect.anim);
        }
        out.flag(e->recreate_anims);
        out.f64(e->applied_firepower); out.f64(e->applied_armor); out.f64(e->applied_speed); out.f64(e->rof);
        out.flag(e->cloak_forced); out.flag(e->cloak_before);
        out.i32(e->own_state); out.i32(e->own_delay);
    });
    return entries;
}

int attach_load(SaveIn &in)
{
    int entries = in.i32(), restored = 0;
    for (int n = 0; n < entries && in.ok; ++n) {
        TechnoClass *techno = in.techno();
        TechnoEffects e;
        int count = in.i32();
        bool lost = false;
        for (int i = 0; i < count && in.ok; ++i) {
            int kind = (int)in.u8();
            AbstractTypeClass *from = in.type(kind == 1 ? ST_WARHEAD : ST_TECHNO);
            Effect effect;
            effect.left = in.i32();
            effect.invoker = in.house();
            effect.anim = in.anim();
            EffectType const *type = !from ? NULL
                : kind == 1 ? warhead_effects.find((WarheadTypeClass const *)from)
                : own_effects.find((TechnoTypeClass const *)from);
            effect.type = type;
            // the animation must still be this techno's (else it is made again)
            if (effect.anim && (!type || effect.anim->OwnerObject != techno || effect.anim->Type != type->anim)) effect.anim = NULL;
            if (!type || e.count >= EFFECTS_MAX) { lost = true; continue; }
            if (type->anim && !effect.anim) e.recreate_anims = true;
            e.list[e.count++] = effect;
        }
        e.recreate_anims = in.flag() || e.recreate_anims;
        e.applied_firepower = in.f64(); e.applied_armor = in.f64(); e.applied_speed = in.f64(); e.rof = in.f64();
        e.cloak_forced = in.flag(); e.cloak_before = in.flag();
        e.own_state = in.i32(); e.own_delay = in.i32();
        if (!techno || !in.ok) continue;
        TechnoEffects &into = *technos.find_or_make(techno);
        into = e;
        // the game's biases still carry what the saved effects put on them: an effect lost takes its share off
        if (lost) recalculate(techno, into);
        ++restored;
    }
    return restored;
}
// A techno changed type in place (ares_convert.cpp; Antares TechnoExt::UpdateType): the old type's own
// effect goes, and the new type's goes on at the next update (after its AttachEffect.InitialDelay).
void attach_type_changed(TechnoClass *techno, TechnoTypeClass const *from)
{
    TechnoEffects *e = technos.find(techno);
    if (!e) return;
    EffectType const *old = from ? own_effects.find(from) : NULL;
    int kept = 0;
    bool dropped = false;
    for (int i = 0; i < e->count; ++i) {
        if (old && !dropped && e->list[i].type == old) {
            kill_anim(e->list[i]);
            dropped = true;
            continue;
        }
        e->list[kept++] = e->list[i];
    }
    e->count = kept;
    if (dropped) recalculate(techno, *e);
    e->own_state = 0;
    e->own_delay = NOT_YET;
}

}  // namespace ares
