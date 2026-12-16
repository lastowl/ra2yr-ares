# Ares for the native Yuri's Revenge (subproject)

Goal: Ares, Yuri's Revenge's engine extension (github.com/Ares-Developers/Ares, BSD-style
licence, `src/LICENSE`), working inside this port so mods made for it (Mental Omega among them)
can run, on the Mac and on iOS. It is a per-mod setting in the Mods screen.

## Licence (read first)

Antares (`vendor/antares`) carries Ares's 4-clause BSD licence; its advertising clause is generally held
incompatible with this project's GPL-3.0, and YRpp has no licence at all. Builds with Ares are for
personal use; nothing here goes upstream (redalert2-modern) until the licensing is settled, for
example with the Ares and Antares authors' permission.

## How Ares works, and how it can work here

Ares is a DLL that Syringe loads into `gamemd.exe`. Each `DEFINE_HOOK(address, name, size)` in
its source overwrites the original program at a fixed address with a jump to Ares's code, which
reads and changes the CPU registers and the stack and says where execution continues.

This port has no `gamemd.exe` at run time: Yuri's Revenge is rebuilt from decompiled C++
(`vendor/ra2-decomp`), each function marked with its original address
(`// FUNCTION: GAMEMD 0x...`). So no hook can be applied as it is. Instead, each one is made a
call at the matching point in the decompiled source:

1. **Map** (`tools/map_hooks.py`): every Ares hook → the decompiled function that holds it,
   and the offset into it.
2. **Port the data layer**: Ares's extension classes (`src/Ext/*/Body.*`: extra data attached to
   each game object, read from INI) build against the port's classes instead of YRpp's
   headers, which describe the original program's memory layout.
3. **Port the hooks, area by area**: each hook's register and stack work becomes plain C++ at
   its point in the decompiled function (behind `if (ares::enabled)`), so the game without Ares
   is unchanged.
4. **Load it per mod**: the Mods screen's Ares switch (`ares_yr:<folder>` in the app's
   settings; default on for a mod made for Ares: `mods::needs_ares`) turns it on at start-up.
   A build has Ares when compiled with `RA2_HAVE_ARES`; until then a mod set to use it is listed
   but cannot be chosen.

## Status

- [x] Per-mod Ares setting in the Mods screen; detection (mod.ini `Requires=Ares` or `Ares=yes`,
      or `Ares.dll` / `Syringe.exe` in the mod folder); start-up refuses an Ares mod without it.
- [x] Hook mapping tool.
- [x] Ares source cloned in `vendor/ares` (public master 4f1d929920, Ares 0.A, January 2016) and
      the mapping run (`ares/out/hooks.csv`): 1,187 hooks, 1,183 (99%) inside decompiled functions,
      657 distinct functions; none in a stub. Largest areas: Misc 357, Techno 204, Building 101,
      superweapons 67, House 60, Rules 48, Side 46, WeaponType 45.
- [x] Public Ares stops at 0.A: later versions (3.0, 3.0p1, December 2020) are closed. Antares
      (github.com/Phobos-developers/Antares) reconstructs 3.0p1, the version current mods are built
      for: the base. Pinned in `vendor/antares` (the Ares 0.A clone removed) (792ead301d, YRpp ef1c565ade); mapping in
      `ares/out/antares_hooks.csv`: 1,483 hooks, 1,479 (99%) inside decompiled functions, 801
      distinct functions. Largest areas: Misc 414, Techno 273, Building 128, House 71,
      superweapons 67, TechnoType 64, WarheadType 59, WeaponType 56.

## What porting a hook looks like

`BulletClass_ShouldDetonate_Obstacle` (0x468BE2, 6 bytes) lands at +0x32 in
`BulletClass::Is_Forced_To_Explode` (`vendor/ra2-decomp/src/bullet.cpp`), on the
`SubjectToCliffs || SubjectToWalls` block. Its two return addresses are that block's "explode" and
"carry on" paths. In the port it becomes `if (ares::enabled) { Ares's check } else { the block }`:
the register reads (`GET(BulletClass*, pThis, ESI)`) become the function's own `this` and locals.

