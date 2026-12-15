// SPDX-License-Identifier: BSD-4-Clause
// Ares's [<techno>] Chronoshift.Allow= in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/SWTypes/ChronoWarp.cpp, Ext/TechnoType/Body.cpp), Copyright (c) 2008+, All Ares
// Contributors. Chronoshift.Allow=no: the Chronosphere leaves the type where it is (and does not kill it).
#include "always.h"
#include "ccini.h"
#include "techtype.h"
#include "ext_map.h"
#include "ares_hooks.h"

namespace ares {
namespace {
struct ChronoExt {
    bool allow = true;
};
ExtMap<AbstractTypeClass, ChronoExt> types;
}  // namespace

void chrono_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char const *section = type.Name();
    if (!ini.Is_Present(section, "Chronoshift.Allow")) return;
    types.find_or_make(&type)->allow = ini.Get_Bool(section, "Chronoshift.Allow", true);
}

bool chronoshift_allowed(TechnoTypeClass const *type)
{
    ChronoExt *ext = type ? types.find(type) : nullptr;
    return !ext || ext->allow;
}

void chrono_type_removed(AbstractTypeClass const *type) { types.remove(type); hijack_type_removed(type); protected_driver_removed(type); }
}  // namespace ares

// VehicleThief.Allowed=no (Antares HijackerAllowed, Ext/Techno/Body.cpp GetActionHijack): a hijacker
// cannot take the type. Kept with Chronoshift.Allow: both are a type's "can this be done to it" key.
#include "techno.h"
namespace ares {
namespace {
ExtMap<AbstractTypeClass, bool> no_hijack;
}
void hijack_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    char text[8];
    if (ini.Get_String(type.Name(), "VehicleThief.Allowed", "", text, sizeof text) && text[0]) {
        if (ini.Get_Bool(type.Name(), "VehicleThief.Allowed", true)) no_hijack.remove(&type);
        else *no_hijack.find_or_make(&type) = true;
    }
}
void hijack_type_removed(AbstractTypeClass const *type) { no_hijack.remove(type); }
bool hijack_allowed(ObjectClass const *object)
{
    if (!object || !object->Is_Techno()) return true;
    return no_hijack.find(((TechnoClass const *)object)->Techno_Type_Class()) == NULL;
}
}  // namespace ares
