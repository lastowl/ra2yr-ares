// SPDX-License-Identifier: BSD-4-Clause
// Ares's techno, building and infantry hooks in the native Yuri's Revenge (ares/README.md), the "rest" batch:
// ported from Antares (vendor/antares/src/Ext/Techno/Hooks.Ammo.cpp, Hooks.Gap.cpp, Hooks.Prerequisites.cpp,
// Hooks.Abilities.cpp, Hooks.Art.cpp, Hooks.Convert.cpp, Hooks.Cursor.cpp, Hooks.Dock.cpp, Hooks.Firing.cpp,
// Hooks.Temporal.cpp, Hooks.Turrets.cpp; Ext/Infantry/Hooks.Doggie.cpp, Hooks.Saboteur.cpp;
// Ext/Building/Hooks.Infiltrate.cpp; Ext/TechnoType/Hooks.cpp, Hooks.BuildTime.cpp; Ext/Building/Body.cpp
// KickOutClones; Enum/Prerequisites.cpp ParseAlternate; Ext/TechnoType/Body.cpp AbilityFlags,
// IsGenericPrerequisite, CanBeBuiltAt; Ext/BuildingType/Body.cpp IsSabotagable), Copyright (c) 2008+,
// All Ares Contributors.
//   [WeaponType] Ammo=<n> (1): the rounds one shot takes. A techno fires only with at least that many left
//     (Ammo=-1 types always), loses that many, and an infantry or unit only starts reloading after a shot
//     that took ammo (Ammo=0 weapons are free). Buildings and infantry now reload their ammo like vehicles
//     (bug #471): BuildingClass::AI and InfantryClass::AI call Reload(), panic no longer refills it.
//   [TechnoType] VeteranAbilities= / EliteAbilities= also take Ares's EMPIMMUNE, RADIMMUNE,
//     PROTECTED_DRIVER, UNWARPABLE, POISONIMMUNE, PSIONICSIMMUNE, PSIONICWEAPONIMMUNE (elite keeps the veteran
//     ones). RADIMMUNE: no radiation damage (on the ground and from Radiation warheads); POISONIMMUNE: Poison
//     warheads; PSIONICWEAPONIMMUNE: PsychicDamage warheads; PSIONICSIMMUNE: no berserk (Psychedelic).
//     ImmuneToBerserk=yes/no overrides both ImmuneToPsionics and the ability for berserk.
//     techno_has_ability() is there for EMPIMMUNE / PROTECTED_DRIVER / UNWARPABLE (not wired here).
//   [TechnoType] GapRadiusInCells= / SuperGapRadiusInCells= as ints (the game keeps a char); a gap generator
//     building toggled with Deploy supercharges only while powered (Antares BuildingClass_Mi_Unload_LargeGap).
//   [General] Prerequisite<Group>Alternate=<types> for every [GenericPrerequisites] group and the six
//     built-in ones: owning one of those counts as owning the group (custom groups, through ares_prereq.cpp),
//     and such a type's arrival, loss, capture or discovery makes its house recheck its tech tree.
//   [InfantryType] Saboteur=yes: enters an enemy building that can be sabotaged (CanC4=yes, not a
//     civilian occupiable building) and plants a C4 timer (C4Delay) there instead of capturing it;
//     [BuildingType] ImmuneToSaboteurs=yes/no overrides that.
//   [InfantryType] Doggie=yes: a dog panics harder when red, lies down on Tiberium when panicking (or runs
//     to some), sits facing east on Tiberium when idle, and stands up to run instead of crawling.
//   Unit SHP drawing: the shadow is drawn for every visible unit (not only turreted ones), at the
//     locomotor's shadow point (Antares UnitClass_DrawSHP_DrawShadowEarlier); Facings= of any power of two
//     >= 8 picks the body and turret frames (FacingsA/B), and a weapon's Anim= list of any power of two >= 8
//     picks the muzzle anim by facing (TechnoClass_Fire_Facings).
//   [BuildingType art] DockUnloadFacing=<0..31> (8): the facing a harvester turns to before unloading.
//   [AudioVisual] DiskLaserAnimEnabled=yes: the disk laser's hit plays the warhead's damage anim; its
//     flash is always shown.
//   [UnitType] NoSpawnAlt=yes: the <image>WO voxel lives on its own (so turreted units can have one too).
//   [TechnoType] BuiltAt=<buildings>, [BuildingType] Factory.ExplicitOnly=yes: which factories the alternate
//     exit of a busy war factory may use; ClonedAt=<buildings> / ClonedAs=<type>: where and as what a
//     Cloneable infantry or vehicle is cloned (cloning vats keep working without ClonedAt).
//   Smaller fixes: a self-deploying bunker unit takes the bunker's Cursor.Deploy; an aircraft only gets the
//     enter cursor on its own Dock= buildings; infantry that undeploy wait a frame; a DeployToLand unit in
//     the air deploys (and lands); the types' uninitialised fields are zeroed; the temporal weapon's
//     factories update their queues; standard spy effects repaint the sidebar.
#include "always.h"
#include "ccini.h"
#include "ccfile.h"
#include "globals.h"
#include "_rules.h"
#include "rules.h"
#include "_convert.h"
#include "_surface.h"
#include "abstract.h"
#include "object.h"
#include "objtype.h"
#include "techno.h"
#include "techtype.h"
#include "foot.h"
#include "unit.h"
#include "unittype.h"
#include "infantry.h"
#include "infatype.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "map.h"
#include "combat.h"
#include "draw.h"
#include "tag.h"
#include "weapon.h"
#include "warhead.h"
#include "voxlib.h"
#include "motlib.h"
#include "sidebar.h"
#include "shapeset.h"
#include "ext_map.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { ABILITY_COUNT = 7, LIST_MAX = 32, NAME_LEN = 32 };
static char const *const ability_names[ABILITY_COUNT] = {
    "EMPIMMUNE", "RADIMMUNE", "PROTECTED_DRIVER", "UNWARPABLE", "POISONIMMUNE", "PSIONICSIMMUNE", "PSIONICWEAPONIMMUNE"};