## Pilot result (2026-12-13)

Built with `./build.sh mac-one -DRA2_WITH_ARES=ON`. The foundation works: `ares/fixups.json` (11 rows,
applied by `yr/tools/yr_units.py --extra-fixups`), `ares/src` compiled with the YR units, the
extension table (`ext_map.h`; the units' VC6 dialect cannot build the standard library's
containers, so it has its own), and the switch (`ra2_ares_enable`, from the Mods screen's per-mod
setting; `RA2_NATIVE_ARES=1` for tests).

Bullet area ported so far: the BulletType keys (all read), `Parachuted`, `BallisticScatter.Min/Max`,
`AnimLength`, the shrapnel weapon fix. Tested on the Mac with a test mod (the rules saved by
`RA2_NATIVE_ARES_DUMP_INI=1`, plus `[Cannon] Parachuted=yes` and others): the keys are read and
Grizzly shells, force-fired at the ground, drop by parachute (`RA2_NATIVE_ARES_LOG=1` logs each).
Six maps run 300 frames with Ares off and on, no faults.

Left in the bullet area: `Splits`/airburst (needs the warhead area's CanAffectTarget), `Ranged`
(the weapon area's projectile range), obstacles (`SubjectToBuildings`, `SolidLevel`,
`SubjectToTrenches`: TrajectoryHelper and the building area), firestorm walls, `AttachedSystem`.

Pace: once the foundation stood, each hook took minutes. The cost is in each area's helpers and
its links to other areas, not the hooks themselves.

## Mental Omega (2026-12-13)

A local copy, outside this tree (3.3.0 with the 3.3.6 patch; not
redistributable). It ships Ares 3.0 (internal 20.333.289); Antares is 3.0p1.

- **File names:** its `cncnet5mo.dll` renames the game's files (`RULESMD.INI` → `RULESMO.INI`,
  `EXPANDMD##.MIX` → `EXPANDMO##.MIX` and others). The port does the same from the mod's mod.ini
  `[Renames]` (port_core `set_mod_renames`; `yr/fixups.json` applies it in `CCFileClass`, so files
  inside MIX archives are found by the new names too). With these the game loads its archives and
  reaches the menus and the skirmish screen.
