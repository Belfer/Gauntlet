# Vesper's Hoard: the final campaign

Design plan for Gilded Sin's last campaign and its final boss. Nothing here is built yet. It is
written against the `networking` branch (1597d09), which has everything on `main` plus online
co-op, so every new piece is planned host-authoritative from the start.

## The pitch

Vesper, the merchant, has been in the Crypt, the Sanctum, the Aerie and the Deep, taking the
party's gold. She is the Gilded Sin. Every coin the heroes spent fed what they were fighting:
the risen dead were her guards, and the Warden kept her vault. After the true ending she picks
the Warden's gold off the floor and goes home. The last campaign follows her there: five zones,
no shop (she *is* the shop), ending in the hardest fight in the game.

The theme ties into the game's mechanics. Gold is the one resource every system already touches
(chests, the shop, bounties, dares, the Bone Charm, the Blood Moon, the Gilded skeleton), so a
boss made of gold uses everything the player already knows.

## Where it sits in the game

```
Story loops 1-2 ─► Victory
Story loop 3+ ─► Bone Aerie ─► The Deep ─► True ending ─► unlocks Vesper's Hoard
                                                         │
Title: "Vesper's Hoard" ─► Hero select ─► Counting House ─► The Mint ─► Tithe Halls
                                          ─► Mirror Vault ─► Gilded Throne (Vesper) ─► The final ending
```

- **Unlock:** a new player-save flag, `Hoard Open` (`GameState.hoardOpen`), set when the Deep's
  last level is won (where `Director.completeLevel` sets `__trueEnd`). It doesn't use
  `demigodSlain`, because that is set on entering the Deep and not on finishing it.
- **The story beat:** on the true-ending victory screen, Vesper walks in and picks up the
  Warden's gold, and one line appears: *"Thank you for your custom."* Next to the run's stats, the
  screen then says that a new campaign is open.
- **Entry:** a title-menu item, "Vesper's Hoard", between New Run and Training, shown only once
  the campaign is open. It goes through hero select (co-op joining and dares included) and then
  loads the campaign's first level. Online, the host picks it, as the host does New Run today
  (`Director.follow_` already carries the state and path to clients).
- **Not chained onto the Deep:** a full run would be 3 + Aerie + 3 + 5 = 12 levels, too long for
  one sitting. The campaign is a run of its own that starts with a stake (below).
- **Counts as a won run:** add `"hoard"` to the `id == "main" || id == "deep"` check in
  `completeLevel`, so it marks heroes won and counts toward dares.

## Rules of the campaign

- **No merchant.** No `Merchant` is placed in these levels. Upgrades come from **strongboxes**
  (the `LockedChest` already on `networking`, opened with keys) that hold one shop item each:
  Whetstone, Iron Rind, Vigor, Second Wind, Fury Draught or Thunder Flask. They are rolled from
  the shop's own item table, so balance changes in `shop.wren` carry over.
- **The stake:** each member starts with 40 gold, 2 potions and one random strongbox item. The
  campaign is meant for heroes who have already won, but a fresh profile must still be able to
  finish it.
- **Greed.** Every coin a party member picks up in this campaign adds to `GameState.greed`, a
  run counter beside `gold`, reset by `resetRun` and restored with `markLevelStart`, like the
  rest of the purse. The HUD shows it as Vesper's ledger, a gold figure under the party panel.
  Greed doesn't go down when gold is spent, so taking gold always has a cost. It decides how hard
  phase 3 of the boss is (see the boss). The design rule: **gold is still useful (tithes, see
  below), but every coin you take, you will face again.**
- **Retries** restore the level start as today (`restoreLevelStart`), greed included.
- **Dares** apply as on any run. Iron Will (no trading) becomes "no strongboxes". Torchless
  stacks with phase 2's darkness, which is deliberately brutal and worth an achievement.

## The five zones

Each zone is an exam on mechanics the game has already taught, and it adds one new idea. They are
built with `MapBuilder` in `levelgen.py` like the other campaigns, from a new kit of gold props
that are already in the asset set (`chest_gold`, coin stacks, `keyring_hanging`, `shield_badge`,
banners).

### 1. The Counting House (HOARD I)
*Objective: "Find the keys to the vault doors". Warm torchlight; desks, ledgers, coin stacks.*
- **Teaches greed.** Coins lie everywhere, far more than in any level so far. The first coin
  picked up shows the ledger, with a toast: *"Vesper is counting."* Clever players start
  leaving coins on the floor.
- **Tests:** Lever → Gate routing, keys and strongboxes, and the Gilded skeleton (it runs off
  with gold; letting it go is now a valid choice).
- **Enemies:** minions, rogues, shieldbearers, and **Gilded Guards**: warriors in gold that drop
  extra coins. They are a new variant class, made by `write_variant_assets` like
  `SkeletonShieldbearer`, with a gold tint.

