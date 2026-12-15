// SPDX-License-Identifier: BSD-4-Clause
// Ares's per-object and per-house state in a saved game (ares_save.cpp; Antares keeps it in each extension's
// Serialize, Ext/*/Body.cpp): the writer and reader the modules' X_save/X_load use. Objects are written as
// where they stand in the game's own saved vectors (Units, Infantry, Buildings, Aircraft, Houses,
// SuperWeapons, Bullets, Anims: Load_Vector makes them again in the same order) with a hash of their type's
// name, checked on the load; types are written by name and found again by name.
// Copyright (c) 2008+, All Ares Contributors.
#ifndef ARES_SAVE_H
#define ARES_SAVE_H
#include <stddef.h>
#include <stdint.h>

class AbstractTypeClass;
class AnimClass;
class BulletClass;
class BuildingClass;
class Cell;
class Coord;
class HouseClass;
class SuperClass;
class TechnoClass;
class TechnoTypeClass;

namespace ares {
// What a type reference names (put_type / get_type).
enum SaveTypeKind {
    ST_NONE = 0, ST_TECHNO = 1, ST_SUPER = 2, ST_COUNTRY = 3, ST_WEAPON = 4, ST_WARHEAD = 5, ST_ANIM = 6
};

class SaveOut {
public:
    SaveOut() : data(nullptr), size(0), room(0), chunk_at(0) {}
    ~SaveOut();
    void bytes(void const *p, size_t n);
    void u8(unsigned v) { unsigned char b = (unsigned char)v; bytes(&b, 1); }
    void i32(int v) { u32((uint32_t)v); }
    void u32(uint32_t v);
    void f64(double v) { bytes(&v, sizeof v); }
    void flag(bool v) { u8(v ? 1 : 0); }
    void str(char const *s);
    void cell(Cell const &c);
    void coord(Coord const &c);
    void house(HouseClass const *house);
    void type(SaveTypeKind kind, AbstractTypeClass const *type);
    void techno(TechnoClass const *techno);
    void super(SuperClass const *super);
    void bullet(BulletClass const *bullet);
    void anim(AnimClass const *anim);
    // A module's chunk: a 4-character tag, its byte length and the module's own version.
    void begin(char const tag[4], int version);
    void end();
    unsigned char *data;
    size_t size, room, chunk_at;
};

class SaveIn {
public:
    SaveIn(unsigned char const *bytes, size_t length, int chunk_version)
        : at(bytes), stop(bytes + length), ok(true), version(chunk_version), dropped(0) {}
    bool bytes(void *p, size_t n);
    unsigned u8();
    int i32() { return (int)u32(); }
    uint32_t u32();
    double f64();
    bool flag() { return u8() != 0; }
    void str(char *out, size_t room);
    Cell cell();
    Coord coord();
    // References: NULL when the saved one was NULL, or (counted in dropped) is not found or not the same.
    HouseClass *house();
    AbstractTypeClass *type(SaveTypeKind kind);
    TechnoClass *techno();
    SuperClass *super();
    BulletClass *bullet();
    AnimClass *anim();
    bool more() const { return ok && at < stop; }
    unsigned char const *at, *stop;
    bool ok;            // false once a read ran past the chunk's end
    int version;        // the chunk's version, as its module wrote it
    int dropped;        // references not found again
};

// The modules (each next to its own data).
int attach_save(SaveOut &out);
int attach_load(SaveIn &in);
int spy_save(SaveOut &out);
int spy_load(SaveIn &in);
int reverse_save(SaveOut &out);
int reverse_load(SaveIn &in);
int technoart_save(SaveOut &out);
int technoart_load(SaveIn &in);
int chronosphere_save(SaveOut &out);
int chronosphere_load(SaveIn &in);
void chronosphere_unstick();
void cameos_after_load();   // ares_cameolist.cpp: a sidebar tab counts no more cameos than were brought back
int hunter_save(SaveOut &out);
int hunter_load(SaveIn &in);
int super_save(SaveOut &out);
int super_load(SaveIn &in);
int swtypes_save(SaveOut &out);
int swtypes_load(SaveIn &in);
int payload_save(SaveOut &out);
int payload_load(SaveIn &in);
int super_ai_save(SaveOut &out);
int super_ai_load(SaveIn &in);
int buildings_save(SaveOut &out);
int buildings_load(SaveIn &in);
int bombs_save(SaveOut &out);
int bombs_load(SaveIn &in);
int trigger_save(SaveOut &out);
int trigger_load(SaveIn &in);
int keys_save(SaveOut &out);
int keys_load(SaveIn &in);
int tunnel_save(SaveOut &out);
int tunnel_load(SaveIn &in);
int bldfix_save(SaveOut &out);
int bldfix_load(SaveIn &in);
int urban_save(SaveOut &out);
int urban_load(SaveIn &in);
int technohooks_save(SaveOut &out);
int bugfix2_save(SaveOut &out);
int bugfix2_load(SaveIn &in);
int small_save(SaveOut &out);
int small_load(SaveIn &in);
int technohooks_load(SaveIn &in);
int cameos_save(SaveOut &out);
int cameos_load(SaveIn &in);
int degrade_save(SaveOut &out);
int degrade_load(SaveIn &in);
bool save_logging();
}

#endif
