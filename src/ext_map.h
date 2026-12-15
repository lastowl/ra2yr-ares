// SPDX-License-Identifier: BSD-4-Clause
// Ares's extension data (Antares Ext/_Container.hpp): extra fields for a game object, kept in a
// table from the object to its extension, made when first asked for and dropped with the object.
// An open-addressing hash table of its own: the YR units' VC6 dialect options (ra2_dialect) cannot
// build the C++ standard library's containers.
#ifndef ARES_EXT_MAP_H
#define ARES_EXT_MAP_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace ares {
template <class T, class E>
class ExtMap {
public:
    E *find(T const *object) const
    {
        if (!object || !slots) return nullptr;
        for (size_t i = hash(object) & (capacity - 1);; i = (i + 1) & (capacity - 1)) {
            if (slots[i].key == object) return slots[i].ext;
            if (!slots[i].key && !slots[i].gone) return nullptr;
        }
    }
    E *find_or_make(T const *object)
    {
        if (E *e = find(object)) return e;
        if ((used + 1) * 4 >= capacity * 3) grow();
        E *e = new E();
        put(object, e);
        return e;
    }
    void remove(T const *object)
    {
        if (!object || !slots) return;
        for (size_t i = hash(object) & (capacity - 1);; i = (i + 1) & (capacity - 1)) {
            if (slots[i].key == object) {
                delete slots[i].ext;
                slots[i].key = nullptr;
                slots[i].ext = nullptr;
                slots[i].gone = true;
                --count;
                return;
            }
            if (!slots[i].key && !slots[i].gone) return;
        }
    }
    size_t size() const { return count; }
    // f(object, extension) for each entry (a saved game's writer, ares_save.cpp); f must not add or remove.
    template <class F> void each(F f) const
    {
        for (size_t i = 0; i < capacity; ++i)
            if (slots[i].key) f(slots[i].key, slots[i].ext);
    }
    // Every entry dropped (their extensions deleted).
    void clear()
    {
        for (size_t i = 0; i < capacity; ++i) {
            if (slots[i].key) delete slots[i].ext;
            slots[i].key = nullptr;
            slots[i].ext = nullptr;
            slots[i].gone = false;
        }
        count = used = 0;
    }

private:
    struct Slot {
        T const *key;
        E *ext;
        bool gone;   // a removed entry: lookups go on past it
    };
    static size_t hash(T const *p)
    {
        uintptr_t v = (uintptr_t)p;
        v ^= v >> 17;
        v *= (uintptr_t)0x9E3779B97F4A7C15ull;
        return (size_t)(v ^ (v >> 29));
    }
    void put(T const *object, E *e)
    {
        for (size_t i = hash(object) & (capacity - 1);; i = (i + 1) & (capacity - 1)) {
            if (!slots[i].key) {
                if (!slots[i].gone) ++used;
                slots[i].key = object;
                slots[i].ext = e;
                slots[i].gone = false;
                ++count;
                return;
            }
        }
    }
    void grow()
    {
        Slot *old = slots;
        size_t old_capacity = capacity;
        capacity = capacity ? capacity * 2 : 64;
        while (count * 2 >= capacity) capacity *= 2;
        slots = (Slot *)calloc(capacity, sizeof(Slot));
        used = count = 0;
        for (size_t i = 0; i < old_capacity; ++i)
            if (old[i].key) put(old[i].key, old[i].ext);
        free(old);
    }
    Slot *slots = nullptr;
    size_t capacity = 0, count = 0, used = 0;   // used: filled or removed slots
};
}

#endif
