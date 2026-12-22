# Dungeon: ideas to make it spicier

These are design notes only. Nothing here is built yet. Every idea starts from what is already in `demo/` and is checked against the Chromebook budget: the game runs at 60 fps there with only a few ms to spare.

## What the game has today (the building blocks)

- **Flow.** There are four campaigns in `gamestate.wren`:
  - main: Great Hall, Crypt, Bone Sanctum.
  - vaults: Ossuary, Cinder Galleries, Hollow Throne. You reach them through the `SecretWall` in the Crypt.
  - deep: Breach, Spike Galleries, Heart of the Deep, where the Warden waits.
  - training: one room per hero.

  The Bone Aerie (the Unchained) sits between main and deep. `Waves` adds skeletons on looped story runs (`GameState.loop` 0..2). On the victory screen, `playAgainDare` dares you into the next loop.
- **Interactables** (`interactables.wren`, `deep.wren`): `Chest` (coins, and sometimes a potion), `Lever` → `Gate` (linked by name, as in `Lever:GateA`), `Seal` (step on every seal to open a gate), `SecretWall`, `Exit` / `Exit:clear` / `Exit:vaults`, `SpikeTrap` (phase, period and damage; it hurts skeletons too), `Lantern` with `gloom` in the Deep, `LavaGlow` (only a look: the lava pits are blocked off, not dangerous), and `Merchant` (Vesper).
- **Enemies.** Minion, Rogue (strikes, then backs off into the dark), Warrior (armoured, slow), Mage (keeps its distance and throws spells that the heroes can knock back). Two bosses: the Captive, who becomes the Demigod (it punishes bursts of damage with a wave of the dead), and the Warden (shield in front, charges that stun it when it hits a wall, a slam that leaves it open, calls the garrison).
- **Heroes.** Barbarian (four-hit combo, block that reflects spells), Archer (heavy bolts, roll), Wizard (every fourth bolt bursts, force field), Highlander (wide swings, whirlwind, untouchable for a moment after each hit).
- **The shop** (`shop.wren`): Potion 12, Mend 15, Vigor ×3 (30/55/90, +20 max health), Whetstone ×3 (35/65/100, +15% might each), Second Wind 70 (carry one). Upgrades last for the run and reset to the level's start on a retry.
- **Unused or barely used assets.**
  - Kit pieces: `floor_tile_big_spikes` (only the spike trap uses it), grate tiles (`floor_tile_grate_open`, `floor_tile_extralarge_grates_open`), `barrel_small`/`barrel_large`/`keg` (the `barrel_hit.ogg` sound is loaded in `Sfx` but nothing plays it), `key`/`keyring`/`keyring_hanging`, `chest_gold`, coin stacks, `smokebomb`, `spellbook_open`, `wand`, `dagger`, `shield_spikes`, `quiver`/`arrow_bundle`, `mug_full`, `plate_food_*`, `bed_*`, `table_*_broken`, `rubble_*`, `wall_*_scaffold`.
  - Characters: the Knight, Rogue and RogueHooded characters (Vesper uses one of the rogues).
  - Sounds: `gate_close.ogg`, the `whoosh_*` set, `MerchantManala_Ambient.ogg`.

Cost rule used throughout: logic per frame stays O(enemies) like today's `SpikeTrap`, no new lights (the shadows use up to four), and particles go through `Fx` (scaled by the Particles setting). Anything that adds skeletons is capped near what the Heart or a loop-2 level already runs.

---

## 1. New levels and areas

### 1.1 The Larder (a fourth vault, or a side room off the Great Hall)
**Pitch:** A ransacked feast hall: tables piled with food, kegs, and barrels that burst into coins or skeletons.
- **Why it's fun:** It is the first level where you break the furniture. It is a breather between fights, with a gamble in every barrel (see 2.1). A Vesper "tab" event fits here (see 4.6).
- **Reuses:** `table_long_tablecloth_decorated_A`, `plate_food_*`, `mug_full`, `keg_decorated`, barrels, `chair`/`stool`, `barrel_hit.ogg`, `Pickup.burst`, and the Minion, which can crawl out of a barrel.
- **New:** the `Barrel` breakable (2.1) and one levelgen layout.
- **Where:** an optional side room behind a second `SecretWall` in the Great Hall, giving a gold head start on looped runs.
- **Effort:** medium. Most of it is the breakable; the room is levelgen work.