struct NameList {
    char names[LIST_MAX][NAME_LEN];
    int count = 0;
};

struct TypeExt {
    bool veteran[ABILITY_COUNT] = {};
    bool elite[ABILITY_COUNT] = {};
    signed char berserk_immune = -1;     // ImmuneToBerserk (-1 unset)
    bool saboteur = false;
    signed char immune_saboteurs = -1;   // ImmuneToSaboteurs (-1 unset)
    bool gap_set = false, super_gap_set = false;
    int gap = 0, super_gap = 0;
    bool explicit_only = false;          // Factory.ExplicitOnly
    int dock_facing = 8;                 // DockUnloadFacing (art)
    NameList built_at, cloned_at;
    char cloned_as[NAME_LEN] = "";
};
ExtMap<TechnoTypeClass, TypeExt> types;

struct WeaponExt { int ammo = 1; };
ExtMap<WeaponTypeClass, WeaponExt> weapons;

ExtMap<ObjectTypeClass, VoxelDataStruct> no_spawn_alt;

// [General] Prerequisite<Group>Alternate (Antares GenericPrerequisite::Alternates).
enum { GROUPS_MAX = 128 };
struct Alternates {
    char group[NAME_LEN];
    NameList names;
    TechnoTypeClass const *types[LIST_MAX];
    bool resolved;
};
Alternates *alternates = NULL;
int alternate_count = 0;

struct Rules {
    bool disk_laser_anim = false;
} rules;

bool drawn_shadow = false;   // Antares TechnoExt::DrawnShadowManually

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

bool text(CCINIClass &ini, char const *section, char const *key, char *out, int size)
{
    return ini.Get_String(section, key, "", out, size) && out[0];
}

bool blank(char const *name) { return !stricmp(name, "none") || !stricmp(name, "<none>"); }

void trim(char *&token)
{
    while (*token == ' ' || *token == '\t') ++token;
    size_t n = strlen(token);
    while (n > 0 && (token[n - 1] == ' ' || token[n - 1] == '\t')) token[--n] = 0;
}

// A comma list of names (not strtok: this can run inside the game's own strtok loops).
void read_list(char *buffer, NameList &list)
{
    list.count = 0;
    for (char *token = buffer, *next; token && list.count < LIST_MAX; token = next) {
        next = strchr(token, ',');
        if (next) *next++ = 0;
        trim(token);
        if (*token && !blank(token)) {
            strncpy(list.names[list.count], token, NAME_LEN - 1);
            list.names[list.count][NAME_LEN - 1] = 0;
            ++list.count;
        }
    }
}

// Antares AbilityFlags::Read: unknown names (the game's own STRONGER, FIREPOWER, ...) are skipped silently.
void read_abilities(CCINIClass &ini, char const *section, char const *key, bool *flags)
{
    char buffer[256];
    if (!text(ini, section, key, buffer, sizeof buffer)) return;
    for (int i = 0; i < ABILITY_COUNT; ++i) flags[i] = false;
    for (char *token = buffer, *next; token; token = next) {
        next = strchr(token, ',');
        if (next) *next++ = 0;
        trim(token);
        for (int i = 0; i < ABILITY_COUNT; ++i)
            if (!stricmp(token, ability_names[i])) { flags[i] = true; break; }
    }
}

template<class T> TechnoTypeClass *find_in(DynamicVectorClass<T *> &list, char const *name)
{
    for (int i = 0; i < list.Count(); ++i)
        if (list[i] && !stricmp(list[i]->Name(), name)) return list[i];
    return NULL;
}

TechnoTypeClass *find_techno_type(char const *name)
{
    if (TechnoTypeClass *t = find_in(BuildingTypes, name)) return t;
    if (TechnoTypeClass *t = find_in(UnitTypes, name)) return t;
    if (TechnoTypeClass *t = find_in(InfantryTypes, name)) return t;
    return find_in(AircraftTypes, name);
}

bool list_has_building(NameList const &list, BuildingTypeClass const *type)
{
    if (!type) return false;
    for (int i = 0; i < list.count; ++i)
        if (!stricmp(list.names[i], type->Name())) return true;
    return false;
}

TypeExt const *ext(TechnoTypeClass const *type) { return type ? types.find(type) : NULL; }

bool ability(TechnoTypeClass const *type, VeterancyClass const &veterancy, int which)
{
    TypeExt const *e = ext(type);
    if (!e || which < 0 || which >= ABILITY_COUNT) return false;
    if (veterancy.Is_Elite()) return e->veteran[which] || e->elite[which];
    return veterancy.Is_Veteran() && e->veteran[which];
}

int gap_of(TechnoTypeClass const *type)
{
    TypeExt const *e = ext(type);
    return e && e->gap_set ? e->gap : (type ? type->GapRadiusInCells : 0);
}

int super_gap_of(TechnoTypeClass const *type)
{
    TypeExt const *e = ext(type);
    return e && e->super_gap_set ? e->super_gap : (type ? type->SuperGapRadiusInCells : 0);
}

// Antares TranslateFixedPoint (Utilities/DirMath.h), converting down only.
unsigned int translate_down(unsigned int bits_to, unsigned int value, unsigned int offset)
{
    unsigned int const mask_in = (1u << 16) - 1, mask_out = (1u << bits_to) - 1;
    if (bits_to >= 16) return value & mask_out;
    return (((((value & mask_in) >> (16 - bits_to - 1)) + 1) >> 1) + offset) & mask_out;
}

