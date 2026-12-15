// SPDX-License-Identifier: BSD-4-Clause
// Ares's random map generator changes in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/RMG.cpp: RMG_EnableArchipelago 0x596FFE, RMG_EnableDesert 0x5970EA,
// MapSeedClass_DialogFunc_SurpriseMe 0x596786, _GetData 0x596C81, _SetData 0x5971EA,
// MapSeedClass_LoadFromINI 0x5982D5, MapSeedClass_Generate_UrbanAreas 0x598FB8,
// _PlaceUrbanStructures_Start/_Loop/_SanityCheck 0x5A65CA/0x5A6619/0x5A66B0, _PlaceUrbanFoots 0x5A6998;
// the road-end and bridge fixes 0x5A5C6A, 0x5A5D6F, 0x5A5F6A, 0x5A6464, 0x59000E, 0x5900F7, 0x58FCC6,
// 0x58FBDD, 0x58FA51, 0x58FE7B and IsometricTileTypeClass_CreateFromINIList_MediansFix 0x545904 are rows
// only), Copyright (c) 2008+, All Ares Contributors.
//   The map type list offers Archipelago and the climate list Desert (the game's hidden entries).
//   RMGMD.INI [General] GenerateUrbanAreas=yes (or the dialog's "urban areas" box, which Surprise Me sets at
//   random): the generator builds towns (the game's unused Generate_Urban_Areas) from
//   [Urban] Structures= (default CABUNK01,CABUNK02,CAARMY01-04,CACHIG03,CANEWY01,CANEWY14,CANWY09,CANWY26,
//   CANWY25,CATEXS07), Infantry= (CIV1,CIV2,CIV3,CIVA,CIVB,CIVC), Vehicles= (TRUCKA,TRUCKB,COP,EUROC,SUVW,
//   SUVB,FTRK,AMBU); unknown names are skipped.
//   Surprise Me picks the map type and climate among every entry of their lists.
#include "always.h"
#include <windows.h>
#undef LoadString
#include "ccini.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "unit.h"
#include "unittype.h"
#include "_rand.h"
#include "random.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }

enum { CHK_RMG_URBAN_AREAS = 5000, MAX_NAMES = 64 };

struct NameList {
    char names[MAX_NAMES][32];
    int count = 0;
    void tokenize(char const *text)
    {
        count = 0;
        char buf[1024];
        snprintf(buf, sizeof buf, "%s", text);
        for (char *tok = strtok(buf, ","); tok && count < MAX_NAMES; tok = strtok(NULL, ",")) {
            while (*tok == ' ' || *tok == '\t') ++tok;
            char *end = tok + strlen(tok);
            while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
            if (!*tok) continue;
            snprintf(names[count++], 32, "%s", tok);
        }
    }
};

bool urban_areas = false;
bool urban_read = false;
NameList structures, infantry, vehicles;
}  // namespace

// MapGeneratorClass::Load_Settings (RMGMD.INI), once (Antares UrbanAreasRead).
void rui_rmg_read(CCINIClass &ini)
{
    if (urban_read) return;
    urban_read = true;
    urban_areas = ini.Get_Bool("General", "GenerateUrbanAreas", urban_areas);
    char buf[1024];
    ini.Get_String("Urban", "Structures",
        "CABUNK01,CABUNK02,CAARMY01,CAARMY02,CAARMY03,CAARMY04,CACHIG03,CANEWY01,CANEWY14,CANWY09,CANWY26,CANWY25,CATEXS07",
        buf, sizeof buf);
    structures.tokenize(buf);
    ini.Get_String("Urban", "Infantry", "CIV1,CIV2,CIV3,CIVA,CIVB,CIVC", buf, sizeof buf);
    infantry.tokenize(buf);
    ini.Get_String("Urban", "Vehicles", "TRUCKA,TRUCKB,COP,EUROC,SUVW,SUVB,FTRK,AMBU", buf, sizeof buf);
    vehicles.tokenize(buf);
    if (logging())
        fprintf(stderr, "ares: RMG urban areas %s: %d structures, %d infantry, %d vehicles\n", urban_areas ? "on" : "off",
            structures.count, infantry.count, vehicles.count);
}