### 1.2 The Drowned Cistern (Deep II½, or a vault)
**Pitch:** A flooded under-crypt where the grates open and close. When a grate is open you can't walk on it, and neither can the dead.
- **Why it's fun:** The level changes shape on a timer and a lever, so routes open and close. You can knock skeletons into the open grates for instant kills.
- **Reuses:** `floor_tile_grate`/`floor_tile_grate_open` and the `extralarge` grate pair, the Lever→Gate naming scheme, `gate_open`/`gate_close.ogg`, and the `gloom` of the Deep.
- **New:** a `Grate` object (2.3) that swaps its mesh and turns its collider on or off.
- **Where:** a new second level of the Deep (the Deep would become four levels), or Vault IV.
- **Effort:** medium.

### 1.3 The Armoury of the Fallen
**Pitch:** A barracks of broken racks and banners, guarded by *Knight revenants*: the unused Knight model with the Dissolve shader tinted ghostly.
- **Why it's fun:** It is the first human-shaped enemy, a "what happened to the last heroes" story beat, and it drops gear (see 3.x relics).
- **Reuses:** the Knight character and the KayKit rig animations the heroes use, `sword_shield_broken`, `shield_badge`, banners, `wall_shelves`, `weapon racks` made from `sword_shield` props, and `SkeletonMelee` logic with a block window like the Warden's shield.
- **New:** a `Revenant` class (a SkeletonMelee subclass with a frontal guard), a dissolve tint, and one scene.
- **Where:** Vault IV, or the reward room behind a dare (4.3).
- **Effort:** large. The rig retargeting for the Knight needs checking; if it shares the heroes' animation set, this drops to medium.

### 1.4 The Gauntlet Run (loop runs: a corridor sprint)
**Pitch:** A long, narrow hall where spike rows sweep in waves, the dead come from both ends, and a gate closes behind you.
- **Why it's fun:** Pure movement and timing, a contrast to the arena levels. It is a showcase for `SpikeTrap.phase`.
- **Reuses:** `SpikeTrap` (phase stagger), `Gate` (run in reverse, see 2.4), wall and pillar pieces, and the `Waves.spotNear` spawning.
- **New:** a closing-gate trigger, and spawn points that feed in skeletons over time (2.8).
- **Where:** slotted in as a bonus level between Crypt and Sanctum on loop 2+ only, so looped runs get a new level instead of only more skeletons.
- **Effort:** small to medium. It is mostly a layout.

### 1.5 Vesper's Back Room (a hub between campaigns)
**Pitch:** A small, lit, safe room with Vesper, a tavern table, and a board of dares and bounties. It is the doorway into the Vaults and the Deep.
- **Why it's fun:** It gives the game a home, a place to read your progress (runs won, heroes won) and to pick modifiers.
- **Reuses:** `MerchantManala_Ambient.ogg` (the shop music), `bed_decorated`, `table_*`, candles, banners, `Merchant`, and `Exit:<campaign>` routing like `Exit:vaults`.
- **New:** a bounty board interactable (4.2), and an Exit target for each campaign.
- **Effort:** medium.

### 1.6 Bone Aerie, second visit (the Unchained rematch)
**Pitch:** After the true ending, the aerie with its floor crumbling: tiles fall away during the fight.
- **Why it's fun:** It reuses the best boss fight with new pressure, and it gives a reason to go back after the true end.
- **Reuses:** `aerie.scene`, `Demigod`, the `Gate` sink animation (a falling floor tile is just a gate that drops), and `Fx.bigDust`.
- **New:** a `CrumbleTile` object (the gate drop on a timer, with a warning shake), plus an Aerie+ entry in the campaigns.
- **Effort:** medium.

---

## 2. Level ingredients (mix into new and existing levels)