// Antares Conversions::Int2Highest: floor(log2(v)), 0 for 0.
unsigned int highest_bit(unsigned int v)
{
    unsigned int r = 0;
    while (v >>= 1) ++r;
    return r;
}

void resolve_alternates(Alternates &a)
{
    if (a.resolved) return;
    a.resolved = true;
    for (int i = 0; i < a.names.count; ++i) {
        a.types[i] = find_techno_type(a.names.names[i]);
        if (!a.types[i]) fprintf(stderr, "ares: [General] Prerequisite%sAlternate: no type %s\n", a.group, a.names.names[i]);
    }
}

int count_owned(HouseClass const *house, TechnoTypeClass const *type)
{
    HouseClass *h = (HouseClass *)house;
    switch (type->Fetch_RTTI()) {
    case RTTI_BUILDINGTYPE: return h->BQuantity.Value(((BuildingTypeClass const *)type)->HeapID);
    case RTTI_UNITTYPE: return h->UQuantity.Value(((UnitTypeClass const *)type)->HeapID);
    case RTTI_INFANTRYTYPE: return h->IQuantity.Value(((InfantryTypeClass const *)type)->HeapID);
    case RTTI_AIRCRAFTTYPE: return h->AQuantity.Value(((AircraftTypeClass const *)type)->HeapID);
    default: return 0;
    }
}

bool load_voxel(VoxelDataStruct &voxel, char const *name)
{
    char file[64];
    snprintf(file, sizeof file, "%s.VXL", name);
    CCFileClass vxl(file);
    if (!vxl.Is_Available()) return false;
    voxel.VoxLib = new VoxelLibrary(vxl);
    bool ok = voxel.VoxLib && !voxel.VoxLib->Load_Failed();
    snprintf(file, sizeof file, "%s.HVA", name);
    CCFileClass hva(file);
    voxel.MotLib = new MotionLibrary(hva);
    if (!voxel.MotLib || voxel.MotLib->Load_Failed()) ok = false;
    else if (ok) voxel.MotLib->Scale(voxel.VoxLib->Get_Layer_Info(0, 0).Scale);
    return ok;
}

void free_voxel(VoxelDataStruct &voxel)
{
    delete voxel.VoxLib;
    voxel.VoxLib = NULL;
    delete voxel.MotLib;
    voxel.MotLib = NULL;
}

// The cloning of one product at one source building (Antares KickOutClones' lambda).
void kick_out_clone(BuildingClass *source, TechnoTypeClass const *type, HouseClass *owner)
{
    TechnoClass *clone = (TechnoClass *)type->Create_One_Of(owner);
    if (!clone) return;
    if (source->Exit_Object(clone, CELL_NONE) != 2) {
        delete clone;
        return;
    }
    static int told = 0;
    say(told, 6, "cloning: %s cloned %s", source->Class->Name(), type->Name());
}
}  // namespace

// ---- INI ----

// TechnoTypeClass::Read_INI's end (Antares TechnoTypeExt / BuildingTypeExt LoadFromINIFile).
void rtechno_read_type(TechnoTypeClass const &type, CCINIClass &ini)
{
    static char const *const keys[] = {"VeteranAbilities", "EliteAbilities", "ImmuneToBerserk", "Saboteur",
        "ImmuneToSaboteurs", "GapRadiusInCells", "SuperGapRadiusInCells", "BuiltAt", "Factory.ExplicitOnly",
        "ClonedAt", "ClonedAs"};
    char const *s = type.Name();
    char buffer[1024];
    bool any = types.find(&type) != NULL;
    for (char const *key : keys)
        if (!any && text(ini, s, key, buffer, sizeof buffer)) any = true;
    char const *art = type.Fetch_RTTI() == RTTI_BUILDINGTYPE ? type.Graphic_Name() : NULL;
    if (!any && art && art[0] && text(ArtINI, art, "DockUnloadFacing", buffer, sizeof buffer)) any = true;
    if (!any) return;
    TypeExt &e = *types.find_or_make(&type);
    read_abilities(ini, s, "VeteranAbilities", e.veteran);
    read_abilities(ini, s, "EliteAbilities", e.elite);
    if (text(ini, s, "ImmuneToBerserk", buffer, sizeof buffer)) e.berserk_immune = ini.Get_Bool(s, "ImmuneToBerserk", false) ? 1 : 0;
    if (text(ini, s, "Saboteur", buffer, sizeof buffer)) e.saboteur = ini.Get_Bool(s, "Saboteur", e.saboteur);
    if (text(ini, s, "ImmuneToSaboteurs", buffer, sizeof buffer)) e.immune_saboteurs = ini.Get_Bool(s, "ImmuneToSaboteurs", false) ? 1 : 0;
    if (text(ini, s, "GapRadiusInCells", buffer, sizeof buffer)) { e.gap_set = true; e.gap = ini.Get_Int(s, "GapRadiusInCells", e.gap); }
    if (text(ini, s, "SuperGapRadiusInCells", buffer, sizeof buffer)) { e.super_gap_set = true; e.super_gap = ini.Get_Int(s, "SuperGapRadiusInCells", e.super_gap); }
    if (text(ini, s, "Factory.ExplicitOnly", buffer, sizeof buffer)) e.explicit_only = ini.Get_Bool(s, "Factory.ExplicitOnly", e.explicit_only);
    if (text(ini, s, "BuiltAt", buffer, sizeof buffer)) read_list(buffer, e.built_at);
    if (text(ini, s, "ClonedAt", buffer, sizeof buffer)) read_list(buffer, e.cloned_at);
    if (text(ini, s, "ClonedAs", buffer, sizeof buffer)) {
        char *name = buffer;
        trim(name);
        if (blank(name)) e.cloned_as[0] = 0;
        else { strncpy(e.cloned_as, name, NAME_LEN - 1); e.cloned_as[NAME_LEN - 1] = 0; }
    }
    if (art && art[0] && text(ArtINI, art, "DockUnloadFacing", buffer, sizeof buffer)) {
        int facing = atoi(buffer);
        if (facing >= 0 && facing < 32) e.dock_facing = facing;
        else fprintf(stderr, "ares: [%s] DockUnloadFacing=%s: expected a facing below 32\n", art, buffer);
    }
}

