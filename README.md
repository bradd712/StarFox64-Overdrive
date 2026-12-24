# Star Fox 64: Overdrive

A Balatro-inspired score-attack roguelike mod for [Star Fox 64: Recompiled](https://github.com/sonicdcer/Starfox64Recomp).
Original code, built on the [SF64 mod template](https://github.com/sonicdcer/SF64RecompModTemplate).

> **Status: first playable skeleton, never run in-game.** The run logic is unit-tested natively and the mod compiles and
> packs to a `.nrm`, but nothing has been tested inside the actual game yet. See "Known risks".

## Install
Drop `StarFox64Overdrive.nrm` (from `build/` after building) into the Recomp mods folder and enable it.

## How it plays
After the title, pick **NORMAL** (untouched campaign) or **OVERDRIVE**.

* Each **Ante** has a Small, Big and Boss Blind. Each blind is an Arwing stage with a score **target**.
* Every kill scores **chips x mult**. Combos add mult; damage halves your combo.
  Skill points come from staying undamaged; clearing the stage adds objective points.
* Reach the target and clear the stage to get credits (reward + interest + overflow), then visit the **shop**.
* Small / Big blinds can be **skipped** for a tag (+6 credits or 2 free rerolls) but skip their payout and shop. Bosses carry a **condition** (No Bombs, Frail Combo, Tough Target, Single Laser, Taxman).
* Build: 4 equipment slots (stackable levels), 5 passive slots, 4 rarities. One death or one missed target ends the run.
  After Ante 8 the targets keep climbing forever (Endless).
* Every item is available in the shop from the start (rarity only changes how often it shows up).

## Layout
| Path | What |
| --- | --- |
| `src/overdrive/od_run.c`, `od_data.c`, `od_util.c`, `od.h` | Pure-C run core (no game deps) |
| `src/overdrive/od_game.c` | Game hooks: stage start/end, scoring sampling, loadout effects |
| `src/overdrive/od_ui.c` | recompui screens (mode select, blinds, cash-out, shop, run over, HUD) |
| `tests/` | `./tests/run_tests.sh`: native unit tests, 400 simulated runs, UI smoke test with stubbed recompui |

## Build
Needs clang 18+, `make`, and `RecompModTool` from [N64Recomp](https://github.com/N64Recomp/N64Recomp).
```
git submodule update --init --recursive
make
RecompModTool mod.toml build      # -> build/StarFox64Overdrive.nrm
```

## Known risks (first things to check in-game)
1. The hub is the game's own map state covered by an opaque UI; the title -> mode select -> blind select hand-off is unverified.
2. Stage end is detected by intercepting `Game_SetGameState` (`GSTATE_MAP` = cleared, `GSTATE_GAME_OVER` = died).
3. Intro skipping presses START for you, which only works on planets cleared in your save. Stage music after a skip is restored by hand for Solar, Zoness, Area 6, Sector Y and Venom.
4. UI callbacks may run off the game thread; clicks go through a small mailbox, but this is untested.
5. Score targets and prices are first guesses, not playtested.

## Developer mode

Open the shop and enter the Konami code on the D-Pad / buttons: Up Up Down Down Left Right Left Right B A. `DEBUG MODE ENABLED`
appears, the shop is free, and a DEBUG CATALOG button lets you equip any item (press an equipped chip to remove it). Enter the
code again to turn it off. Runs played with it are never recorded in your bests.
