// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-object and per-house state in a saved game (ares/README.md): Antares keeps each extension's
// data in the save (Ext/*/Body.cpp SaveToStream/LoadFromStream, Ext/_Container.hpp); here Save_Game adds
// a stream "ARES" to the save's compound file, beside the game's "CONTENTS", and Load_Game reads it after
// ares::after_load() (ares_load.cpp) has read the types again. A save without the stream (older, or made
// with Ares off) loads as before: after_load's clearing and inferring stand.
// The stream: "ARES", the format version, then one chunk per module: a 4-character tag, the payload's byte
// length, the module's version, the payload. A chunk the reader does not know, or that is malformed, is
// skipped. Objects are written as their place in the game's saved vectors with a hash of their type's name
// (ares_save.h); one that is not found again on the load is dropped (logged under RA2_NATIVE_ARES_LOG).
// Copyright (c) 2008+, All Ares Contributors.
#include "always.h"
#include <windows.h>
#include <objbase.h>
#include "globals.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"
#include "_warhead.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"
#include "ares_save.h"

namespace ares {
namespace {
enum { FORMAT = 1, SAVED_NAME_MAX = 64 };
enum { K_NULL = 0, K_UNIT = 1, K_INFANTRY = 2, K_BUILDING = 3, K_AIRCRAFT = 4 };

int log_on = -1;

uint32_t name_hash(char const *name)
{
    uint32_t h = 2166136261u;
    for (char const *p = name ? name : ""; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u;
    return h;
}

char const *type_name(AbstractTypeClass const *type) { return type ? type->Name() : ""; }

template <class T> int index_in(DynamicVectorClass<T *> const &list, void const *object)
{
    for (int i = 0; i < list.Count(); ++i)
        if ((void const *)list[i] == object) return i;
    return -1;
}

template <class T> T *named_in(DynamicVectorClass<T *> const &list, char const *name)
{
    for (int i = 0; i < list.Count(); ++i)
        if (list[i] && !strcasecmp(((AbstractTypeClass const *)list[i])->Name(), name)) return list[i];
    return nullptr;
}

template <class T> T *at_in(DynamicVectorClass<T *> const &list, int index)
{
    return index >= 0 && index < list.Count() ? list[index] : nullptr;
}

void drop(SaveIn &in, char const *what, int index)
{
    ++in.dropped;
    if (save_logging()) fprintf(stderr, "ares: load: %s #%d not found again (dropped)\n", what, index);
}
}  // namespace

bool save_logging()
{
    if (log_on < 0) log_on = getenv("RA2_NATIVE_ARES_LOG") != nullptr;
    return log_on != 0;
}

// ---- writing

SaveOut::~SaveOut() { free(data); }

void SaveOut::bytes(void const *p, size_t n)
{
    if (size + n > room) {
        size_t want = room ? room * 2 : 4096;
        while (want < size + n) want *= 2;
        unsigned char *grown = (unsigned char *)realloc(data, want);
        if (!grown) return;
        data = grown;
        room = want;
    }
    memcpy(data + size, p, n);
    size += n;
}

void SaveOut::u32(uint32_t v)
{
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    bytes(b, 4);
}

void SaveOut::str(char const *s)
{
    size_t n = s ? strlen(s) : 0;
    if (n > 255) n = 255;
    u8((unsigned)n);
    bytes(s ? s : "", n);
}

void SaveOut::cell(Cell const &c) { i32(c.X); i32(c.Y); }
void SaveOut::coord(Coord const &c) { i32(c.X); i32(c.Y); i32(c.Z); }

void SaveOut::house(HouseClass const *house)
{
    int index = house ? index_in(Houses, house) : -1;
    i32(index);
    if (index >= 0) u32(name_hash(house->Class ? ((AbstractTypeClass const *)house->Class)->Name() : ""));
}

void SaveOut::type(SaveTypeKind kind, AbstractTypeClass const *type)
{
    if (!type) { u8(ST_NONE); return; }
    u8(kind);
    if (kind == ST_TECHNO) i32((int)type->Fetch_RTTI());
    str(type->Name());
}

void SaveOut::techno(TechnoClass const *techno)
{
    int kind = K_NULL, index = -1;
    if (techno) {
        if ((index = index_in(Units, techno)) >= 0) kind = K_UNIT;
        else if ((index = index_in(Infantry, techno)) >= 0) kind = K_INFANTRY;
        else if ((index = index_in(Buildings, techno)) >= 0) kind = K_BUILDING;
        else if ((index = index_in(Aircraft, techno)) >= 0) kind = K_AIRCRAFT;
    }
    u8(kind);
    if (kind == K_NULL) return;
    i32(index);
    u32(name_hash(type_name(techno->Techno_Type_Class())));
}

void SaveOut::super(SuperClass const *super)
{
    int index = super ? index_in(SuperWeapons, super) : -1;
    i32(index);
    if (index >= 0) u32(name_hash(type_name(super->Class)));
}

void SaveOut::bullet(BulletClass const *bullet)
{
    int index = bullet ? index_in(Bullets, bullet) : -1;
    i32(index);
    if (index >= 0) u32(name_hash(type_name(bullet->Class)));
}

void SaveOut::anim(AnimClass const *anim)
{
    int index = anim ? index_in(Anims, anim) : -1;
    i32(index);
    if (index >= 0) u32(name_hash(type_name(anim->Type)));
}

void SaveOut::begin(char const tag[4], int version)
{
    bytes(tag, 4);
    chunk_at = size;
    u32(0);   // the length, filled in by end()
    i32(version);
}

void SaveOut::end()
{
    if (chunk_at + 4 > size) return;
    uint32_t n = (uint32_t)(size - chunk_at - 4);
    data[chunk_at] = (unsigned char)n;
    data[chunk_at + 1] = (unsigned char)(n >> 8);
    data[chunk_at + 2] = (unsigned char)(n >> 16);
    data[chunk_at + 3] = (unsigned char)(n >> 24);
}

// ---- reading

bool SaveIn::bytes(void *p, size_t n)
{
    if (!ok || (size_t)(stop - at) < n) { ok = false; memset(p, 0, n); return false; }
    memcpy(p, at, n);
    at += n;
    return true;
}

unsigned SaveIn::u8()
{
    unsigned char b = 0;
    bytes(&b, 1);
    return b;
}

uint32_t SaveIn::u32()
{
    unsigned char b[4];
    if (!bytes(b, 4)) return 0;
    return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24);
}

double SaveIn::f64()
{
    double v = 0.0;
    bytes(&v, sizeof v);
    return v;
}

void SaveIn::str(char *out, size_t room)
{
    unsigned n = u8();
    char text[256];
    bytes(text, n);
    text[ok ? n : 0] = 0;
    snprintf(out, room, "%s", text);
}

Cell SaveIn::cell()
{
    int x = i32(), y = i32();
    return Cell(x, y);
}

Coord SaveIn::coord()
{
    int x = i32(), y = i32(), z = i32();
    return Coord(x, y, z);
}

HouseClass *SaveIn::house()
{
    int index = i32();
    if (index < 0) return nullptr;
    uint32_t hash = u32();
    HouseClass *house = at_in(Houses, index);
    if (!ok) return nullptr;
    if (!house || name_hash(house->Class ? ((AbstractTypeClass const *)house->Class)->Name() : "") != hash) {
        drop(*this, "house", index);
        return nullptr;
    }
    return house;
}

AbstractTypeClass *SaveIn::type(SaveTypeKind kind)
{
    unsigned saved = u8();
    if (saved == ST_NONE || !ok) return nullptr;
    int rtti = saved == ST_TECHNO ? i32() : 0;
    char name[SAVED_NAME_MAX];
    str(name, sizeof name);
    if (!ok) return nullptr;
    AbstractTypeClass *found = nullptr;
    if (saved == (unsigned)kind) {
        switch (kind) {
        case ST_TECHNO:
            if (rtti == RTTI_UNITTYPE) found = named_in(UnitTypes, name);
            else if (rtti == RTTI_INFANTRYTYPE) found = named_in(InfantryTypes, name);
            else if (rtti == RTTI_BUILDINGTYPE) found = named_in(BuildingTypes, name);
            else if (rtti == RTTI_AIRCRAFTTYPE) found = named_in(AircraftTypes, name);
            break;
        case ST_SUPER: found = named_in(SuperWeaponTypes, name); break;
        case ST_COUNTRY: found = (AbstractTypeClass *)named_in(HouseTypes, name); break;
        case ST_WEAPON: found = named_in(Weapons, name); break;
        case ST_WARHEAD: found = named_in(Warheads, name); break;
        case ST_ANIM: found = named_in(AnimTypes, name); break;
        default: break;
        }
    }
    if (!found) {
        ++dropped;
        if (save_logging()) fprintf(stderr, "ares: load: type %s (kind %u) not found again (dropped)\n", name, saved);
    }
    return found;
}

TechnoClass *SaveIn::techno()
{
    unsigned kind = u8();
    if (kind == K_NULL || !ok) return nullptr;
    int index = i32();
    uint32_t hash = u32();
    if (!ok) return nullptr;
    TechnoClass *techno = nullptr;
    switch (kind) {
    case K_UNIT: techno = at_in(Units, index); break;
    case K_INFANTRY: techno = at_in(Infantry, index); break;
    case K_BUILDING: techno = at_in(Buildings, index); break;
    case K_AIRCRAFT: techno = at_in(Aircraft, index); break;
    default: break;
    }
    if (!techno || name_hash(type_name(techno->Techno_Type_Class())) != hash) {
        drop(*this, kind == K_UNIT ? "unit" : kind == K_INFANTRY ? "infantry" : kind == K_BUILDING ? "building" : "aircraft", index);
        return nullptr;
    }
    return techno;
}

SuperClass *SaveIn::super()
{
    int index = i32();
    if (index < 0) return nullptr;
    uint32_t hash = u32();
    SuperClass *super = at_in(SuperWeapons, index);
    if (!ok) return nullptr;
    if (!super || name_hash(type_name(super->Class)) != hash) { drop(*this, "superweapon", index); return nullptr; }
    return super;
}

BulletClass *SaveIn::bullet()
{
    int index = i32();
    if (index < 0) return nullptr;
    uint32_t hash = u32();
    BulletClass *bullet = at_in(Bullets, index);
    if (!ok) return nullptr;
    if (!bullet || name_hash(type_name(bullet->Class)) != hash) { drop(*this, "bullet", index); return nullptr; }
    return bullet;
}

AnimClass *SaveIn::anim()
{
    int index = i32();
    if (index < 0) return nullptr;
    uint32_t hash = u32();
    AnimClass *anim = at_in(Anims, index);
    if (!ok) return nullptr;
    if (!anim || name_hash(type_name(anim->Type)) != hash) { drop(*this, "anim", index); return nullptr; }
    return anim;
}

// ---- the stream

namespace {
struct Module {
    char tag[5];
    int version;
    int (*save)(SaveOut &);
    int (*load)(SaveIn &);
};
Module const modules[] = {
    {"ATCH", 1, attach_save, attach_load},
    {"SPY ", 2, spy_save, spy_load},
    {"REVE", 1, reverse_save, reverse_load},
    {"TART", 1, technoart_save, technoart_load},
    {"CHRO", 1, chronosphere_save, chronosphere_load},
    {"HUNT", 1, hunter_save, hunter_load},
    {"SUPR", 1, super_save, super_load},
    {"SWTY", 1, swtypes_save, swtypes_load},
    {"MADE", 1, payload_save, payload_load},
    {"SWAI", 2, super_ai_save, super_ai_load},
    {"QUEU", 1, buildings_save, buildings_load},
    {"BOMB", 1, bombs_save, bombs_load},
    {"TRIG", 1, trigger_save, trigger_load},
    {"KEYS", 1, keys_save, keys_load},
    {"TUNL", 1, tunnel_save, tunnel_load},
    {"BFIX", 1, bldfix_save, bldfix_load},
    {"URBN", 1, urban_save, urban_load},
    {"TGUN", 1, technohooks_save, technohooks_load},
    {"FREE", 1, bugfix2_save, bugfix2_load},
    {"SMAL", 1, small_save, small_load},
    {"DEGR", 1, degrade_save, degrade_load},
    {"CAMO", 1, cameos_save, cameos_load},
};
int const module_count = (int)(sizeof modules / sizeof *modules);
}  // namespace

// Save_Game, after the CONTENTS stream and before the storage's Commit.
void save_state(IStorage *storage)
{
    if (!storage) return;
    SaveOut out;
    out.bytes("ARES", 4);
    out.i32(FORMAT);
    for (int i = 0; i < module_count; ++i) {
        size_t start = out.size;
        out.begin(modules[i].tag, modules[i].version);
        int entries = modules[i].save(out);
        out.end();
        if (save_logging())
            fprintf(stderr, "ares: save: %s %d entries, %u bytes\n", modules[i].tag, entries, (unsigned)(out.size - start));
    }
    IStream *stream = nullptr;
    HRESULT result = storage->CreateStream(L"ARES", STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &stream);
    if (FAILED(result) || !stream) {
        fprintf(stderr, "ares: save: the ARES stream could not be made (%08x): Ares state not saved\n", (unsigned)result);
        return;
    }
    ULONG written = 0;
    result = stream->Write(out.data, (ULONG)out.size, &written);
    stream->Release();
    if (FAILED(result) || written != out.size)
        fprintf(stderr, "ares: save: the ARES stream was not written whole (%u of %u bytes)\n", (unsigned)written, (unsigned)out.size);
    else if (save_logging())
        fprintf(stderr, "ares: save: ARES stream %u bytes\n", (unsigned)out.size);
}

// Load_Game, after after_load(): the saved state over what after_load cleared or inferred.
void load_state(IStorage *storage)
{
    if (!storage) return;
    IStream *stream = nullptr;
    if (FAILED(storage->OpenStream(L"ARES", NULL, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &stream)) || !stream) {
        if (save_logging()) fprintf(stderr, "ares: load: no ARES stream (an older save or one made without Ares)\n");
        chronosphere_unstick();
        cameos_after_load();
        return;
    }
    unsigned char *data = nullptr;
    size_t size = 0, room = 0;
    for (;;) {
        if (size + 65536 > room) {
            room = room ? room * 2 : 65536;
            unsigned char *grown = (unsigned char *)realloc(data, room);
            if (!grown) break;
            data = grown;
        }
        ULONG got = 0;
        HRESULT result = stream->Read(data + size, 65536, &got);
        if (FAILED(result) || !got) break;
        size += got;
    }
    stream->Release();
    if (size < 8 || memcmp(data, "ARES", 4)) {
        fprintf(stderr, "ares: load: the ARES stream is not one (%u bytes): Ares state not restored\n", (unsigned)size);
        free(data);
        chronosphere_unstick();
        cameos_after_load();
        return;
    }
    SaveIn head(data + 4, 4, 0);
    int format = head.i32();
    if (save_logging()) fprintf(stderr, "ares: load: ARES stream %u bytes, format %d\n", (unsigned)size, format);
    bool chrono_seen = false;
    size_t at = 8;
    while (at + 12 <= size) {
        char tag[5];
        memcpy(tag, data + at, 4);
        tag[4] = 0;
        unsigned char const *p = data + at + 4;
        uint32_t length = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
        if (length < 4 || length > size - at - 8) {
            fprintf(stderr, "ares: load: chunk %s has a bad length %u: the rest is skipped\n", tag, (unsigned)length);
            break;
        }
        unsigned char const *q = p + 4;
        int version = (int)(q[0] | (q[1] << 8) | (q[2] << 16) | ((uint32_t)q[3] << 24));
        Module const *module = nullptr;
        for (int i = 0; i < module_count; ++i)
            if (!memcmp(modules[i].tag, tag, 4)) module = &modules[i];
        if (!module) {
            if (save_logging()) fprintf(stderr, "ares: load: chunk %s unknown (skipped)\n", tag);
        } else if (version > module->version) {
            fprintf(stderr, "ares: load: chunk %s version %d is newer than %d (skipped)\n", tag, version, module->version);
        } else {
            SaveIn in(q + 4, length - 4, version);
            int restored = module->load(in);
            if (!in.ok) fprintf(stderr, "ares: load: chunk %s is malformed (read past its end; %d entries kept)\n", tag, restored);
            else if (save_logging())
                fprintf(stderr, "ares: load: %s %d restored, %d dropped\n", tag, restored, in.dropped);
            if (!memcmp(tag, "CHRO", 4)) chrono_seen = in.ok;
        }
        at += 8 + length;
    }
    free(data);
    if (!chrono_seen) chronosphere_unstick();
    cameos_after_load();
}
}  // namespace ares