// The type is going (by pointer only: this may run from a destructor).
void rtechno_type_removed(AbstractTypeClass const *type)
{
    types.remove((TechnoTypeClass const *)type);
    if (VoxelDataStruct *v = no_spawn_alt.find((ObjectTypeClass const *)type)) free_voxel(*v);
    no_spawn_alt.remove((ObjectTypeClass const *)type);
}

// WeaponTypeClass::Read_INI's end: Ammo= (Antares WeaponTypeExt).
void rtechno_read_weapon(WeaponTypeClass &weapon, CCINIClass &ini)
{
    char buffer[32];
    if (!text(ini, weapon.Name(), "Ammo", buffer, sizeof buffer)) return;
    WeaponExt &w = *weapons.find_or_make(&weapon);
    w.ammo = ini.Get_Int(weapon.Name(), "Ammo", w.ammo);
}

void rtechno_weapon_removed(WeaponTypeClass const *weapon) { weapons.remove(weapon); }

// RulesClass's read: [AudioVisual] DiskLaserAnimEnabled, [General] Prerequisite<Group>Alternate.
void rtechno_read_rules(CCINIClass &ini)
{
    rules.disk_laser_anim = ini.Get_Bool("AudioVisual", "DiskLaserAnimEnabled", rules.disk_laser_anim);
    static char const *const builtin[] = {"POWER", "FACTORY", "BARRACKS", "RADAR", "TECH", "PROC"};
    char names[GROUPS_MAX][NAME_LEN];
    int count = 0;
    for (char const *name : builtin) { strcpy(names[count++], name); }
    int entries = ini.Entry_Count("GenericPrerequisites");
    for (int i = 0; i < entries && count < GROUPS_MAX; ++i) {
        char const *entry = ini.Get_Entry("GenericPrerequisites", i);
        if (!entry || !entry[0]) continue;
        bool seen = false;
        for (int j = 0; j < count; ++j) if (!stricmp(names[j], entry)) seen = true;
        if (seen) continue;
        strncpy(names[count], entry, NAME_LEN - 1);
        names[count++][NAME_LEN - 1] = 0;
    }
    if (!alternates) alternates = (Alternates *)calloc(GROUPS_MAX, sizeof(Alternates));
    if (!alternates) return;
    for (int i = 0; i < count; ++i) {
        // Antares: the name lower-cased with its first letter upper-cased ("Prerequisite" "Sovweap" "Alternate")
        char key[96], word[NAME_LEN];
        strncpy(word, names[i], NAME_LEN - 1);
        word[NAME_LEN - 1] = 0;
        for (char *c = word; *c; ++c) *c = (char)(c == word ? toupper((unsigned char)*c) : tolower((unsigned char)*c));
        snprintf(key, sizeof key, "Prerequisite%sAlternate", word);
        char buffer[1024];
        if (!text(ini, "General", key, buffer, sizeof buffer)) continue;
        Alternates *a = NULL;
        for (int j = 0; j < alternate_count; ++j)
            if (!stricmp(alternates[j].group, names[i])) a = &alternates[j];
        if (!a) {
            if (alternate_count >= GROUPS_MAX) break;
            a = &alternates[alternate_count++];
            memset(a, 0, sizeof *a);
            strncpy(a->group, names[i], NAME_LEN - 1);
        }
        read_list(buffer, a->names);
        a->resolved = false;
        if (logging()) fprintf(stderr, "ares: [General] %s: %d types\n", key, a->names.count);
    }
}

// ---- Ares's abilities (Antares TechnoTypeExt::ExtData::HasAbility) ----

bool techno_has_ability(TechnoClass const *techno, int which)
{
    return techno && ability(techno->Techno_Type_Class(), techno->Veterancy, which);
}

// FootClass::AI's radiation (Antares FootClass_Update_RadImmune 0x4DA584).
bool rtechno_rad_immune(TechnoClass const *techno)
{
    bool immune = techno_has_ability(techno, 1);
    static int told = 0;
    if (immune) say(told, 3, "RADIMMUNE: %s takes no radiation", techno->Techno_Type_Class()->Name());
    return immune;
}

// Berserk (Psychedelic) immunity (Antares 0x6FC417, 0x701BFE): ImmuneToBerserk, else ImmuneToPsionics or
// PSIONICSIMMUNE.
bool rtechno_berserk_immune(TechnoClass const *techno)
{
    if (!techno) return false;
    TechnoTypeClass const *type = techno->Techno_Type_Class();
    TypeExt const *e = ext(type);
    if (e && e->berserk_immune >= 0) return e->berserk_immune != 0;
    return type->ImmuneToPsionics || techno_has_ability(techno, 5);
}