### 2.1 Breakable barrels and kegs
**Pitch:** Smash barrels for coins, a potion, nothing, or a minion that pops out.
- **Why it's fun:** Gold at a moment's whim, and a risk in every barrel on loop runs. The Highlander's whirlwind finally has something to wreck.
- **Reuses:** the barrel models, `barrel_hit.ogg` (already registered as `Sfx "barrel"`), `Pickup.burst`, the hero hit paths (they already call `getHit` on targets), and `Fx.dust`/`sparks`.
- **New:** a `Barrel` object with `getHit` and a health of 1. It registers so hero swings and bolts find it, like an enemy without AI. Table entry: 60% coins (1-3), 10% potion, 15% nothing, 15% minion (loop ≥1 only).
- **Cost:** none while idle. No update logic needed beyond the hit.
- **Effort:** small. Check how heroes collect targets (`GameState.enemies`); the barrel may need to join that list with `isBoss` false and AI off.

### 2.2 Lava that bites (fire grates)
**Pitch:** Floor vents next to the lava pits that belch fire on a cycle, a SpikeTrap that burns.
- **Why it's fun:** The lava in Sanctum, Cinders, Breach and Heart becomes a threat instead of a backdrop.
- **Reuses:** all of `SpikeTrap`'s timing (warn → strike → hold), `Fx.flame`/`ember`, `floor_tile_grate`, and `LavaGlow`'s embers.
- **New:** a `FireVent` subclass: no mesh movement, a flame column from `Fx`, the same `stab` code. A *burn* option deals a little damage per second for 2 s.
- **Cost:** the same as SpikeTrap, plus particles (scaled by the setting).
- **Effort:** small.

### 2.3 Grates and pits (knock-off kills)
**Pitch:** Open grates are holes. Skeletons knocked or lured onto them fall and are gone; so are you.
- **Why it's fun:** Positioning matters for every hero. The Archer's knockback and the Barbarian's stab finisher get a second job.
- **Reuses:** grate tile pairs, the Lever→Gate links (a lever opens or closes grates), and the death dissolve.
- **New:** a `Grate` object: the open/closed mesh swap and a fall check (a flat distance test, like `Seal`). Falling plays a quick sink plus `Fx.death`. The hero takes 25 damage and respawns at the grate's edge instead of dying outright.
- **Effort:** medium. The fall handling for heroes, with a soft respawn, is the fiddly part.

### 2.4 Ambush gates (doors that close behind you)
**Pitch:** Step into a room and the gates slam shut. Clear the room to get out.
- **Why it's fun:** A classic arena beat with a sense of being trapped, cheaply made.
- **Reuses:** `Gate` (add a `close()`, which is the sink animation in reverse), `gate_close.ogg` (unused), the `Seal` trigger area, and the `Exit:clear` check for "everything dead".
- **New:** an `Ambush` trigger. Its name links to the gates and to the skeletons it wakes ("Ambush:RoomB"). It counts the enemies registered to it.
- **Effort:** small.

### 2.5 Keys and locked chests
**Pitch:** A gold chest (`chest_gold`) that needs a key held by a skeleton. Kill the right one: it glows.
- **Why it's fun:** A target priority in a crowd, and a jackpot worth chasing.
- **Reuses:** `chest_gold`, `key`, `keyring_hanging` (for showing the key on a wall), the `Chest` lid logic, `Pickup` (a third kind: "key"), and the enemy `highlight`.
- **New:** a `key` pickup kind, a `LockedChest` (a Chest subclass whose `canInteract` needs the key), and a "keybearer" flag on a skeleton.
- **Loot:** 15-25 coins plus a potion, or a relic (3.6).
- **Effort:** small.

### 2.6 Pressure plates and dart walls
**Pitch:** Hidden plates fire bolts across a corridor. They are just as happy to hit skeletons.
- **Why it's fun:** Trap-luring like the spike galleries, but aimed. It rewards watching the floor.
- **Reuses:** `Seal`'s step check, `Projectile` (the Archer's `Bolt.gameobject`, fired from a wall), `crossbow.ogg`, and `floor_tile_small_decorated` as the plate.
- **New:** a `DartTrap` (a plate plus a muzzle point, re-armed after 2 s). The plate triggers for enemies too.
- **Effort:** small to medium. Check that `Projectile` can have no owner, or the world as owner.