// Generate_Random_Map: whether towns are built.
bool rui_rmg_urban_areas()
{
    static int told = 0;
    if (urban_areas && logging() && told < 3) { ++told; fprintf(stderr, "ares: RMG building urban areas\n"); }
    return urban_areas;
}

// Generate_Urban_Buildings: the structure list (its names; 0 = none: nothing is placed).
int rui_rmg_urban_structure_count() { return structures.count; }
char *rui_rmg_urban_structure(int index)
{
    return (index >= 0 && index < structures.count) ? structures.names[index] : NULL;
}

// Generate_Urban_Units: a civilian (infantry or vehicle) for the house, picked with the non-critical
// generator as Ares does; NULL if the lists are empty or the type is unknown.
FootClass *rui_rmg_urban_foot(HouseClass *owner, bool &none)
{
    int length = infantry.count + vehicles.count;
    none = length == 0;
    if (none) return NULL;
    int index = (int)((unsigned)NonCriticalRandomNumber() % (unsigned)length);
    static int told = 0;
    if (index < infantry.count) {
        int type = InfantryTypeClass::From_Name(infantry.names[index]);
        if (type < 0 || type >= InfantryTypes.Count()) {
            if (logging()) fprintf(stderr, "ares: unknown InfantryType %s in RMG config\n", infantry.names[index]);
            return NULL;
        }
        if (logging() && told < 4) { ++told; fprintf(stderr, "ares: RMG urban infantry %s\n", infantry.names[index]); }
        return new (ra2port::factory_alloc) InfantryClass(InfantryTypes[type], owner);
    }
    index -= infantry.count;
    int type = UnitTypeClass::From_Name(vehicles.names[index]);
    if (type < 0 || type >= UnitTypes.Count()) {
        if (logging()) fprintf(stderr, "ares: unknown VehicleType %s in RMG config\n", vehicles.names[index]);
        return NULL;
    }
    if (logging() && told < 4) { ++told; fprintf(stderr, "ares: RMG urban vehicle %s\n", vehicles.names[index]); }
    return new (ra2port::factory_alloc) UnitClass(UnitTypes[type], owner);
}

// MapSeedClass::Get_Settings / Set_Settings: the dialog's urban areas box.
void rui_rmg_get_dialog(void *window)
{
    if (HWND box = GetDlgItem((HWND)window, CHK_RMG_URBAN_AREAS))
        urban_areas = SendMessage(box, BM_GETCHECK, 0, 0) == 1;
}

void rui_rmg_set_dialog(void *window)
{
    if (HWND box = GetDlgItem((HWND)window, CHK_RMG_URBAN_AREAS))
        SendMessage(box, BM_SETCHECK, urban_areas ? 1 : 0, 0);
}

// Surprise Me: the map type and climate among all the lists' entries, and the urban areas at random (only
// with the box there), all from the non-critical generator (Antares Randomizer::Global).
void rui_rmg_surprise(void *window, int &map_type, int &biome)
{
    HWND dialog = (HWND)window;
    if (HWND list = GetDlgItem(dialog, 0x405)) {
        int count = (int)SendMessage(list, CB_GETCOUNT, 0, 0);
        int index = NonCriticalRandomNumber(0, count - 1);
        map_type = (int)SendMessage(list, CB_GETITEMDATA, (WPARAM)index, 0);
    }
    if (HWND list = GetDlgItem(dialog, 0x407)) {
        int count = (int)SendMessage(list, CB_GETCOUNT, 0, 0);
        int index = NonCriticalRandomNumber(0, count - 1);
        biome = (int)SendMessage(list, CB_GETITEMDATA, (WPARAM)index, 0);
    }
    if (GetDlgItem(dialog, CHK_RMG_URBAN_AREAS)) urban_areas = (NonCriticalRandomNumber() & 1) != 0;
    if (logging()) fprintf(stderr, "ares: RMG surprise: map type %d, climate %d, urban areas %d\n", map_type, biome, urban_areas ? 1 : 0);
}
}  // namespace ares