// TechnoClass::Take_Damage's immunities from abilities (Antares TechnoClass_ReceiveDamage_Abilities 0x701BFE):
// true if the warhead does nothing (the type flags are the game's own test).
bool rtechno_damage_immune(TechnoClass const *techno, WarheadTypeClass const *warhead)
{
    if (!techno || !warhead) return false;
    int which = -1;
    if (warhead->Radiation && techno_has_ability(techno, 1)) which = 1;
    else if (warhead->PsychicDamage && techno_has_ability(techno, 6)) which = 6;
    else if (warhead->Poison && techno_has_ability(techno, 4)) which = 4;
    if (which < 0) return false;
    static int told = 0;
    say(told, 4, "%s: %s is immune to %s", ability_names[which], techno->Techno_Type_Class()->Name(), warhead->Name());
    return true;
}

// ---- Weapon Ammo= (Antares Hooks.Ammo.cpp) ----

int rtechno_weapon_ammo(WeaponTypeClass const *weapon)
{
    WeaponExt const *w = weapon ? weapons.find(weapon) : NULL;
    return w ? w->ammo : 1;
}

// InfantryClass::Fire_At, a bullet out (Antares InfantryClass_Fire_Ammo 0x51DF8C).
void rtechno_infantry_fired(InfantryClass *infantry, int which)
{
    WeaponDataStruct const *data = infantry->Get_Class_Weapon_Data(which);
    WeaponTypeClass const *weapon = data ? data->Weapon : NULL;
    if (rtechno_weapon_ammo(weapon) <= 0) return;
    int ammo = infantry->Class->MaxAmmo;
    if (ammo > 0 && infantry->Ammo < ammo) infantry->StartReloading();
}

// TechnoClass::Fire_At, in place of Reduce_Ammunition (Antares TechnoClass_Fire_Ammo 0x6FF656).
void rtechno_fire_ammo(TechnoClass *techno, WeaponTypeClass const *weapon)
{
    int count = rtechno_weapon_ammo(weapon);
    for (int i = count; i > 0; --i) techno->Reduce_Ammunition();
    if (count != 1) {
        static int told = 0;
        say(told, 6, "Ammo: %s fired %s for %d rounds, %d left", techno->Techno_Type_Class()->Name(), weapon ? weapon->Name() : "?", count, techno->Ammo);
    }
    if (count > 0 && techno->Fetch_RTTI() == RTTI_BUILDING) {
        BuildingClass *b = (BuildingClass *)techno;
        int ammo = b->Class->MaxAmmo;
        if (ammo > 0 && b->Ammo < ammo) b->StartReloading();
    }
}

// TechnoClass::Can_Fire (Antares TechnoClass_CanFire_Ammo 0x6FCA0D): true if the techno lacks the rounds.
bool rtechno_out_of_ammo(TechnoClass const *techno, WeaponTypeClass const *weapon)
{
    return techno->Ammo >= 0 && techno->Ammo < rtechno_weapon_ammo(weapon);
}

// ---- unit SHP drawing (Antares Hooks.Art.cpp) ----

// UnitClass::Unit_Draw_Shape, before the turret branch (Antares UnitClass_DrawSHP_DrawShadowEarlier
// 0x73C725): the body's shadow, for every unit that shows one. Returns whether the unit is clearly visible
// to the player (else it is drawn as the plain shape, without its turret).
bool rtechno_unit_shadow(UnitClass *unit, ShapeSet const *shapes, int frame, Point2D const &point, Rect const &clip)
{
    bool visible = unit->IsClearlyVisibleTo(PlayerPtr);
    VisualType visual = unit->Visual_Character(false, NULL);
    if (visual != VISUAL_NORMAL && visual != VISUAL_INDISTINCT) return visible;
    UnitTypeClass const *type = unit->Class;
    if (unit->Cloak != UNCLOAKED || type->Underwater || type->SmallVisceroid || type->LargeVisceroid) return visible;
    if (!shapes) return visible;   // bug #960
    Point2D at = point;
    if (unit->IsInTransport) at.Y -= 14;
    Point2DStruct shift = unit->Locomotion->Shadow_Point();
    at.X += shift.X;
    at.Y += shift.Y;
    Draw_Shape(*LogicalSurface, *NormalDrawer, shapes, frame + shapes->Get_Count() / 2, at, clip,
        ShapeFlags_Type(SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD), NULL, unit->Get_Z_Adjust() - 2);
    drawn_shadow = true;
    return visible;
}

// TechnoClass::Techno_Draw_Object, a unit (Antares TechnoClass_Draw_A_SHP_File_SkipUnitShadow 0x705FF3):
// true once after the shadow was drawn above, so it is not drawn twice.
bool rtechno_shadow_drawn()
{
    if (!drawn_shadow) return false;
    drawn_shadow = false;
    return true;
}

// UnitClass::Unit_Draw_Shape's facing frame (Antares UnitClass_DrawSHP_FacingsA 0x73C613).
int rtechno_unit_facing_frame(UnitClass const *unit)
{
    unsigned int highest = highest_bit((unsigned int)unit->Class->Facings);
    if (highest < 3 || unit->IsDisguised()) return 0;
    unsigned int offset = 1u << (highest - 3);
    return (int)translate_down(highest, (unsigned short)unit->PrimaryFacing.Current().Raw, offset);
}

// TechnoClass::Fire_At's muzzle anim (Antares TechnoClass_Fire_Facings 0x6FF2D1): Anim= of 2^n >= 8
// entries by the firing facing, else the first.
AnimTypeClass const *rtechno_fire_anim(TechnoClass const *techno, WeaponTypeClass const *weapon)
{
    int count = weapon->Anim.Count();
    if (count <= 0) return NULL;
    unsigned int highest = highest_bit((unsigned int)count);
    int index = 0;
    if (highest >= 3) {
        unsigned int offset = 1u << (highest - 3);
        index = (int)translate_down(highest, (unsigned short)techno->Fire_Direction().Raw, offset);
    }
    return index < count ? weapon->Anim[index] : NULL;
}

