# Heresy: Design Notes

Living document of agreed design decisions. Items marked **(open)** still need a decision.

## Structure: Profiles and Runs
- **Profile** = who you are (a name). Holds everything persistent across playthroughs:
  lifetime **Renown** (name not final, could be Devotion or Prestige), unlocked items and prayers, stats.
  A new profile starts with nothing unlocked, so it can be played a different way.
- **Run** = one playthrough from Level 1. One active run per profile.
  Auto-saved at the start of each level. Pause menu offers **Save & Quit**; Continue resumes
  at the start of that level. (No mid-level saves.)
- **Class** is chosen per run. Classes: Priest, Paladin, Druid, Bard. Only **Priest** is
  playable for now; others shown as "coming soon".
- Unlocks belong to the profile, not the class: a Priest run can unlock a Druid item.

## Death and Unlocks
- Death ends the run. You earn **Renown** (cumulative, never spent) based on progress
  (levels cleared, kills, bosses).
- Every unlockable has:
  - a **minimum Renown** required before it can be unlocked
  - **where it is encountered**: sealed **reliquaries** placed in levels. You can see the
    item inside but can't use it until it's unlocked.
  - a **class tag** (may belong to a class other than the one being played)
- **Unlock roll** happens at every character screen (between levels, and at run end):
  pool = reliquaries encountered on that level, not yet unlocked, whose minimum Renown <=
  the profile's Renown. One random pick from the pool is unlocked.
  Items above your Renown show greyed out with their requirement.

## Loadout Draft (start of a run)
- Options are **randomized** from everything the profile has collected and learned.
- Implemented with the proposed numbers (not yet confirmed): offered 3 prayers, keep 2; offered 2 items, keep 1.
  Mend and the Scepter of Dawn are always carried. A fresh profile skips the draft. Druid items never enter a Priest's draft.

