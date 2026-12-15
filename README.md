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

The build option this uses (`RA2_YR_EXTENSION`) is proposed in
[redalert2-modern pull request 24](https://github.com/meastes/redalert2-modern/pull/24). Until it is merged,
build from that branch (`lastowl/redalert2-modern`, `mod-support`).

Clone this repository next to redalert2-modern and build the game with Ares:

```sh
git clone https://github.com/meastes/redalert2-modern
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

- unlimited sidebar cameos;
- the four-picture campaign menu (the campaign list menu is ported);
- Ares's extra hotkey commands (`[GlobalControls] DebugKeysEnabled=` is read for them), and
  `Abductor.Temporal`;
- `SW.VirtualCharge`, the charge-drain `SetOnHold` rewrite, and the per-type `AbortFire`.
- urban combat (trenches, `CanBeOccupiedBy`, `UC.FatalRate`, `Bunker.Raidable`), `Rubble.*`, gates, spotlights
  (`HasSpotlight`, `Spotlight.*`), `Operator`/`CanBeDriven`, Tiberium spills and `Refinery.UseStorage`,
  `LightningRod`, `Survivor.Pilot*`/`Survivor.Side#`, the Mutate and Deliver.Buildups superweapon keys, custom
  superweapon cursors (`Cursor.*`), `CameoPalette`/`SidebarPalette`, `AlphaImage`, `Wave.IsHouseColor`,
  `AmbientDamage`, `Deployed.Damage`, `EngineerCaptureLevel` and `Secret.Required/ForbiddenHouses`.
  `tests/keymod/doc_status.csv` lists every documented key and whether the port reads it.

The fixup rows are text edits to redalert2-modern's decompiled source. If that source changes, the
build stops and names any row that no longer matches.