// ---- DockUnloadFacing (Antares Hooks.Dock.cpp GetDockUnloadFacing) ----

int rtechno_dock_unload_facing(UnitClass const *unit)
{
    if (unit->HasAnyLink()) {
        TechnoClass *link = unit->FUN_0065AD40(0);
        if (link && link->Fetch_RTTI() == RTTI_BUILDING) {
            TypeExt const *e = ext(((BuildingClass *)link)->Class);
            return (e ? e->dock_facing : 8) * 2048;
        }
    }
    return 0x4000;
}

// UnitClass::Receive_Message / Do_MISSION_UNLOAD: turn to the dock's unload facing.
void rtechno_dock_turn(UnitClass *unit)
{
    DirStruct want;
    want.Raw = rtechno_dock_unload_facing(unit) & 0xFFFF;
    unit->Locomotion->Do_Turn(want);
    static int told = 0;
    if (want.Raw != 0x4000) say(told, 3, "DockUnloadFacing: %s turns to %d", unit->Class->Name(), want.Raw / 2048);
}

// UnitClass::Do_MISSION_UNLOAD (Antares UnitClass_Mi_Unload_DockUnload_Facing 0x73DF66): facing the dock (or
// turning already), the unit goes on unloading.
bool rtechno_dock_unload_ready(UnitClass const *unit)
{
    return (unsigned short)unit->PrimaryFacing.Current().Raw == (unsigned short)rtechno_dock_unload_facing(unit) || unit->IsRotating;
}

// ---- gap generators (Antares Hooks.Gap.cpp) ----

int rtechno_gap_radius(TechnoTypeClass const *type) { return gap_of(type); }

int rtechno_super_gap_radius(TechnoTypeClass const *type) { return super_gap_of(type); }

// BuildingClass::Do_MISSION_UNLOAD, a gap generator (Antares BuildingClass_Mi_Unload_LargeGap 0x44E2B0).
void rtechno_gap_toggle(BuildingClass *b)
{
    int super_gap = super_gap_of(b->Class);
    if (!super_gap) return;
    bool charged = !b->GapSuperCharged && b->IsPowerOnline();
    if (b->GapSuperCharged == charged) return;
    b->DestroyGap();
    b->HasExtraPowerDrain = charged;
    b->GapSuperCharged = charged;
    b->GapRadius = charged ? super_gap : gap_of(b->Class);
    b->House->RecalcPower = true;
    b->CreateGap();
    static int told = 0;
    say(told, 4, "SuperGapRadiusInCells: %s %s (radius %d)", b->Class->Name(), charged ? "supercharged" : "back to normal", b->GapRadius);
}

// ---- generic prerequisite alternates (Antares Hooks.Prerequisites.cpp) ----

// TechnoTypeExt::IsGenericPrerequisite: the type is in a Prerequisite<Group>Alternate= list. Compares
// pointers only (the destructors call it with their Class).
bool rtechno_prereq_alternate(TechnoTypeClass const *type)
{
    if (!type || !alternates) return false;
    for (int i = 0; i < alternate_count; ++i) {
        Alternates &a = alternates[i];
        resolve_alternates(a);
        for (int j = 0; j < a.names.count; ++j)
            if (a.types[j] == type) return true;
    }
    return false;
}

// FootClass::Unlimbo, TechnoClass::Revealed and Captured: an alternate arrived, was discovered or changed
// hands (Antares 0x4D7221, 0x6F4A1D/0x6F4A37, 0x7015EB; buildings are left to the game).
void rtechno_prereq_changed(TechnoClass *techno, HouseClass *new_owner)
{
    if (!techno || techno->Fetch_RTTI() == RTTI_BUILDING) return;
    if (!rtechno_prereq_alternate(techno->Techno_Type_Class())) return;
    if (techno->House) techno->House->IsRecalcNeeded = true;
    if (new_owner) new_owner->IsRecalcNeeded = true;
    static int told = 0;
    say(told, 4, "Prerequisite alternate %s changed: tech tree rechecked", techno->Techno_Type_Class()->Name());
}

// Prereqs::HouseOwnsGeneric's Alternates half, for ares_prereq.cpp's custom groups.
bool rtechno_alternate_owned(HouseClass const *house, char const *group)
{
    if (!house || !group || !alternates) return false;
    for (int i = 0; i < alternate_count; ++i) {
        Alternates &a = alternates[i];
        if (stricmp(a.group, group)) continue;
        resolve_alternates(a);
        for (int j = 0; j < a.names.count; ++j)
            if (a.types[j] && count_owned(house, a.types[j]) > 0) return true;
    }
    return false;
}

// ---- Doggie (Antares Hooks.Doggie.cpp) ----

// InfantryClass::Do_MISSION_GUARD, nothing deployed to do (0x51F628): a dog on Tiberium sits facing east.
void rtechno_doggie_guard(InfantryClass *dog)
{
    if (!dog->Class->IsDoggie || dog->IsProne || dog->TarCom || dog->NavCom) return;
    if (dog->PrimaryFacing.Is_Rotating()) return;
    CellClass *cell = dog->Get_Cell_Ptr();
    if (!cell || cell->Land_Type() != LAND_TIBERIUM) return;
    if (dog->PrimaryFacing.Current().As_Dir8() == FACING_E) {
        dog->Do_Action((DoType)5, false, false);   // Down
    } else {
        DirType east(FACING_E);
        dog->Locomotion->Do_Turn((DirStruct &)east);
    }
}

