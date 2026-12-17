# Heresy (demo)

A dark-fantasy first-person dungeon crawler set in an overgrown ruin, in the spirit of
the classic 90s 2.5D shooters. Native C++17 / SDL3 / OpenGL 3.3. Every texture, sprite
and sound is generated in code at startup, so there are no asset files.

## Build & run
    cmake -S . -B build && cmake --build build -j
    ./build/heresy

## Profiles & saves
The game opens on **Who are you?**: pick or create a profile (your name). Everything you
earn across playthroughs is kept under that profile. Each profile has one active run,
checkpointed at the start of every level; **Save and Quit to Menu** (pause menu) and
**Continue Run** resume from there. Dying ends the run. Profiles are plain text files in
`~/.local/share/Heresy/Heresy/profiles/`.

## Controls
| Action | Key |
|---|---|
| Move / strafe | W A S D |
| Look | Mouse |
| Run (default) / Sprint / Walk | — / hold Shift (drains stamina) / hold Alt |
| Jump | Space |
| Crouch | Ctrl or C |
| Fire weapon | Left click (hold) |
| Switch weapon | R or mouse wheel |
| Cast prayer in slot | 1-4 (F = Mend) |
| Select prayer / cast selected | Q, E or mouse wheel / right click |
| Character sheet | hold Tab |
| Pause menu | Esc |
| Help / fullscreen | F1 / F11 |

## Level 1: The Graveyard
A moonlit graveyard walled in by dead forest, with the boarded-up chapel looming at the
north end. Four **crypts** hold sleeping gargoyles: two inside on the sarcophagi and
one watching from the roof. Clearing a crypt lights the braziers at its door.
When all four are cleansed, the **great grave** tears open and the **Imp Champion** climbs out
(5x a gargoyle's health, sword charges, volleys of three big fast fireballs, then a 5-second rest).
Slay it and the great headstone splits into a **portal** into the chapel.

## Level 2: The Catacombs (generated)
Built fresh from the run's seed out of hand-drawn room templates (`src/room_templates.hpp`):
7-9 rooms joined by corridors, with water, ledges, crawlspaces, reliquaries and a sealed shrine.
Slay everything to open it. The seed is shown on the pause and character screens; Continue rebuilds
the same layout. `./build/gen_test` checks 50 seeds and `--print SEED` draws one as ASCII.

## Level 3: The Boarded Chapel
A ruined nave with pews and pillars, moonlight pouring through the collapsed roof, two side
chapels and a bell tower. **Fallen priests**, mummified and shambling, kneel until they notice you:
- **Acolyte**: slow melee, comes in groups
- **Hollow Deacon**: keeps its distance and throws dark bolts
- **Censer-Bearer**: leaves poison clouds behind it

Put all 15 to rest and **Our Lady Abbess** appears at the altar: staff strikes and curses
(Silence, Frailty, Rot). "Kill" her and she morphs into **the Abcess** (3x health, 2x damage),
with hellfire that **burns** and poison breath that drains **stamina**. Slay her to finish the run.

## Classes
- **Priest**: Faith refills over time; Scepter of Dawn and prayers. Right click casts the selected prayer.
- **Paladin** (unlock by finding **the Oathstone** reliquary, needs 150 Renown): longsword swings
  (left click) and a shield (hold right click to block; raise it just before a hit to **parry** and
  stun). **Zeal** builds by hitting, blocking and parrying, and fades out of combat. Heavy armour:
  130 health, takes 20% less damage, sprinting costs more. Oaths: Shield Bash, Lay on Hands, plus
  unlockable Charge, Consecrate and Avenger's Shield; Smite and Purify are shared with the Priest.
- **Druid** (unlock **the Thornwood Seed** from a reliquary at 300 Renown): Thornwood staff
  fires a spread of thorns. **5** shifts to Hart (regenerates health), **6** to Wolf
  (fast melee), **7** to Raven (higher jumps and slow falls), and **8** to Bear
  (sweeping claw strikes and damage reduction). **R** returns to human. In any
  animal form Thrive rises over time and rewards playing to the form's strengths.
  Shift at Solstice or later to trigger that form's Turning effect. **1** casts
  Roots and **2** casts Regrowth. Draft Barkskin, Swarm, Moonfire, and Call Lightning
  as you unlock them. All Rites use cooldowns. Try it directly with
  `./build/heresy --class druid`.
- Bard is planned (see `DESIGN.md`).

## Weapons & boss drops
- **Scepter of Dawn** (always carried): close-range holy bolts whose damage fades with distance.
  **Dawnstones** upgrade it to II and III within a run.
- **Staff of the Abbess**: lightning that chains between 3 foes for half the scepter's damage each.
- Bosses have a chance to drop loot: the Imp Champion a Dawnstone (50%); Our Lady Abbess her staff
  (50%), which also unlocks it for your profile's future loadout drafts.

## Health, Faith, Stamina
- **Health**: Burn damages it. **Faith**: pays for prayers. **Stamina**: sprinting and jumping;
  Poison drains it. At 0 stamina you're exhausted and must walk until it recovers.
- **Purify** (prayer) cleanses Burn, Poison and curses, even while Silenced.

## Progression
- **Renown** (per profile, lifetime): kills, bosses and cleared levels earn it.
- **Reliquaries** (3 per level) each hold something your profile hasn't unlocked.
  Walk up to one to *encounter* it.
- **Character screen** after every level and when the run ends: stats, items, prayers, Renown
  gained, and an **unlock roll**: one random encountered item whose Renown requirement you meet.
- **Loadout draft** at the start of a run: offered 3 of your unlocked prayers (keep 2) and
  2 of your unlocked items (keep 1). The Scepter of Dawn and Mend are always carried.
- Unlockables live in `src/progression.hpp`: prayers Smite, Renewal, Radiance, Aegis and Purify; items
  Ember Heart, Pilgrim's Flask and Vigil Censer; and a Druid charm for a future calling.
Boss tuning lives at the top of `main.cpp` (`BOSS_HP`, `BOSS_SPEED`, `BOSS_VOLLEY`, `BOSS_REST`).

## Code map
- `src/main.cpp`: game loop, player physics, gargoyle AI, spells, rendering, HUD
- `src/level.hpp`: the map (grid cells with per-cell floor/ceiling heights)
- `src/textures.hpp`: procedural textures and sprites
- `src/audio.hpp`: software mixer and synthesized sound effects
- `src/profile.hpp`: profile/run save files
- `src/progression.hpp`: prayers and the unlock catalog
- `src/generator.hpp`, `src/rooms.hpp`, `src/room_templates.hpp`: procedural Catacombs
- `Spell` table in `main.cpp`: the hook for unlocking new spells as you progress

## Debug flags
Any of `--play`, `--pos`, `--killall`, `--killboss`, `--autofire` skip the menu and play without a profile.
`--profiles DIR` use another save folder · `--keys "ENTER,T:NAME,DOWN,ESC,DIE"` scripted input ·
`--pos X Z YAW` start position · `--killall` (cleanses crypts / rests priests) · `--killboss` · `--level 2|3` · `--seed N` · `--unlock smite,aegis,...` · `--sheet` · `--class paladin` · `--autofire` · `--shot out.bmp --frames N` screenshot and exit