### 2. The Mint (HOARD II)
*Objective: "Shut down the three furnaces". The Cinder Galleries kit with gold instead of fire.*
- **New:** **molten gold vents**, a `FireVent` with gold particles and a gold flash, and the same
  per-frame cost. Rivers of molten gold block routes like the lava pits.
- **Tests:** mages behind the molten channels (block their spells back), timing on vent rows,
  and a lever puzzle: each furnace is a `Seal`-style target guarded by an ambush gate.

### 3. The Tithe Halls (HOARD III)
*Objective: "Pay or fight your way through". A long hall of gated rooms.*
- **New:** the **Tithe Gate**. Every door has a price (30-80 gold). Pay it, or pull the
  lever next to it, which shuts the door behind you and starts a horde wave (`Waves`) that
  opens it when cleared. A rich party buys its way through; a poor party fights for it. This
  is where the gold that greed taxes becomes worth having.
- **Co-op:** any member can pay from their own purse, and the prompt shows whose. Online, the
  interaction goes to the host like every `Interactable`, and the purses already sync.
- **Tests:** horde control, the Thunder Flask (it shines against waves), and the co-op leash.

### 4. The Mirror Vault (HOARD IV, mid-boss)
*Objective: "Break your reflection". A round chamber with gilded mirrors around the walls.*
- **The mid-boss: your Gilded Reflection.** A gold copy of the player's own hero that fights
  with the same moveset: the Barbarian's combo and block (it reflects your spells back), the
  Archer's rolls and bolts, the Wizard's bursting fourth bolt, and the Highlander's whirlwind.
  Each training room already teaches the counter to its hero.
- **Co-op:** one reflection per player, each with less health (total health × 1.4 across all
  reflections). A reflection hunts its own player first, so each player faces their own copy.
- **Online:** it is an `Enemy` run by the host. The client shows it like any puppet, using the
  hero's animation set (the reflections share the heroes' rig, so the clips already exist).
- **Fallback if this costs too much:** a single reflection of the first player's hero, or the
  zone turns into a gauntlet room. The campaign can ship without the mirror.

### 5. The Gilded Throne (FINAL, Vesper)
*Objective: "Close Vesper's ledger". A short approach hall, then the arena: a round treasury
floor, four pillars of coin stacks, a raised counter where she stands, and braziers on the walls.*

## The boss: Vesper, then the Gilded Sin

Two bosses in one fight (`vesper.wren`). Stage one is Vesper herself, the Merchant, with three
phases like every other boss. When her bar empties she doesn't die: she sinks into molten gold
and the Gilded Sin, a demon three times her size, climbs out of it with a bar of its own and
three more phases. The last of them is the hardest fight in the game, tuned so that most
parties lose it a few times.

**Health** is multiplied by `GameState.bossScale`, like every boss on `networking`: 1500 for the
Merchant and 3000 for the Gilded Sin, solo. Both can be tuned on `Vesper.gameobject`.

### Stage one: the Merchant
She is human-sized and fast, keeps a throw away from the heroes and circles them.
- **I, Her wares (100%-66%):** fans of gold coins that a blade or a shield turns back at her,
  and a lunge along a line she marks first. The lunge lifts 10 gold from a purse and spills it
  behind her. After three fans she is out of coin and open for a moment.
- **II, Lights out (66%-33%):** the hall goes dark. A hero can light one of the four braziers
  for 8 s, and while one burns she takes half again as much damage. She calls her molten grates
  ring by ring, and steps out of sight to come back behind the richest hero.
- **III, Settling the account (33%-0%):** the ledger closes. Every 150 greed on it buys her a
  Gilded Guard (four at most), what is left becomes a skin of gold (up to 40% less damage),
  each wall of gold she sends across the hall spends 75 more, and coins nobody takes slide back
  to her and heal her.

### The morph
About 4.5 s in which nothing hurts her. She falls, burns, and the demon rises out of the same
spot: it grows to its full size, throws back anyone standing close, and roars. Her guards burn
away with her. The ledger stays closed, and coins still slide to the demon.

### Stage two: the Gilded Sin
It floats, slow and huge, and only uses area attacks, each marked at least 0.6 s before it
lands:
- **Ring:** one to three rings of fire spreading out from it. Dodge through them.
- **Rain:** molten gold falls where circles mark the floor, aimed at where each hero is or is
  heading.
- **Nova:** waves of coins in every direction. A blade or a shield turns them back.
- **Sweep:** a beam of fire that turns round it. Dodge over it or stay ahead of it.
- **Pull:** everything is dragged toward it, then it slams the floor.
- **Grates:** its molten grates fire in rings, out from it or in toward it.

Its phases are **Awakening** (ring, rain and nova), **Hunger** (all six, two guards, and its body
burns anyone standing against it), and **Damnation** (+25% damage, shorter pauses, and it chains
two or three attacks).