// InfantryClass::Fear_AI for a dog (0x5200C1): panicking badly it lies down on Tiberium or runs there.
void rtechno_doggie_panic(InfantryClass *dog)
{
    if ((int)dog->Fear >= 300 && !dog->NavCom && !dog->Locomotion->Is_Moving()) {
        CellClass *cell = dog->Get_Cell_Ptr();
        if (cell && cell->Land_Type() == LAND_TIBERIUM) {
            dog->Do_Action((DoType)5, false, false);   // Down
        } else {
            dog->Goto_Tiberium(16, false);
            if (dog->NavCom) {
                dog->Assign_Target(NULL);
                dog->QueueMission(MISSION_MOVE, false);
                dog->Commence();
                static int told = 0;
                say(told, 3, "Doggie: %s runs to Tiberium", dog->Class->Name());
            }
        }
    }
    if (!dog->Class->IsFearless) dog->Fear = (FearType)((int)dog->Fear - 1);
}

// ---- Saboteur (Antares Hooks.Saboteur.cpp) ----

// BuildingTypeExt::IsSabotagable.
bool rtechno_sabotagable(BuildingTypeClass const *type)
{
    TypeExt const *e = ext(type);
    bool civ_occupiable = type->CanBeOccupied && type->Level == -1;
    bool sabotagable = type->CanC4 && !civ_occupiable;
    if (e && e->immune_saboteurs >= 0) sabotagable = !e->immune_saboteurs;
    return sabotagable;
}

// GetInfiltrateAction: 0 none, 1 spy, 2 sabotage, 3 capture, 4 bomb.
int rtechno_infiltrate_action(InfantryClass const *infantry, BuildingClass const *building)
{
    if (!infantry || !building) return 0;
    InfantryTypeClass const *itype = infantry->Class;
    BuildingTypeClass const *btype = building->Class;
    if ((itype->IsBomber || infantry->Has_Ability(ABILITY_C4)) && btype->CanC4) return 4;
    bool agent = itype->IsAgent;
    if (agent && btype->Spyable) {
        HouseClass const *owner = building->House;
        if (!owner || !infantry->House->Is_Ally(owner)) return 1;
    }
    TypeExt const *e = ext(itype);
    bool saboteur = e && e->saboteur;
    if (saboteur && rtechno_sabotagable(btype)) return 2;
    if (agent || saboteur || !btype->IsCaptureable) return 0;
    return 3;
}

// TechnoClass::What_Action, an Infiltrate=yes infantry over an object (Antares 0x7004AD).
bool rtechno_can_infiltrate(TechnoClass const *techno, ObjectClass const *object)
{
    if (!object || object->Fetch_RTTI() != RTTI_BUILDING || techno->Fetch_RTTI() != RTTI_INFANTRY) return false;
    return rtechno_infiltrate_action((InfantryClass const *)techno, (BuildingClass const *)object) != 0;
}

// InfantryClass::Assign_Target (Antares InfantryClass_SetTarget_Saboteur 0x51B2CB): whether to walk in.
bool rtechno_saboteur_target_ok(InfantryClass const *infantry, BuildingClass const *building)
{
    InfantryTypeClass const *itype = infantry->Class;
    BuildingTypeClass const *btype = building->Class;
    TypeExt const *e = ext(itype);
    if (itype->IsAgent) return btype->Spyable;
    if (e && e->saboteur) return rtechno_sabotagable(btype);
    return btype->IsCaptureable;
}

// InfantryClass::Per_Cell_Process, a saboteur at the building (Antares InfantryClass_UpdatePosition_Saboteur
// 0x519FF8). True: the C4 is planted, the saboteur goes; false: it scatters (the caller's path).
bool rtechno_sabotage(InfantryClass *infantry, BuildingClass *building)
{
    if (building->IsIronCurtained() || building->IsBeingWarpedOut() || building->Get_Mission() == MISSION_DECONSTRUCTION) {
        infantry->AbortMotion();
        infantry->Do_Uncloak(false);
    } else if (!building->IsGoingToBlow) {
        building->IsGoingToBlow = true;
        building->WhomToRepay = infantry;
        int duration = (int)(Rule->C4Delay * 900);
        building->Clicked_As_Target(duration / 2);
        building->CountDown = duration;
        if (building->Tag) building->Tag->Spring(TEVENT_PLAYER_ENTERED, infantry);
        static int told = 0;
        say(told, 4, "Saboteur: %s planted C4 on %s (%d frames)", infantry->Class->Name(), building->Class->Name(), duration);
        return true;
    }
    infantry->ReloadTimer = infantry->Rearm_Delay(1);
    return false;
}

// ---- DiskLaserAnimEnabled (Antares DiskLaserClass_Update_Anim 0x4A76ED) ----

void rtechno_disk_laser_hit(int damage, WarheadTypeClass const *warhead, Coord const &coord)
{
    if (rules.disk_laser_anim) {
        AnimTypeClass const *type = Combat_Anim(damage, warhead, LAND_CLEAR, coord);
        if (type) new AnimClass(type, coord);
        // Test log (RA2_NATIVE_ARES_LOG): tests/keymod/cases/disk_laser_anim.ini.
        static int told = 0;
        say(told, 3, "disk laser hit %d %s: anim %s", damage, warhead ? warhead->Name() : "none", type ? type->Name() : "none");
    }
    // Combat_Lighting, not MapClass::FlashbangWarheadAt: natively the header's name is an alias of Combat_Lighting
    // (both 0x0048A620) with its arguments in another order, so (damage, warhead, coord) reached it as (coord, damage,
    // warhead): a Floating Disc's laser hit crashed (iPad, 2026-12-18, Combat_Lighting+0x88 from DiskLaserClass::AI).
    Combat_Lighting(coord, damage, warhead);
}

// ---- temporal (Antares BuildingClass_Disable/Enable_Temporal_Factories 0x4521C8, 0x452218) ----