- **Text:** the game's own text was always there (the run log shows dialogs' label keys, not what
  is drawn). Mental Omega's own strings are Ares string tables (`stringtable00.csf`,
  `stringtable01.csf`, in `EXPANDMO97.MIX`), now loaded (ported: Antares `Misc/CSFLoader.cpp`,
  `ares/glue/csf_ares.inc`), with Ares's fix that opens the expansion MIX files before the
  string files (Expand_MIX_Reorg/Deorg, `Misc/Bugfixes.cpp`): 8,275 new labels.
  Ares's own labels (the 18 in the `ares.csf` of Ares's `ares.mix`: `GUI:PlayMission`,
  `GUI:SelectCampaign`, `TXT_FAKE`, `MSG:CannotFire` and the rest) are built in and added only
  where no table read has them; Mental Omega ships no `ares.mix`, so 10 of them come from there
  and its own CSF keeps its 8 (its campaign list's Play button was `MISSING:'GUI:PlayMission'`).
- **Its INI** (`tools/mixtool.py` extracts them from its MIX files; `tools/mod_ares_keys.py` lists
  the Ares keys; `out/mental_omega_keys.csv`): 1,034 distinct Ares keys, 26,257 settings, in nearly
  every area: custom armour types and their `Versus.*` (Enum, 8,682), TechnoType (7,659),
  BuildingType (5,558), superweapons (1,513), AttachEffect and other Misc (1,011), WarheadType (735),
  WeaponType (428), BulletType (310), Side, HouseType, AnimType, Rules, UI colours.

Mental Omega needs most of Ares, so the order follows its use:

1. ~~String tables~~ (done).
2. ~~Custom armour types~~ (done; `src/ares_armor.cpp`): `[ArmorTypes]`, a warhead's `Verses` and
   `Versus.<armour>` with `.ForceFire`, `.Retaliate` and `.PassiveAcquire` (249 armour types).
3. TechnoType and Techno, BuildingType and Building, superweapons: in progress.
   - Done: more than 18 weapons and turrets (`WeaponCount`, `TurretCount` up to 127,
     `src/ares_techtype.cpp`); `Foundation=Custom` with `Foundation.X/Y`, `Foundation.<n>` and
     `FoundationOutline.*` (`src/ares_foundation.cpp`; 152 of Mental Omega's buildings); extra
     building palettes (the game's own limit of one lifted); `CameoPCX`, `AltCameoPCX` and a
     superweapon's `SidebarPCX` (`src/ares_cameo.cpp`); `Bounty`, `Bounty.Value` (and the rookie,
     veteran and elite values), `GivesBounty`, `BountyEnablers` (`src/ares_bounty.cpp`; the flying
     "+$n" is not drawn); `Chronoshift.Allow` and `VehicleThief.Allowed` (`src/ares_chrono.cpp`;
     the hijack checks and `Theft_AI`); the AI's 100 type limit (Antares `Hooks.100.cpp`);
     `Insignia.Rookie/Veteran/Elite` and `InsigniaFrame.*` (`src/ares_insignia.cpp`); a building's
     `MuzzleFlash` past the game's 10 (`src/ares_buildart.cpp`, up to 64: `CAFORT` has 20 occupants);
     `ProtectedDriver` and `ProtectedDriver.MinHealth` (with KillDriver, below).
   - Anims: `CustomPalette` (`src/ares_animpal.cpp`; `~~~` takes the theater's suffix; all 61 of
     Mental Omega's palettes load).
   - Superweapons (`src/ares_super.cpp`): `Type=UnitDelivery` (`Deliver.Types`),
     `Type=GenericWarhead` (`SW.Warhead`, `SW.Damage`), `Type=EMPulse` (the game's own pulse-cannon
     mission: `EMPulse.Cannons`, `.Linked`, `.TargetSelf`, `.PulseBall`, `.PulseDelay`, `SW.MaxCount`,
     `SW.RangeMaximum/Minimum`; each cannon keeps its own target), `Action=Custom` (aimed),
     `Money.Amount`, `SW.Animation`, `SW.Deferment`. Availability: `SW.AuxBuildings`,
     `SW.NegBuildings`, `SW.RequiredHouses`, `SW.ForbiddenHouses`, `SW.AllowPlayer`, `SW.AllowAI`.
     A building's `SuperWeapons=` list past its two (`src/ares_buildsw.cpp`). Still recognised but
     inert: DropPod, Battery, Firestorm, SonarPulse, HunterSeeker and the other Ares types; the AI
     fires none of the Ares types; `SW.Inhibitors`, `SW.Designators`, `SW.Shots`, `Cursor` are not read.
   - Rules: `[WeaponTypes]` (`src/ares_rules.cpp`): every listed weapon is made before the types are
     read, so a weapon only a projectile names (`AirburstWeapon=`) is read (else it has no projectile:
     a crash). `CellSpread` past 10 (`src/ares_spread.cpp`, Ares's ring walk, up to 256).
4. Warheads (`src/ares_warhead.cpp`, `src/ares_emp.cpp`): `AffectsEnemies`, `AffectsOwner`,
   `PreventScatter` (and `[CombatDamage] Warhead.PreventScatter`), `InfDeathAnim`; EMP warheads
   (`EMP.Duration`, `EMP.Cap`, `EMP.Sparkles`; types' `ImmuneToEMP`, `EMP.Modifier`, `EMP.Threshold`)
   on the game's own paralysis (`EMPLockRemaining`). EMP leaves out the armour verses factor,
   TypeImmune, veteran immunity and trigger events. Also fixed: `HouseClass::AI_Unit`/`AI_Infantry`/
   `AI_Aircraft` counted types in a 100-slot array (Mental Omega has 364 vehicle types: a stack
   smash and then a crash in a long game); with Ares on the array holds `ARES_AI_TYPE_LIMIT`.
   KillDriver (`src/ares_killdriver.cpp`): `KillDriver`, `.KillBelowPercent`, `.Chance`, `.Owner`,
   `.RemoveVeterancy`, at the end of `Take_Damage`; the hand-over is the game's own capture. Not
   ported: Operator drivers, passenger ejection, trigger events, the war factory exception.
   Not yet: weapon keys, the rest of the bullet area, AttachEffect, Side keys (a fourth side's
   country plays, but without its Ares sidebar).
   HouseType (`src/ares_country.cpp`): `File.LoadScreen`, `File.LoadScreenPAL`,
   `LoadScreenText.Name/SpecialName/Brief`; a country the stock game does not know (by its ID, not
   its place in the list) gets no stock load screen. The skirmish side list takes every
   `Multiplay=yes` country (the game stops at 10; Mental Omega has 12).
5. Saved games (`src/ares_load.cpp`): after `Load_Game`, the types' Ares data is read again from
   the rules and art (Antares saves it in the game's save instead). Per-object Ares state is not
   saved (pending deliveries are dropped).

Testing Mental Omega's skirmish needs a real map: its skirmish screen offers only a placeholder
(`DUMMYPKT.MAP`; its own client supplies the map), so a test copies a map from its `MapsMO` folder
as `DUMMYPKT.MAP` into a map pack folder (`RA2_NATIVE_MAP_PACKS`). Its mod.ini `[Renames]` must also
rename the theater files (`TEMPERATMD.INI` → `TEMPERATMO.INI` and the others: its DLL names them
`%sMO.INI`), or its maps' tiles do not match. A port bug its maps found is fixed in
`yr/fixups.json`: LCW's fill (in both copies, `LCW_Uncomp` and `LCW_Uncompress`) wrote past its
buffer when shorter than the destination's alignment.

Two more port bugs Mental Omega found, fixed for every game:
- A new `BSurface`'s pixels were not cleared (`Buffer`, `yr/fixups.json`). Windows hands out a
  large allocation zeroed; macOS reuses freed blocks. Its skirmish setup background
  (`MnScrnLCoopGameSetup.shp`, much of it the transparent colour) showed the menu's last screen.
- A mod's settings file (`RA2MO.ini`, shipped in its folder) was read ahead of the copy the game
  saves to the write folder, so the side and colour chosen never came back. The write folder's
  copy now wins when it is the newer (`port/src/port_core.cpp`).
- A weapon without `Report=` has an empty sound list; the pulse cannon's and the drop pod's fire
  sound picked from it unchecked (`yr/fixups.json`). ARM's divide by zero gives 0 rather than a trap,
  so the index was the random number itself: a crash (Mental Omega's Mercury cannon).

## Plan

1. **Foundation**
   - A YRpp-name layer: Antares says `pThis->Owner`, `Type`, `MapClass::Instance`; the decomp says
     `Payback`, `Class`, `Map`. Either thin accessors or edits to Antares's code.
   - Extension data (`ExtMap.Find(object)`) attached to the port's objects.
   - INI reading through the port's own INI class.
   - `ares::enabled` set from the per-mod switch.
2. **Pilot: the Bullet area** (19 hooks), with a small test mod using Ares bullet tags. Measures the
   real time per hook.
3. **The rest, area by area**, in the order Mental Omega's rules need them. Each area is tested
   with Ares off (the game unchanged) and on.