## Character Screen (between levels; also Tab in-game)
Name, class, Health, Faith (the Priest's mana), Items, Prayers (known/locked),
level results, Renown gained, unlock roll.

## Priest
### Starting weapon: Scepter of Dawn (replaces the wand). Fires holy light bolts.
### Other weapons (to unlock)
| Weapon | Feel |
|---|---|
| Flanged Mace | heavy melee, staggers, bonus vs stone (gargoyles) |
| Censer | swinging incense burner, short cone of burning smoke |
| Holy Water | thrown flasks, splash, burns demons |
| Bell of Warding | shockwave that knocks enemies back |
| Sunstaff | late-game channeled beam, drains Faith |

### 12 Prayers
| # | Prayer | Effect |
|---|---|---|
| 1 | Mend | instant heal |
| 2 | Smite | heavy holy strike on one target |
| 3 | Radiance | burst of light that knocks back nearby enemies |
| 4 | Aegis | damage-absorbing shield for a few seconds |
| 5 | Renewal | slow heal over time, cheaper than Mend |
| 6 | Sanctuary | glowing circle on the ground enemies won't enter |
| 7 | Turn the Unholy | demons and the undead flee in fear |
| 8 | Chains of Judgment | root one enemy in place |
| 9 | Lantern of Truth | floating light that follows you, reveals secret doors |
| 10 | Spirit Warden | ghostly ally that fights beside you |
| 11 | Last Rites | once per level, survive a killing blow |
| 12 | Pillar of Dawn | ultimate: column of light from above hits an area |

Four prayer slots on keys 1-4; right-click casts the selected prayer.

## Levels
### Level 1: The Graveyard (replaces the current Overgrown Sanctum)
- Outdoors at night: moon, sky, fog, iron fence, gravestones, dead trees.
  The boarded-up chapel is visible in the background but locked.
- **Four crypts** to clear (small interiors). **Gargoyles** perched on crypt roofs and inside.
  Clearing a crypt lights a brazier outside to show progress.
- After the 4th crypt, the **large central grave** spawns the **Imp Champion**
  (existing boss: sword and shield, 5x gargoyle HP, melee charge, 3-fireball volleys, 5 s rest).
- When the boss dies, the headstone **splits open into a portal**, leading to the
  character screen and then Level 2.

### Level 2: The Boarded Chapel
- The interior of the chapel seen from the graveyard: nave, broken pews, moonlight
  through a collapsed roof, side chapels; maybe a crypt below or a bell tower.
- Enemies: **fallen priests**, almost mummified and zombie-like. Ideas:
  - Fallen Acolyte: slow, shambling melee, comes in groups
  - Hollow Deacon: ranged, throws dark prayers
  - Censer-Bearer: leaves poison clouds
  - Boss: **Our Lady Abbess** (see Chapel Boss)

## Build Order
1. ~~Profile and menu system with saving~~ (done: profiles, name entry, class select, Continue/New Run/Delete, pause Save & Quit, death ends run)
2. ~~Graveyard level (outdoor rendering, crypts, grave, portal), Scepter of Dawn~~ (done)
3. ~~Character screen, Renown, reliquaries, unlock roll, loadout draft~~ (done)
4. ~~Boarded Chapel and fallen priests~~ (done; no chapel boss yet)

## Current numbers (tune freely)
- Renown: +3 per gargoyle/priest, +40 Imp Champion, +30 per cleared level, +50 for finishing the run.
- Unlock Renown minimums: Smite/Renewal/Ember Heart 0, Pilgrim's Flask 30, Radiance 40,
  Vigil Censer 60, Aegis 80, Thornwood Charm (Druid) 100.
- Health carries between levels; Faith refills.

## Next candidates
- Remaining 7 prayers; weapons beyond the Scepter (Mace, Censer, Holy Water, Bell, Sunstaff)

## Procedural Levels (step 5, agreed direction)
### Run shape: a path of known and generated zones
- **Known zones** (Graveyard, Chapel, ...) have fixed hand-built layouts players can learn;
  enemy mix and reliquary contents still vary per run.
- **Generated zones** are built fresh from the run seed, using themes and hand-made room templates.
- **Path choice** at the character screen: 2-3 path cards, each with
  zone name (known) or theme + **omen** flavor text (generated), a danger rating,
  reward hints (reliquary count, Renown multiplier, "a champion stirs"). Hints, not exact facts.
  Riskier paths pay more.

### Generator (inside a generated zone)
1. Seeded RNG (seed stored with the run so Continue rebuilds the same level).
2. Plan a graph: start, then 4-7 rooms, then objective rooms, then exit, plus optional side branches
   (reliquary rooms).
3. Place room templates matching node tags + zone theme without overlap.
4. Carve connecting corridors between doorway sockets (steps, crawlspaces, ledges allowed).
5. Decorate per theme (textures, props, lights, sky/indoor).
6. Populate from spawn markers with a danger budget that grows with depth.
7. Validate: flood-fill with player movement rules; objective, reliquaries and exit must be
   reachable, otherwise reroll.
- Objectives are data: cleanse N shrines, slay all, find the key, survive an ambush.
- Room templates are ASCII files in `data/rooms/` with a legend (walls, floors, heights, props,
  spawn markers, reliquary spots, doorway sockets). Known zones may also be authored this way.

### Bosses: who vs. trigger vs. reward
Boss definitions (stats, attacks) are separate from **encounters** (trigger, place, reward):
| Role | Trigger | Reward |
|---|---|---|
| Gatekeeper | completing the objective | exit opens |
| Guardian | optional, sealed behind a door or ward | guaranteed unlock roll or upgrade |
| Trap | player action: cursed coffin, lifting an altar relic, ringing a bell | big Renown or rare reliquary |
| Hunter (idea) | lingering too long | none, it punishes dawdling |
Both known and generated zones can have bosses in any role.

### Seeds
- Every run has a seed, shown on pause and character screens; New Run -> Enter Seed.
- Seed drives layouts, path offers and enemy placement.
- **Daily run**: seed from the date, one attempt per profile per day, best daily Renown kept.
- Reliquary contents depend on each profile's unlocks, so a seed differs slightly per profile.
  Daily runs use a fixed loadout (see Decided).

### Decided
- Path cards: **variable**, 2-3 depending on the junction (some forks may offer just one onward path).
- Run length: **5-6 zones** for now (e.g. Graveyard -> ? -> Chapel -> ? -> ? -> final boss).
- Daily runs use the **same fixed loadout for everyone**, which may include things the player hasn't
  unlocked, so it doubles as a preview of locked content. Using an item in a daily run does **not**
  unlock it; daily runs still earn Renown, and reliquaries still roll for the profile.

### Build order
5a. ~~Seeds in runs; room template loader; convert a crypt interior to a template.~~ (done: 11 templates in src/room_templates.hpp)
5b. ~~Generator + validation + first generated theme: **the Catacombs**.~~ (done: run order Graveyard -> Catacombs -> Chapel)
5c. Path choice screen with danger/reward hints.
5d. Boss encounter system (gatekeeper / guardian / trap) + one trap encounter.
5e. Seed entry and daily runs.

## Chapel Boss: Our Lady Abbess / The Abcess (built)
- **Trigger**: gatekeeper. When the fallen priests are at rest she appears at the altar; killing her
  second form opens the portal.
- **Phase 1, Our Lady Abbess**: a beautiful, sultry priestess (tasteful dark-fantasy art): pale skin,
  dark hair, crimson-and-black gown, tall gold staff. HP 24. Attacks: **staff strikes** (physical) and
  **curses** (she picks one of Silence / Frailty / Rot).
- **Morph**: on "death" she collapses and rises as a gooey, rotting corpse (about 2 s, invulnerable). Her name
  becomes **The Abcess**.
- **Phase 2, The Abcess**: 3x health (72), 2x damage. Attacks: **hellfire from her hands** (applies Burn)
  and **poison breath** (a cone, applies Poison).

## Status Effects (built)
- **Burn**: damage over time to Health.
- **Poison**: drains **Stamina** and stops it regenerating.
- **Curses**: **Silence** (prayers sealed), **Frailty** (take +50% damage), **Rot** (healing blocked).
- **Purify** (new prayer, one of the 12): cleanses Burn, Poison and curses; castable even while Silenced.

## Stamina (third bar, built)
- The player **runs by default**. **Sprint** (Shift) drains stamina; **walking** (hold Alt) is a choice.
- Jumping costs stamina (later: dodges, heavy weapon swings).
- At 0 stamina you are **exhausted**: forced to walk (normal walk speed, not slower) and can't sprint or
  jump until stamina recovers.
- Poison drains stamina and blocks its regeneration.

## Weapons, Upgrades & Boss Drops
- **Scepter of Dawn** (always carried) is a close-combat weapon: full damage within ~4 m, fading to ~25%
  by 16 m; the bolt fizzles at 18 m and visibly dims as it travels.
- **Upgrades** (per run): the scepter has tiers I-III. Each tier adds damage (x1.35, x1.7) and +3 m of
  full-power range. Upgrades come from **Dawnstones**.
- **Boss drops** are chance rolls on the kill, appearing as a glowing pickup where the boss fell:
  - Imp Champion: 50% **Dawnstone** (scepter upgrade for this run).
  - Our Lady Abbess: 50% **Staff of the Abbess**. Picking it up equips it immediately and unlocks
    it for the profile, so it can be drafted in later runs.
- **Staff of the Abbess**: a lightning bolt that hits the aimed target and chains to 2 more nearby
  enemies (3 total) for half the scepter's close-range damage each; no fall-off; slower fire rate.
- Mouse wheel / R switch weapons (Q/E select prayers). The loadout draft offers a weapon pick once
  the profile has unlocked weapons beyond the scepter.
- Drop chances and tier numbers are tuning constants.

## Classes
Every class has Health + Stamina plus **one class resource**, a starting weapon, 12 unlockable
abilities and class items. Levels and bosses are shared. Unlocks belong to the profile.

| Class | Role | Resource | Starting weapon | Signature |
|---|---|---|---|---|
| Priest (built) | healer / holy caster | **Faith**: regenerates | Scepter of Dawn (close range) | prayers |
| Paladin (built, first pass) | tank / melee | **Zeal**: builds by hitting and blocking, spent on Oaths | sword + shield | block (right click), timed parry stuns; heavy armour (less damage taken, sprint costs more) |
| Druid (built, v1.0) | shapeshifter | **Thrive**: time-in-form meter (see Druid below) | Thornwood staff (thorn spread) | cycles seasonal forms, shifting at each form's Solstice |
| Bard | control / support | **Tempo**: attacking on the music's beat deals bonus damage and builds it | enchanted lute (sonic notes) | songs are sustained auras; sleep, confuse, fear enemies |

Ability lists (12 each, draft):
- **Paladin Oaths**: Shield Bash, Charge, Lay on Hands, Consecrate, Hammer of Faith, Avenger's Shield,
  Aura of Resolve, Righteous Fury, Bulwark, Judgment, Smite Evil, Martyrdom.
- **Druid Rites**: Entangling Roots, Thornwall, Barkskin, Regrowth, Swarm, Moonfire, Call Lightning
  (stronger under open sky), Summon Treant, Wild Growth (grows a bridge/platform), ... plus unlockable forms.
- **Bard Songs**: Ballad of Valor, Lullaby, Discord, Dirge, Song of Swiftness, Mockery, Echo,
  Cacophony, Requiem, Encore, Hymn of Rest, plus a finale.

### Decided
- **Unlocking classes**: find the class's **calling relic** in a reliquary once the profile has enough
  Renown: Paladin's Oathstone (~150), Druid's Thornwood Seed (~300, may replace the Thornwood Charm),
  Bard's Silver String (~450).
- **Shared abilities**: some abilities are shared between classes (e.g. Mend / Lay on Hands, Smite /
  Smite Evil). Tag every ability with class affinities so a future **Path of Exile-style cross-class
  skill tree** can let a class reach into a neighbour's abilities.
- **Build order**: Paladin (adds the melee/block/parry system, which also enables melee weapons for
  all classes) -> Druid (shapeshifting, per-form movement, the outdoor/near-plants check) -> Bard
  (beat clock, song auras, sleep/confuse/fear AI states).

### Open
- Which abilities are shared, and how the skill tree is laid out **(open)**.

## Druid: The Turning of the Seasons

Version 1.0 includes the four starting forms, Thornwood staff, Roots and Regrowth,
four draftable Rites, and five cadence items. Each season starts with its own
form. The loadout can draft two additional Rites and one item.
- **Neutral (human) form**: no Thrive. Can cast **every Rite at reduced power** (~60%), plus a small set
  of native base Rites at full power. It's the safe in-between state.
- **Season slots**: Spring, Summer, Autumn, Winter. Each slot holds **one form** chosen from the forms
  the profile has unlocked for that season (forms are unlockables, drafted into the loadout), so the
  system isn't limited to four animals. Starting examples: Summer = Wolf, Autumn = Raven, Winter = Bear,
  Spring = Hart (a stag with a healing aura). Future unlockable alternatives for loadout drafting: Panther (Summer), Owl (Autumn),
  Elk (Winter), Treant (Spring), ...
- **Thrive**: a meter for the current form. It fills over time and faster when acting in character
  (Wolf: sprinting/hitting; Raven: airborne; Bear: taking hits; Hart: healing/casting).
  Stages: **Sprout** (0-8 s) -> **Bloom** (8-16 s) -> **Solstice** (16-22 s, peak window) -> **Wane**
  (weakens the longer you stay). Shift cooldown 1.5 s.
- **The Turning**: shifting out at or after Solstice releases a burst themed on the form left (Bear:
  shield, Wolf: speed surge, Hart: heal, Raven: gust). Shifting early forfeits it and the new form starts
  from Sprout.
- **Rites run on cooldowns**, not a mana pool. Each Rite has a home form where it's at full power and
  scales with Thrive. Cooldown modifiers will come later from skills and items.
- **Cadence modifiers** (unlockables): Deep Roots (Bear Solstice x2), Endless Summer (Wolf wanes slowly),
  Evergreen (a form never wanes, lower peak), Quickening (reach Solstice faster), Turning Storm
  (Turning bursts x2).
- **Future iteration: a seasonal capacitor**. Each successful Turning (more for varied seasons) stores charge
  in the Druid, released on demand for a big effect. This replaces the "Wheel of the Year" idea.

## Realms (where a run is launched)
Each realm is a self-contained run: known zones (learnable) with generated zones between them, its own
enemies, a signature status effect, guardian/trap bosses, and a final boss. Run length per realm will
grow from 3 zones to 5-6 with path choices. Realm select comes after class select and loadout.

| # | Realm | Premise | Setting |
|---|---|---|---|
| 1 | **Thrund Shire** (built) | A bastion of faith, now overshadowed by an evil presence | graveyard, catacombs, boarded chapel |
| 2 | **Rosewood Reserve** | The tree-folk's forest is invaded by Stone Spiders that petrify the trees and drink the people's lifeblood | living forest, canopy villages |
| 3 | **Dwyre Mines** | The empire's productive heart has stopped sending crystals; no one knows why | mines, crystal caverns, company town |
| 4 | **The Capitol** | Beggars, harlots and orphans are vanishing, and the city watch doesn't care | night streets, sewers, manors |
| 5 | **Farmlands of Amaranth** | Poisoned food ships from the farms: betrayal, or something darker? | fields, barns, windmills, granaries |
| 6 | **Desert of Glimmer** | A deep rumbling, and ever more orcs and goblins slinking into the empire | glass dunes, oasis, buried ruins |

### First-pass content (proposals)
- **Thrund Shire**: Graveyard (known) -> Catacombs (generated) -> Boarded Chapel (known).
  Gargoyles, imps, fallen priests. Bosses: Imp Champion, Our Lady Abbess / the Abcess. Status: curses.
- **Rosewood Reserve**: Canopy Village (known; rope bridges and platforms) -> Petrified Grove (generated,
  outdoor) -> The Weeping Heartwood (known; a vast hollow tree). Enemies: stone spider swarmers, web
  spitters, brood mothers, petrified tree-folk. New status **Petrify** (stacking slow, then stunned
  "stoned"; Purify cures). Boss: **the Stone Matriarch**, a spider queen. Trap: disturbing egg sacs.
  Druid home turf.
- **Dwyre Mines**: the Company Town (known) -> the Deep Shafts (generated; rails, minecarts, chasms) ->
  the Singing Geode (known). Enemies: Shardbound miners (crystal-possessed), crystal golems, cave bats.
  New status **Shardbleed** (bleeding that worsens while sprinting). Boss: **the Overseer**, a foreman
  fused with a living crystal. Mystery: the miners dug into something that sings.
- **The Capitol**: the Lower Ward (known; alleys and rooftops) -> the Sewers (generated) -> the
  Magistrate's Manor (known). Enemies: corrupt watchmen, cultists, flesh-stitched abominations made from
  the vanished. New status **Bleed** or **Charm** (enemies make you walk toward them). Boss: **the Pale
  Magistrate**, the watch's master, a vampire. Mystery: the city's forgotten are being harvested.
- **Farmlands of Amaranth**: Amaranth Village (known; a harvest festival gone wrong) -> the Blighted Fields
  (generated, outdoor) -> the Great Granary (known). Enemies: animated scarecrows, blighted farmers,
  locust swarms, rat-kin. Status: heavy **Poison** and a new **Blight** (max health shrinks until
  purified). Boss: **the Harvest Mother**, a fungal god rooted in the soil. Mystery: the farmers aren't
  traitors; the land itself is infected.
- **Desert of Glimmer**: Glimmer Oasis (known) -> the Glass Dunes (generated, outdoor; sandstorms) ->
  the Sunken Colossus (known; a buried titan's ruins). Enemies: orc brutes, goblin bombers, sand
  elementals. Status: **Heatstroke** (stamina drains under the open sun, shade restores it). Boss:
  **the Rumbler**, a colossal worm. Twist: the orcs and goblins are refugees fleeing it too; some
  might even help you.
- **Overarching thread (idea)**: the same evil presence touches every realm (the Abbess's curses, the
  singing crystal, the fungal god...). Clearing all six could reveal a seventh, final realm: its source.

### Open
- How realms unlock: all available, by Renown, or each cleared realm revealing the next? **(open)**
- Which realm to build next (Rosewood suits the Druid; Dwyre reuses indoor tech). **(open)**