### 2.7 Candle wards (light puzzle for the Deep)
**Pitch:** Light the brazier-candles with your lantern to hold back the gloom and the rogues; once lit they stay lit.
- **Why it's fun:** In the Deep, building safe zones as you go is satisfying, and it gives the Rogue's "falls back into the dark" a counter.
- **Reuses:** `candle_triple`/`candle_lit` swaps, `Lantern`, the `gloom`, `Seal`-style lighting with `Fx.glow`, and `button.ogg`.
- **New:** a `Ward` interactable. Lighting one swaps its mesh to lit. Rogues avoid ward radii (one distance check in the rogue's retreat). There is no real light per candle (budget): the circle of light is a highlight and glow particles, or one shared light at most.
- **Effort:** medium.

### 2.8 Bone piles (respawners)
**Pitch:** Heaps of bones that rebuild a minion every 8 s until you smash the heap.
- **Why it's fun:** A target to prioritise, a "kill the spawner" rhythm that suits loop runs and the Gauntlet Run (1.4).
- **Reuses:** `rubble_half` tinted bone-white, or a slumped `SkeletonMinion` pose, `bones_*.ogg`, `Fx.dust`, and the `Waves.spotNear` spawn.
- **New:** a `BonePile` with health (and `getHit`), capped at two live minions per pile.
- **Effort:** small.

### 2.9 Enemy variants (tints, props and one tweak each)
These are cheap because each one is the same class with different tunables, a highlight tint and a prop swap.
- **Shieldbearer warrior** (`shield_spikes`): hits from the front glance off, like the Warden. You have to flank it. *Small.*
- **Bomber rogue** (`smokebomb` prop): throws a smoke puff that hides it, and the hero's aim reticle dims inside the cloud. Use it sparingly. *Small to medium.*
- **Necromancer mage** (`spellbook_open`): instead of shooting, it raises a fallen minion every 10 s. Kill it first. *Small.* It reuses the Demigod's summon code path.
- **Archer skeleton** (`crossbow_1handed`, a `Bolt` projectile): a Mage-style kiter with a slow, heavy, *non-reflectable* shot. The Barbarian has to dodge rather than block. *Small.*
- **Gilded skeleton** (gold highlight, a coin stack on its back): a rare spawn that runs *away*. It drops 30 coins if you catch it in 12 s. *Small.* Very fun per effort.
- **Elite affix** (loop 2+): one random skeleton per level gets a coloured outline and one trait: *Hasted* (+40% speed), *Vampiric* (heals on hit), *Splitting* (two minions on death) or *Warded* (immune until its guard breaks after 3 hits). *Medium* for all four.

### 2.10 Environmental: collapsing ceiling (rubble drops)
**Pitch:** In the Breach and the Heart, rubble falls after a shadow appears on the floor.
- **Why it's fun:** Ambient danger that makes standing still risky, and the Warden's charge can bring rubble down.
- **Reuses:** `rubble_large`, `Fx.bigDust`/`shake`, and the `SpikeTrap` warn→strike timing.
- **New:** a `Rockfall` object: a shadow decal (a flat dark quad, no light), a fall, damage, then the rubble lingers as an obstacle for 6 s.
- **Effort:** small to medium.

---

## 3. New items for Vesper's shop

Current economy: a level gives roughly 30-70 coins from chests and kills (coin = 5). The upgrade lines total 175 (Vigor) and 200 (Whetstone). Prices below sit in that band. Rule: each item should be a *choice* against Whetstone and Vigor, not a strict upgrade.

| Item | What it does | Price | Balance and interactions |
|---|---|---|---|
| **Iron Rind** (armour) | Takes 10% off every hit taken, ×2 stacks. | 40 / 80 | It is the defensive twin of Whetstone. Apply it in `Player.getHit` before Second Wind. Spike and fire damage count. It stacks multiplicatively with the Barbarian's block (a blocked hit already takes 0). |
| **Lantern Oil** | In the Deep, the lantern reach is +40% and the gloom is lighter. | 25 | It only appears in Deep stock. It counters Rogue ambushes. It is a change to `gloom` and the lantern intensity only, with no extra light, so it costs nothing on the GPU. |
| **Bone Charm** | +1 coin from every kill (with the 5-coin value: ~+20% gold). | 45 | An economy item: it pays off over 2-3 levels, a gamble on a long run. Don't sell it on a campaign's last level. It interacts with the Gilded skeleton and with barrels. |
| **Bloodletter's Edge** | Every 4th landed hit heals 3. | 60 | It ties into the existing combo counter (`Player` counts landed hits). It suits the Wizard (every 4th bolt) and the Highlander's crowd hits; cap it at 1 heal per 0.5 s so whirlwinds don't trivialise it. |
| **Fury Draught** (consumable) | For 8 s: +50% damage and +20% speed. Drunk from the belt (a second key, or replacing a potion slot). | 20 | It is risky against the Demigod: bursting it too fast summons more dead, which is a nice trap for players who know it. It stacks additively with Whetstone (might 1.45 → 1.95). |
| **Smoke Bomb** (consumable) | Throw: every enemy in 5 m loses track of you for 3 s (target = null). | 18 | Uses the `smokebomb` prop and the `whoosh` sounds. An escape tool; Rogues and Mages go back to their idle state. No effect on bosses. |
| **Vesper's Map** | Shows chests and the secret wall on the HUD as faint arrows for the rest of the run. | 30 | It sells the Vaults secret to people who missed it. Its blurb is a hint: *"Some walls in the crypt are... loose."* Sell it only in the Crypt and earlier. |
| **Spiked Buckler** (Barbarian only) | A block reflects 10 damage onto melee attackers. | 50 | A hero-specific stock line. Others: **Fletcher's Quiver** (Archer: bolts pierce one extra enemy), **Focus Crystal** (Wizard: the burst comes every 3rd bolt instead of the 4th), **Old Tartan** (Highlander: the untouchable window lasts 50% longer). One per hero gives each run some identity. |
| **Debt** | Vesper loans you 50 now and takes 75 from the next gold you find. | +50 | A spicy option for the Heart ("Spend your gold before you go in"). The HUD shows the debt in red. If you die in debt, the retry restores the level-start gold as usual, so there is no softlock. |
| **Second Wind** (change) | Allow carrying 2, at 70 then 110. | — | A small tweak that matters on loop 2, which is noticeably harsher. |

Implementation is cheap for all of these. `Shop.items`, `price`, `blurb`, `reason` and `buy` are a table, and `GameState.markLevelStart`/`restoreLevelStart` need each new counter added. Stock that varies by level or hero means `Shop.items` becomes a getter that filters on `GameState.campaign`, `level` and `hero`. **Effort:** small each, medium for the hero-specific line together.

---

## 4. Run modifiers, dares, secrets and events

### 4.1 Dares (opt-in modifiers with a payoff)
**Pitch:** At the start of a run, pick dares that make it harder. Each pays gold up front or a reward at the end.
- **Dares:**
  - *Glass Bones* (half max health, +60 gold)
  - *No Potions* (no belt, +40)
  - *Torchless* (the gloom on every level, not only the Deep)
  - *Swarm* (play at loop 2 extras whatever your loop)
  - *Iron Will* (no shop)
  - *Unseen* (enemy health bars hidden)
- **Why it's fun:** It turns the existing victory-screen dare into a system, gives replay value after the true ending, and the rules are already parameters (`gloom`, `Waves.extras`, `maxHealth`, `potions`).
- **Reuses:** the start-screen card UI (`drawSelect`/`askItems`), `Data.declareInt` for a "dares beaten" bitmask like Heroes Won, and the victory screen.
- **New:** a dare picker screen and a flag check in about six places.
- **Effort:** medium. The checks are small; the picker UI is most of it.

### 4.2 Bounties (Vesper's board)
**Pitch:** Each run Vesper posts one bounty, such as "Kill 3 skeletons with spikes", "Finish the Crypt without drinking", or "Reflect 5 spells". Pays 50-80 gold.
- **Why it's fun:** It nudges players into the mechanics they ignore (trap kills, reflects), for gold you spend at once.
- **Reuses:** the toast system, the `Merchant` (the bounty shown at the top of the shop panel), and existing events: `getHit` calls from `SpikeTrap`, spells reflected in `heroes.wren`, the potion drink.
- **New:** a small `Bounty` tracker with about six bounty types, each a counter bumped from an existing call site.
- **Effort:** small to medium.

### 4.3 The Gilded Door (a secret that needs a dare)
**Pitch:** A second secret wall in the Sanctum only shows its dust on a run with a dare active, and leads to the Armoury (1.3) or a treasure room.
- **Why it's fun:** It rewards players who opt into pain, and gives the dares a reason beyond bragging.
- **Reuses:** `SecretWall` (only its `canInteract` and dust gated) and `Exit:<target>`.
- **Effort:** small (once dares exist).

### 4.4 Cursed chests (mimic-lite)
**Pitch:** On loop 1+, one chest per level is cursed: it opens into a ring of rising minions, but pays double.
- **Why it's fun:** Every chest is suspense; you learn to spot the tell (a faint violet shimmer like an unlit `Seal`).
- **Reuses:** `Chest`, `Seal`'s violet highlight, the `Waves` spawn, and `Fx.dust`.
- **New:** a cursed flag picked at level start, and the burst-spawn.
- **Effort:** small.

### 4.5 Blood Moon (a random event on loop runs)
**Pitch:** A 1-in-5 chance a level starts under a "blood moon": red-tinted light, +50% enemies, and every kill drops double coins.
- **Why it's fun:** Surprise and risk/reward with no new art; the omen toast lands like `Waves.omen`.
- **Reuses:** the light colour (one value), `Waves.extras`, the skeleton `coins` property, and `Director.toast`.
- **Cost:** keep enemy counts at or below loop 2 so the Chromebook budget holds.
- **Effort:** small.

### 4.6 Vesper events
**Pitch:** Vesper sometimes shows up somewhere odd: mid-level, behind bars ("buy my way out: 40 gold, I'll owe you"), or running a "mystery box" (pay 25 for a random item, sometimes better than its price, sometimes a dud potion).
- **Why it's fun:** It gives the trader a personality, and the gambling is fun with run-only gold.
- **Reuses:** `Merchant`, the `greet`/`cheer`/`hand` animations, `Gate` (the bars), and the shop UI.
- **New:** a "rescued" flag (next shop 20% off), and a mystery-box row in the shop.
- **Effort:** small to medium.

### 4.7 Speed and score layer
**Pitch:** A par time per level shown on the level card; beating it stamps a medal on the victory screen. Add a run score of kills, time, gold and combo best.
- **Why it's fun:** Very cheap replay hooks. `GameState.time` and the combo counter are already tracked.
- **Reuses:** the victory screen, `Data` for the bests, and the combo counter.
- **Effort:** small.

### 4.8 Hero swap mid-run (loop 2 twist)
**Pitch:** On the third loop, a fallen hero's gear lies in the Sanctum. Pick it up to swap heroes for the rest of the run, keeping your upgrades.
- **Why it's fun:** It mixes up a long run, and `GameState.spawnHero` already replaces the hero in place.
- **Reuses:** `spawnHero`, the gear .gameobjects (Claymore, Crossbow2H, Staff, Axe1H) laid on the floor as interactables.
- **Effort:** small.

---

## Top 5 for fun per effort

1. **Breakable barrels (2.1).** Small. It uses an asset and sound already in the build and adds gold, surprise and destruction to every level. It also feeds the Bone Charm, bounties and the Larder.
2. **Ambush gates (2.4) and Gilded skeletons (2.9).** Small each. Gates make tense arena moments out of existing rooms; the fleeing gold skeleton is a little chase in any level. Both need almost no new art.
3. **Shop expansion: Iron Rind, Fury Draught, Smoke Bomb, Bone Charm (3).** Small. It doubles the decisions at Vesper with table edits in `shop.wren`. Fury Draught against the Demigod's fury mechanic is a lovely trap for experienced players.
4. **Dares (4.1), with the Gilded Door (4.3) as their reward.** Medium. The modifiers are already parameters; this turns the victory-screen dare into the main replay system after the true ending.
5. **Fire vents (2.2).** Small. A `SpikeTrap` subclass that finally makes the lava levels dangerous, at the same per-frame cost as the spikes already in the Deep.

Runners-up: cursed chests (4.4), bounties (4.2), the Necromancer mage (2.9), and the Gauntlet Run level for loop 2 (1.4).

## Things to check before building

- Whether hero attacks find targets only through `GameState.enemies`. If so, barrels, bone piles and grate kills need to join that list, or the heroes need a second target list.
- Whether `Projectile` accepts no owner (for dart traps), and whether reflecting a spell with no caster is handled (it falls back to the nearest enemy today).
- The Knight's rig against the heroes' animation set, for the Revenants.
- Whether trap damage to enemies is meant to be scaled by `GameState.might`. `Enemy.getHit` multiplies all damage, so Whetstones also sharpen spikes. This could be a deliberate feature ("Whetstones sharpen everything you lure them onto") or worth splitting.