**It learns.** Each attack has five versions with different numbers (how many rings and how
fast, how far ahead the rain is aimed, how wide the sweep...). Every time it attacks, it scores
that version: damage dealt to the heroes in the next few seconds, minus a quarter of the damage
it took. Untried versions are tried first. After that it uses the best one most of the time, and
the worst is replaced by a cross of the two best with a small random change. Which attack comes
next is a weighted draw: what has worked, times how well it suits what the heroes are doing
(bunched up or spread out, standing still, close or keeping away), with less weight on the one
it just used. A party that stands in melee range teaches it to ring; a party that kites teaches
it to aim its rain ahead of them. All the numbers stay inside bounds that keep every attack
readable.

### Retry
The throne is its own level. Dying anywhere in either stage retries the level from the state the
party walked in with: gold, potions, upgrades and greed (`GameState.markLevelStart`). The demon's
mind starts over with it.

### Animations
Vesper uses the RogueHooded rig. Stage one uses its stock clips. The Gilded Sin has six of its own
(hover, slam, sweep, roar, rise and cast), written by `tools/animgen.py demon` as JSON
`.animation` files. They are poses over the rig's own clips with bones turned about the
character's axes; `--preview` draws them as stick figures to check them.

### Fairness checklist
- Every attack is marked before it lands, and nothing kills from full health.
- A phase change doesn't save a checkpoint; a retry starts back at the throne with what the party
  came in with.
- Readable in the dark: her coins, markings and the demon's attacks glow.
- It doesn't punish the Archer or the Wizard: the Merchant has ranged openings (reflected coins,
  braziers, open after volleys), and the demon is a big, slow target.

## Online (networking branch)

Follow what the Warden does on `networking`:
- **Acts:** `netAct_(act, phase, stage, data)` with `#!rpc(replay = true)` so a client that joins late sees the
  current act. On clients, `puppetUpdate` handles only the visuals (fading out, carried props, the
  demon's size). The demon's attacks reach clients through `netHazard_`, which draws the same hazard
  there; only the host's hurts.
  `getHit` returns early on a puppet.
- **Spawns:** guards, reflections and summons through `Online.spawned(obj, file)`. Coins and
  molten shots go through `Online.shot`.
- **Gold:** the purses already sync (`Online.update`), and coins chase the hero the host picked.
  `greed` joins the purse sync. Stealing (Collect) runs on the host only.
- **Darkness and braziers:** the gloom override and each brazier's state use replay RPCs, like the
  Blood Moon's `Waves.moon_`.
- **Tithe Gates:** `interact` already goes through the host. Paying is checked there against the
  member's purse.
- **Retry and party wipe:** nothing new needed; the director's state is already sent through
  `follow_`.

## What's new, by file

| Piece | Where | Size |
|---|---|---|
| `"hoard"` campaign, `hoardOpen`, `greed` in the purse | `gamestate.wren` | small |
| Title item, true-end beat, victory line, won-run check | `director.wren` | small |
| Ledger HUD (greed) | `director.wren` | small |
| Strongbox loot from the shop table | `interactables.wren`, `shop.wren` | small |
| Gilded Guard variant | `levelgen.py` (`write_variant_assets`) | small |
| Molten gold vent | `deep.wren` (FireVent subclass), `fx.wren` | small |
| Tithe Gate | `interactables.wren` | medium |
| Vesper and the Gilded Sin (two stages, online) | new `vesper.wren`, `levelgen.py` anims | large |
| The Gilded Sin's animations | new `tools/animgen.py` | medium |
| Gilded Reflection, per-hero movesets | new `mirror.wren` | large |
| Five levels and a gold kit | `levelgen.py` (`build_hoard`, `levelgen.py hoard`) | large |
| Achievements | `achievements.wren` | small |

Achievements: **ACH_HOARD** (beat Vesper), **ACH_PAUPER** (beat her with greed under 100),
**ACH_REFLECTION** (break your reflection without being hit), **ACH_IN_THE_DARK** (beat her
without lighting a brazier).

## Build order

1. **The frame:** the campaign entry, unlock flag, title item, five blockout levels from ASCII
   maps, and greed with its HUD. The campaign can be played from start to finish, empty.
2. **Vesper first, in the arena:** all three phases single-player. Then playtest; the boss is the
   whole point, so it gets the most time.
3. **Vesper online:** acts, spawns, gloom and greed over the network. Test with two machines and a
   late joiner.
4. **Zones 1-3:** the gold kit, Gilded Guards, molten vents, Tithe Gates and strongboxes.
5. **The Mirror Vault**, or its fallback.
6. **Story and polish:** the true-ending beat, the two final lines, achievements, tuning, and a
   performance pass on the Chromebook (phase 3 with a greedy party is the worst case: hold it to
   the Heart's skeleton cap).

## Open questions

- After the hoard is open, does Vesper still trade in story runs? She could stay (the story runs
  happen "before"), or her stalls could stand empty with a note. Leaving her is cheaper and
  avoids breaking the economy of the earlier campaigns.
- How long the Tithe Halls get: three gated rooms or five.
- The final lines of the two endings.
