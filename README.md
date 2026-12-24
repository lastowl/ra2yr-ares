# ra2yr-ares

Ares, the Yuri's Revenge engine extension, ported to
[redalert2-modern](https://github.com/meastes/redalert2-modern)'s native Yuri's Revenge, so that
mods made for Ares (Mental Omega, Red Resurrection and others) run on macOS and iOS.

It is a port of [Antares](https://github.com/Phobos-developers/Antares), the reconstruction of
Ares 3.0p1's source. Ares patches `gamemd.exe` at fixed addresses. The native game has no
`gamemd.exe`, so each hook is applied instead as a source edit to the decompiled game at the
matching point.

## Licence

This repository is under the **4-clause BSD licence** ([LICENSE](LICENSE)), the same as Ares and
Antares: Copyright (c) 2008+, All Ares Contributors. Every source file keeps that notice.

redalert2-modern is GPL-3.0. The advertising clause of the 4-clause BSD licence is generally held to
be incompatible with the GPL. Keep the two as separate source trees, and build them together for
yourself. **Don't distribute binaries that combine them.**

No game or mod files are included. You need your own copy of Yuri's Revenge, and of any mod you
play.

## Building

Mods without Ares, and map packs, work in upstream
[meastes/redalert2-modern](https://github.com/meastes/redalert2-modern) as they are: its Mods screen imports them
(.zip or .rar), with map packs and game modes. Either repository will do for those.

Ares mods (Mental Omega, Red Resurrection and the like) need this extension built in, and the build option it uses
(`RA2_YR_EXTENSION`) is not in upstream: its maintainer prefers not to carry a switch whose purpose is a combination
that can't be distributed (see the licence note above), and upstream's Mods screen turns Ares mods away. The option
lives on the `main` branch of [lastowl/redalert2-modern](https://github.com/lastowl/redalert2-modern), which also
carries the fixes these mods have needed and takes upstream's useful fixes as they come. Clone it, and this
repository next to it, then build with Ares:

```sh
git clone https://github.com/lastowl/redalert2-modern
git clone https://github.com/lastowl/ra2yr-ares
cd redalert2-modern
./build.sh mac-one -DRA2_WITH_ARES=ON            # macOS
RA2_IOS_TEAM=<team id> ./build.sh ios device -DRA2_WITH_ARES=ON   # iOS
```

`-DRA2_WITH_ARES=ON` looks for `../ra2yr-ares`. To use another folder, pass
`-DRA2_YR_EXTENSION=/path/to/ra2yr-ares` instead.

In the game, open the Mods screen. A mod made for Ares (`Ares.dll` in its folder, or
`Requires=Ares` in its `mod.ini`) has an Ares switch, on by default. Without Ares built in, such a
mod is listed but can't be chosen.

## Layout

| Path | What |
|---|---|
| `extension.cmake` | Tells redalert2-modern's build what to add (sources, glue, fixup rows) |
| `fixups.json` | The hooks: source edits to the decompiled game, applied after redalert2-modern's own rows. Every Ares path is behind `ares::enabled`, so a game with Ares off is unchanged. |
| `src/` | The ported Ares code (`ares_*.cpp`, declarations in `ares_hooks.h`) |
| `glue/` | Code appended to game units by `fixups.json` rows |
| `tools/` | `map_hooks.py` maps Antares hooks to decompiled functions; `mixtool.py` and `mod_ares_keys.py` list the Ares keys a mod uses |
| `docs/porting-notes.md` | How the port was done, area by area |
| `tests/` | The key tests: `run_keymod.py` plays each case of `keymod/cases` (a stock Yuri's Revenge game with the case's keys, harness orders, log checks) and writes a pass/fail table; `keymod/doc_keys.csv` lists the keys the [Ares documentation](https://ares-developers.github.io/Ares-docs/) describes, `keymod/doc_status.csv` which the port reads and tests (`tools/doc_keys.py`) |

## Status

Every one of Antares's 1,483 hooks has been reviewed. Most are ported. The rest are Windows-only,
logging, or plumbing the native build doesn't need, or are listed below. Mental Omega 3.3.6 plays its skirmishes, saves and loads
on macOS and iPad.

Not ported yet:

- two of Ares's development hotkey commands: MapSnapshot (the port's scenario writer does not write maps
  back) and MemoryDump (a Windows minidump). AIControl, AIBasePlan, DumpTypes, FPSCounter and TogglePower
  are ported;
- the Ares 0.x superweapon cursor keys (`Cursor.Frame` and the rest; Ares 3 reads `Cursor=` as a
  `[MouseCursors]` name, which is ported).
  `tests/keymod/doc_status.csv` lists every documented key and whether the port reads it.

Key tests: 118 cases in `tests/keymod/cases`, all passing (2026-12-18). Of the 319 keys the Ares documentation
describes, the port reads 312 (270 by name, 23 composed, 15 the game's own, 4 under Antares's name; 7 unread),
and 88 have a case (31 before). `tests/keymod/doc_status.csv` has the per-key status.

Hooks that are not applicable to the native build (reviewed, nothing to port):

- logging only: `WinMain_LogNonsense` (0x6BB9DD), `Handle_Static_Messages_LoopingMovie` (0x615BD3),
  `sub_7209D0_NoLog`, `Theme_Stop_NoLog`, `sub_720EA0_NoLog`, `Game_ReloadNeutralMIX_NewLine` (0x534F89),
  `Global_CollectScoreScreenData` (0x5C9A6E), `TriggerTypeClass_LoadFromINI_House` (0x7272B5, a log line);
- speed only, same result: `StupidPips1/2` (0x531726, 0x53173F; the pip loader is idempotent),
  `ObjectClass_GetCell` (0x5F698F), `TechnoClass_Update_DamageSparks` (0x6FACD9, an early out), the
  `*_Demacroize` hooks (0x458E1E, 0x6F90F8, 0x70133E, 0x707EEA), `TechnoClass_CreateGap/DeleteGap_Optimize`
  (0x6FB306, 0x6FB5F0), `INIClass_Section_GetKeyName` / `INIClass_GetString` (0x526CC0, 0x528A10, Ares's INI
  index), Ares's own particle system handlers (`ParticleSystemClass_Draw/SpawnParticle/Update`, 0x62E2AD,
  0x62E380, 0x62FD60, 0x6D9427; the game's handlers run);
- Windows, DirectDraw or the original executable, which redalert2-modern replaces: `QueryPerformance`
  (0x5CB0B1), `OptionsDlg_WndProc_RemoveResLimit/RemoveHiResCheck` (0x56017A, 0x5601E3),
  `sub_789960_RemoveWOLResolutionCheck` (0x78997B), `DirectDrawCreate` (0x7C89D4), `Game_MakeScreenshot`
  (0x537BC0), `Game_Terminate_Mouse` (0x6BED08), the minimap surface locks (0x65731F-0x657D8A),
  `BSurface_DrawSHPFrame1_Buffer` (0x437CCC), `CDFileClass_SetFileName` / `FileFindOpen` (0x47AE36, 0x47B026),
  `Ares_NoLogo` (0x52C5E0), `YR_CmdLineParse` (0x52F639), `ExeRun` / `ExeTerminate` (0x7CD819, 0x7CD8EF),
  `LoadRA2MD` (0x6BC0CD, Ares.ini), the version strings (0x532017, 0x74FAE0, 0x74FDC0),
  `Load_Bootstrap_AresMIX` (0x53029E) and `sub_6BE1C0` (0x6BE9BD; there is no ares.mix), the
  `*_Buffer` read buffers (0x7274AF-0x727544, 0x7349CF), the save-order hooks for sides
  (0x67D315-0x67F281), `WeaponTypeClass_Save` (0x772F8C) and `Scenario_ClearClasses` (0x685659; the port
  keeps its own per-module state, cleared on load);
- covered another way: `INIClass_ReadScenario_EarlyLoadRules` (0x6873AB; side keys are read from the rules
  when needed), `InfantryClass_UpdatePosition_BeforeInfantrySpecific` (0x519675; the Theft_AI rewrite),
  the academy hooks (0x445905, 0x446366, 0x448AB2, 0x4491D5; the academy bonus is looked up from the
  owner's buildings when a unit is made), `BuildingTypeClass_GetMaxPips` / `IsUndeployable` (0x45ECE0,
  0x465D4A; both use the custom foundation's width), the loading screen country hooks (0x553412-0x553D06),
  the superweapon type hooks (`LoadFromINI`, `FindIndex`, `GetAction`, `Launch`, `CustomSWAction`,
  `PsyDom_Update`, `LogicClass_Update`, `MapClass_SelectDamageAnimation_LightningWarhead`,
  `BuildingClass_SW2Available`; ares_super.cpp, ares_swtypes.cpp and ares_cursor.cpp do this work), and
  `SuperWeaponTypeClass_FindFirstOfAction` (0x6CEEB0; nothing in the port calls it);
- the taunt hooks (0x536438, 0x48DA3B) only matter for country numbers above 15 in a network game; the
  port keeps the game's four-bit country in the taunt packet.

The fixup rows are text edits to redalert2-modern's decompiled source. If that source changes, the
build stops and names any row that no longer matches.