void rtechno_factory_queues(BuildingClass *building)
{
    BuildingTypeClass const *type = building->Class;
    if (type->ToBuild != RTTI_NONE && building->House) building->House->Update_Factories(type->ToBuild, type->Naval, 0);
}

// ---- NoSpawnAlt (Antares Hooks.Turrets.cpp 0x5F8277, 0x5F848C, 0x73B6E3) ----

// ObjectTypeClass::Fetch_Voxel_Image, a unit type with NoSpawnAlt=yes: <image>WO loaded into its own slot.
// False: missing or broken (the whole voxel image fails, as with Ares).
bool rtechno_load_no_spawn_alt(ObjectTypeClass *type)
{
    VoxelDataStruct &slot = *no_spawn_alt.find_or_make(type);
    free_voxel(slot);
    char name[64];
    snprintf(name, sizeof name, "%sWO", (char const *)type->GraphicName);
    // Loaded straight into the slot: VoxelDataStruct's destructor frees its libraries, so a temporary copied
    // in would free them once here and again when the type goes (a double free at every Load_Game).
    bool ok = load_voxel(slot, name);
    static int told = 0;
    say(told, 4, "NoSpawnAlt: %s's %s %s", type->Name(), name, ok ? "loaded" : "missing or broken");
    return ok;
}

// UnitClass::Unit_Draw_Voxel, no spawns docked: the type's own spawn-less body (else the game's AuxVoxel).
VoxelDataStruct const &rtechno_no_spawn_alt_voxel(UnitTypeClass const *type)
{
    VoxelDataStruct const *v = no_spawn_alt.find(type);
    if (v && v->VoxLib && v->MotLib) return *v;
    return type->AuxVoxel;
}

// ---- smaller hooks ----

// BuildingClass::Infiltrate's standard effects (Antares BuildingClass_Infiltrate_Standard 0x4574D2/0x457533,
// SidebarClass::SidebarNeedsRepaint): the sidebar is redrawn. Ares also draws it at once (SidebarClass::Draw(1));
// here the redraw waits for the frame's own draw (an Infiltrate runs from the game logic, outside the draw).
void rtechno_sidebar_repaint()
{
    SidebarClass &bar = Map;
    bar.IsToRedraw = true;
    bar.IsForceCompleteRedraw = true;
    int tab = bar.ActiveTabIndex;
    if (tab >= 0 && tab < SidebarClass::STRIPS) {
        bar.Column[tab].AllowedToDraw = true;
        bar.Column[tab].IsToRedraw = true;
    }
    Map.Flag_To_Redraw(GS_REDRAW_DIRTY);
}

// TechnoTypeExt::CanBeBuiltAt.
bool rtechno_can_be_built_at(TechnoTypeClass const *type, BuildingTypeClass const *factory)
{
    TypeExt const *e = ext(type);
    TypeExt const *f = ext(factory);
    bool listed = e && e->built_at.count > 0;
    if (!listed) return !(f && f->explicit_only);
    return list_has_building(e->built_at, factory);
}

// BuildingClass::Exit_Object, a busy factory looking for another (Antares
// BuildingClass_KickOutUnit_FindAlternateKickout 0x4444E2); the caller checks the other has no Factory.
bool rtechno_alternate_kickout(BuildingClass const *source, BuildingClass *other, TechnoClass const *production)
{
    if (other == source || other->Get_Mission() != MISSION_GUARD) return false;
    if (other->Class->ToBuild != source->Class->ToBuild || other->Class->Naval != source->Class->Naval) return false;
    return production && rtechno_can_be_built_at(production->Techno_Type_Class(), other->Class);
}

// BuildingExt::KickOutClones, the whole of it: a vehicle out of a war factory (CloningFacility= buildings of
// its Naval=, ares_keys.cpp) or an infantry out of a barracks (the cloning vats), or the ClonedAt= buildings;
// ClonedAs= changes what comes out (only within its kind).
void rtechno_kick_out_clones(BuildingClass *factory, TechnoClass *production)
{
    if (!factory || !production || !factory->House) return;
    BuildingTypeClass const *ftype = factory->Class;
    if (ftype->Cloning || (ftype->ToBuild != RTTI_INFANTRYTYPE && ftype->ToBuild != RTTI_UNITTYPE)) return;
    TechnoTypeClass const *ptype = production->Techno_Type_Class();
    if (!ptype || !cloneable(ptype)) return;
    TypeExt const *e = ext(ptype);
    TechnoTypeClass const *clone_type = ptype;
    if (e && e->cloned_as[0]) {
        if (TechnoTypeClass const *as = find_techno_type(e->cloned_as)) clone_type = as;
    }
    if (clone_type->Fetch_RTTI() != ptype->Fetch_RTTI()) return;
    HouseClass *owner = factory->House;
    bool explicit_sources = e && e->cloned_at.count > 0;
    bool is_unit = ftype->ToBuild != RTTI_INFANTRYTYPE;
    if (!is_unit && !explicit_sources) {
        for (int i = 0; i < owner->CloningVats.Count(); ++i)
            if (owner->CloningVats[i]) kick_out_clone(owner->CloningVats[i], clone_type, owner);
    }
    if (explicit_sources || is_unit) {
        for (int i = 0; i < owner->Buildings.Count(); ++i) {
            BuildingClass *b = owner->Buildings[i];
            if (!b || b->IsInLimbo) continue;
            bool clone = explicit_sources ? list_has_building(e->cloned_at, b->Class)
                                          : (cloning_facility(b->Class) && b->Class->Naval == ftype->Naval);
            if (clone) kick_out_clone(b, clone_type, owner);
        }
    }
}
}  // namespace ares
