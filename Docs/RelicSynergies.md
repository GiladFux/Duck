# Duck relic synergies

This guide covers all 31 relics in [Relics.ini](../Config/Balance/Relics.ini) and how combat combines their shared properties in any pickup order.

## Try these in Sandbox

| Relics | What to do | What to watch for |
|---|---|---|
| Riptide Comb + Gale Fan + Ember Core | Dash toward a group | Two Fire and Frost crescents trigger Thermal Shatter while Riptide stuns nearby foes (4s CD) and kills implode. |
| Lucky Abacus + Hourglass Pearl + Executioner's Seal | Attack three times | The shortest interval wins. All five shots fire together with Frost and Lightning for Superconduct. |
| Soul Chalice + Aether Prism + Anchor Bell | Wait for four prisms, then use your secondary | Four homing Frost and Arcane prisms launch together. Extra copies add damage or capacity. |
| Windrunner Bell + Volt Coil + Briar Mirror | Shoot at a line of enemies | The first hit splits into two Lightning shards. The original shot pierces before bouncing to a new target. |
| Glass Crown + Briar Mirror + Iron Knuckle | Hit an enemy in a crowd | Three shards fan out from the impact and carry smaller blasts. |
| Gale Fan + Windrunner Bell + Volt Coil + Spring Drum | Dash through enemies, then kill one up close | Two piercing, bouncing Lightning crescents leave ground trails. The close kill cuts Dash cooldown. |
| Hawk's Eye + Tempest Quiver + Anchor Bell | Aim at a distant group and score crits | Guided shots, extra crit bolts and an occasional pull. Add Crimson Fang for more crit chance or Sunfire Lantern for Fire. |
| Iron Knuckle ×3 + Glass Crown + Sunfire Lantern | Hit a packed group | Fire shots split on impact and blast 2.7 m areas while every 3rd hit detonates Sunfire Lantern. |

## How attacks combine

- **Melee** with any projectile modifier sends a short crescent up to 8 m on each primary swing at 28% of its attack scaling. A charged volley replaces that crescent. Trigger-only relics such as Gale Fan need their own action.
- **Ranged** shots inherit modifiers and keep their native element. They gain half the bonus speed and 55% of bonus size. Native and added blast radii combine by adding their squares and taking the square root. Volley shots use 60% of added blast radius for two shots or 45% for three or more, with reduced split and bounce limits.
- **Primary volleys** fire crescents for melee or bonus bolts for ranged. Use the shortest attack interval and add all counts and AP values for that trigger. Dash waves and orbiting prisms each have their own count and damage pool. Ready prisms launch on crit, secondary or special, recharging one at a time every 2.4 seconds before cooldown reduction.
- **Volley damage** uses the listed attack power (AP) multiplier divided by the shot count raised to 0.35 for each projectile. For example, Lucky Abacus and Hourglass Pearl give four shots every fourth attack at 120% AP before scaling, about 74% AP each.
- **Splitting** occurs on the first direct hit. Shards carry 55% damage, 60% blast radius, 85% homing, up to one pierce and two bounces. They ignore the original victim and cannot split again. A single shard continues straight.
- **Piercing elemental volleys** leave up to three ground patches each. Short melee crescents, ordinary ranged shots and split shards do not lay trails. A world can have 12 patches at once.
- **Stack limits** apply to the relic contributions. Fractional counts add before rounding down. Caps are 5 primary volley shots, 3 dash waves, 5 prisms, 5 pierces, 5 bounces, 4 shards, 12 homing, +120% size, +80% speed, 4.5 m blast, 2.5 s chill and +150% reaction AP. Extra projectiles use a zero proc coefficient and share a 28-projectile budget per player.

## Elemental reactions

A single mixed hit or successive hits from teammates can supply the two elements. Fire and Lightning primes last 4 seconds. Frost lasts at least 1 second. A reaction consumes its two primes. Each enemy has a 0.5 second reaction cooldown. With all three elements, successive eligible hits rotate through the following reactions.

| Elements | Reaction | Base result |
|---|---|---|
| Fire + Frost | Thermal Shatter | 115% AP area damage and three crystal shards |
| Frost + Lightning | Superconduct | 95% AP chain damage and a 0.65 second stun on susceptible targets |
| Fire + Lightning | Overload | 135% AP blast within 4 m and knockback against non-bosses |

Fire comes from Ember Core or Sunfire Lantern. Frost comes from Glacial Heart, Hourglass Pearl, Riptide Comb or Soul Chalice. Lightning comes from Lucky Abacus or Volt Coil. Arcane (Aether Prism) contributes color and does not consume elemental primes. Reaction bonuses add percentage points to the base AP multiplier.

## All 31 relics and duplicate stacks

Brackets give the increase per extra copy (`[+1/2]` = +1 per 2 extra copies) unless a different interval is shown. Shared caps apply after adding all sources.

