# Player levels (proposal)

Stages 1 (XP, levels, the XP bar), 2 (HP, SP and armor by level) and 3
(mining, damage, swimming and walking by level) are built; the rest is not yet. All numbers
are starting points to playtest.

## Shape

- One level per player, **0 to 20**. Everyone starts at 0.
- Any activity gives XP, so builders, farmers and fighters all level.
- Stat bonuses are automatic. Feats (below) come last and add the choices.
- No XP or levels lost on death. Creative mode gives no XP and ignores levels.

## What a level changes

| | Level 0 | Level 5 | Level 10 | Level 20 |
|---|---|---|---|---|
| HP | 60 | 85 | 110 | 160 |
| SP | 60 | 85 | 110 | 160 |
| Damage one armor point absorbs | 4 | 4.75 | 5.5 | 7 |
| Mining speed | 80% | 105% | 115% | 130% |
| Melee damage | 75% | 100% | 110% | 125% |
| Swim speed | 85% | 108% | 117% | 130% |
| Walk and sprint speed | 98% | 104% | 106% | 110% |

HP, SP and damage from the world go up five times over today's numbers, so
today's 20 HP is 100. Percentages are against today's game.

- HP and SP grow by 5 every level.
- The percentages are front-loaded (`start + (end - start) * sqrt(level / 20)`),
  so the slow early game passes quickly.
- AP stays what the armor says; level makes each point go further.

### Deliberately left alone

- **Jump height.** Even 5% less and one-block climbs start to fail.
- **Walking, mostly.** Below 97% a Thorn Crawler outwalks a player, and slow
  walking feels like bad controls.
- **Breath and swimming up**, so nobody new is stranded under water.
- **Tools** stay the bigger source of power: diamond at level 0 still beats
  anything else at level 20.

## Earning XP

| Source | XP |
|---|---|
| Natural stone, dirt, logs and the like | 1 |
| Coal / copper / iron / gold ore | 3 / 4 / 6 / 8 |
| Ruby, emerald, diamond ore | 15 |
| Monster | 10 to 20, by toughness |
| Farm animal | 1 to 5, a point per 3 health |
| Ripe harvest, feeding an animal | 2 |
| Fish | 3 |
| First time crafting a recipe | 10 |
| New journal entry / deed / stamp | 20 / 50 / 100 |

Against farming: nothing for blocks a player placed, crops only when ripe,
crafting only the first time, nothing for pets.

## Pace

Going from level L to L+1 costs `(100 + 75 * L^1.5) * (1 + L / 14)`: the first
levels come quickly and the climb steepens.

| Level | Total XP | Play time (guess, about 40 XP a minute) |
|---|---|---|
| 1 | 100 | 3 minutes |
| 5 | about 2,100 | 1 hour |
| 10 | about 13,700 | 6 hours |
| 20 | about 104,000 | 40 hours |

## Adventurer flavour (D&D, the Grumblegrove way)

**Titles**, shown beside your name: Sprout (0), Wanderer (5), Delver (10),
Warden (15), Legend of the Grove (20).

**Feats:** at levels 5, 10 and 15, pick one of two. Ideas to choose from:

| Level | Either | Or |
|---|---|---|
| 5 | **Prospector:** sometimes an extra ore | **Green Thumb:** sometimes an extra crop |
| 10 | **Spring Step:** jump a little higher | **Otter:** hold your breath longer |
| 15 | **Monster Hunter:** hit monsters harder | **Thick Hide:** armor lasts longer |

**Level 20:** a reward that shows, such as a golden name.

Spring Step needs care: it mustn't let anyone hop a fence, or pens stop working.

## Playing together

- A monster kill gives full XP to everyone within 48 blocks.
- Catch-up: a player behind the highest level online earns 10% more per level
  behind, up to double.

## Screen

A full-width XP bar just above the hotbar, in the same style as HP, SP and AP,
reading `LVL 3  XP 120/280`, with the other bars above it. A notice and a sound
on levelling up.

## Build order

1. XP, levels, saving, the XP bar and level-up notice. No bonuses yet, so the
   earning rates can be tried first.
2. The five-times rescale, then HP, SP and armor by level. Current HP gets
   saved too, so rejoining no longer heals.
3. Mining, damage, swimming and walking by level.
4. Titles and feats.

Each stage changes the network protocol, so everyone needs the same build.

## To decide

- Do existing characters get XP for the journal progress they already have?
  Suggested: yes, so they don't feel suddenly weak.
- Which feats sound fun? Should a feat be changeable later?
