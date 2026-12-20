# Creature levels (proposal)

Step 1 of the build order is built; the warning, elites, discovery XP and
bounties are not yet. All numbers are starting points to playtest.

## The idea: the place sets the level

A creature's level comes from **where it appears**, never from who is playing.
Hard creatures always exist, but you have to travel or dig to reach them, and
you can get better than a place. A veteran can't drag hard monsters into a new
player's back yard.

| Zone | Distance from world spawn | Creature level |
|---|---|---|
| The Grove | 0 to 300 blocks | 0 to 2 |
| The Meadows | 300 to 700 | 3 to 6 |
| The Wilds | 700 to 1200 | 7 to 11 |
| The Deepwild | 1200 to 1800 | 12 to 16 |
| The Far Reaches | beyond 1800 | 17 to 20 |

- **Underground** adds up to 5 levels, more the deeper you go.
- **Night** adds 2, except in the Grove.
- The zone's name and levels show on screen as you walk into it.

## Not getting flattened

- **Look first:** aim at a creature, up to about 24 blocks away, to see its
  name, level and health. The colour compares it with *your* level: grey
  (trivial), green, yellow (a fair fight), orange, red, and a skull for 6 or
  more above you.
- **A warning, not an ambush** (not built yet): a monster 6 or more levels above you won't
  start a fight unless you come within 5 blocks or hit it.
- **Home is safe:** no monsters appear within 32 blocks of a bed.
- **Running works:** creatures don't get faster with level.

## How much harder

| Level | Health | Damage |
|---|---|---|
| 0 | as now | as now |
| 10 | 2.5 times | 1.8 times |
| 20 | 4 times | 2.6 times |

A level 20 Zombie has 40 health and hits for 26. A level 0 player who wanders
into the Deepwild lasts about three hits.

## XP, without the grind

A kill is worth today's XP, plus 10% for each creature level, then adjusted by
the gap between its level and yours:

| Creature is | 6+ below you | 3 to 5 below | within 2 | 3 to 5 above | 6+ above |
|---|---|---|---|---|---|
| XP | a tenth | half | full | 1.25 times | 1.5 times |

So farming easy creatures stops paying, and moving out is worth it.

Kills alone would still become a grind, so later XP should also come from
variety:

- **Elites:** rare named creatures, 3 levels above their zone, with three times
  the health and XP and a guaranteed prize. None in the Grove.
- **Discovery:** XP the first time you reach each zone.
- **Bounties:** a few changing tasks ("defeat a Mummy in the Wilds"), with no
  streaks or penalty for missing them.

## Build order

1. Zones, creature levels, the aim-at tag, the new XP rules and beds as safe
   spots.
2. The warning behaviour, elites and discovery XP.
3. Bounties.

Tamed pets and mounts have no level, so saved worlds don't change. The network
protocol does, so everyone needs the same build.