| Relic | Rarity | Effect |
|---|---|---|
| Aether Prism | Legendary | Orbit 2 [+1, max 5] Arcane prisms on crit/ability (95% [+35%] AP). +8% CDR (to 24%). |
| Anchor Bell | Uncommon | +4 [+1.5] homing. Crits from 8 m+ pull foes at 12.5 [+2.5] m/s (4s CD). |
| Bastion Sigil | Common | Gain 35 [+35] max HP. |
| Briar Mirror | Rare | Shots split into 2 [+1/2] shards (55% dmg). Reflect 150% [+75%] damage (1s CD). |
| Crimson Fang | Uncommon | +6% [+6%] crit. Heavy kills (300%+ AP) heal 6 [+6] + 0.6% [+0.6%] max HP. |
| Ember Core | Rare | Add Fire. Kills implode foes (165% [+75%] AP, 0.2s CD) and scatter 3 [+1] sparks (75% [+25%] AP). |
| Executioner's Seal | Rare | +40% [+20%] damage under 35% [+1%] HP. Every 3rd attack fires 1 [+1] wave (80% [+25%] AP). |
| Fox Mask | Uncommon | Backstabs fire 2 [+1] crescents (120% [+60%] AP, 2s [-0.05s] CD). Shots pierce +1 [+1]. |
| Gale Fan | Uncommon | Dash fires 2 [+1/2, max 3] crescents (45% [+15%] AP) and erases shots in 4 m [+1 m]. |
| Gilded Duck Idol | Common | Earn 10% [+10%] more gold. |
| Glacial Heart | Uncommon | Add Frost (1s [+0.3s] chill). 22% [+8%] on hit for a 3.5s frost field (2.2s CD). |
| Glass Crown | Epic | Survive <=25% HP for 1.5s [+0.5s] invuln (24s CD). Shots split +1 [+1/2]. |
| Hawk's Eye | Common | Gain 10% [+10%] crit chance. |
| Honey Key | Common | Opening a chest restores 25% [+10%] missing HP. |
| Hourglass Pearl | Epic | Add Frost. Every 4th attack fires 2 [+1/2] shots (75% [+25%] AP). Crits <=4 m cut gear CD 2s [+1s] (2s CD). |
| Iron Knuckle | Common | +7.5% [+7.5%] damage. Shots blast 1.8 m [+0.45 m]. |
| King's Kite | Rare | Falling hits rebound you and fire 1 [+1] downward crescent (180% [+120%] AP, 3s CD). |
| Lotus Ward | Uncommon | When hit, repel foes and grant you & allies 44 [+24.2] Barrier in 6.2 m (5s CD). |
| Lucky Abacus | Uncommon | Add Lightning. Every 5th attack fires 2 shots (45% [+15%] AP). +8 [+4] gold per 3 unhurt kills. |
| Meteor Boot | Rare | Heavy landings launch foes and fire 4 [+2] ground waves (85% [+30%] AP, 3s CD). |
| Phantom Feather | Common | Gain 1 [+1] midair jump. |
| Riptide Comb | Uncommon | Add Frost. Dash stuns foes within 4.5 m for 1s [+0.35s] (4s CD). |
| Shard Urchin | Epic | Barrier break blasts 6 m (180% [+90%] AP) and fires 6 [+2] radial shards (4s CD). |
| Soul Chalice | Legendary | Add Frost. Orbit 2 [+1] prisms on crit/ability (85% [+30%] AP). Kills heal you & allies 18 [+8.4] HP (0.6s CD). |
| Spring Drum | Common | Kills within 5 m cut Dash cooldown by 0.8s [+0.4s]. |
| Sunfire Lantern | Rare | Add Fire (+25% [+15%] reaction AP). 3 hits on one foe blast 3.4 m (180% [+35%] AP). |
| Swift Spool | Common | +10% [+10%] attack speed. Shots fly 15% [+6%] faster. |
| Tempest Quiver | Epic | Crits (55% [+15%], 0.65s CD) fire 2 [+1, max 5] bolts (95% [+40%] AP). +5 [+2] homing. |
| Tollkeeper's Coin | Common | Kills from 12 m+ earn 4 [+2] gold. |
| Volt Coil | Rare | Add Lightning and +1 [+1] bounce. Hitting 2 foes in 4s shocks the line (90% [+40%] AP). |
| Windrunner Bell | Common | +65 [+65] move speed. Shots pierce 1 [+1/2] foe. |

## Pair & build combinations

All 465 two-relic pairs follow the additive rules, caps, and elemental reactions above in any pickup order. Treat [Config/Balance/Relics.ini](../Config/Balance/Relics.ini) and [Source/Duck/UI/DuckSandboxCatalog.cpp](../Source/Duck/UI/DuckSandboxCatalog.cpp) as the live source of truth.
