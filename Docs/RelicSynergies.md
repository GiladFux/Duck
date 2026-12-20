# Duck relic synergies

This guide covers all 31 relics in [Relics.ini](../Config/Balance/Relics.ini) and how combat combines their shared properties in any pickup order.

## Try these in Sandbox

| Relics | What to do | What to watch for |
|---|---|---|
| Riptide Comb + Gale Fan + Crimson Fang | Dash toward a group | Three fire and frost crescents trigger Thermal Shatter. Riptide's stun has a separate cooldown. |
| Lucky Abacus + Hourglass Pearl + Swift Spool | Attack three times | The shortest interval wins. All four shots fire together with Frost and Lightning for Superconduct. |
| Lotus Ward + Soul Chalice + Aether Prism | Wait for three prisms, then use your secondary | Three homing Frost prisms launch together. Extra copies add damage or capacity. |
| Executioner's Seal + Gilded Duck Idol + Phantom Feather | Shoot at a line of enemies | The first hit sheds a shard. The original shot pierces before it looks for a ricochet target. |
| Glass Crown + Briar Mirror + Honey Key | Hit an enemy in a crowd | Three shards fan out from the impact and carry smaller blasts. |
| Spring Drum + Windrunner Bell + Lucky Abacus | Dash through enemies, then kill one up close | Two lightning waves pierce, leave trails and bounce. The close kill advances dash recharge. |
| Hawk's Eye + Tempest Quiver + Anchor Bell | Aim at a distant group and score crits | Guided shots, extra crit bolts and an occasional pull. Add Crimson Fang for more crit chance. |
| Bastion Sigil + Honey Key ×2 + Iron Knuckle | Hit a packed group | The 5.3 m combined radius caps at 4.5 m. Additional size still applies. |

## How attacks combine

- **Melee** with any projectile modifier sends a short crescent up to 8 m on each primary swing at 28% of its attack scaling. A charged volley replaces that crescent. Trigger-only relics such as Gale Fan need their own action.
- **Ranged** shots inherit modifiers and keep their native element. They gain half the bonus speed and 55% of bonus size. Native and added blast radii combine by adding their squares and taking the square root. Volley shots use 60% of added blast radius for two shots or 45% for three or more, with reduced split and bounce limits.
- **Primary volleys** fire crescents for melee or bonus bolts for ranged. Use the shortest attack interval and add all counts and AP values for that trigger. Dash waves and orbiting prisms each have their own count and damage pool. Ready prisms launch on crit, secondary or special, recharging one at a time every 2.4 seconds before cooldown reduction.
- **Volley damage** uses the listed attack power (AP) multiplier divided by the shot count raised to 0.35 for each projectile. For example, Lucky Abacus and Hourglass Pearl give three shots every fourth attack at 77% AP before scaling, about 52% AP each.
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

Fire comes from Crimson Fang, Sunfire Lantern or Ember Core. Frost comes from Glacial Heart, Hourglass Pearl, Lotus Ward or Riptide Comb. Lightning comes from Lucky Abacus or Volt Coil. Arcane contributes color and does not consume elemental primes. Reaction bonuses add percentage points to the base AP multiplier.

## All 31 relics and duplicate stacks

Brackets give the increase per extra copy unless a different interval is shown. Shared caps apply after adding all sources.

| Relic | Effect |
|---|---|
| Aether Prism | Crits, secondary attacks and specials launch 1 [+1, max 5] Arcane prism at 85% [+30%] AP. Reduce cooldowns by 8%, with smaller gains toward 24%. |
| Anchor Bell | Shots gain 3 [+1] homing and grow 14% [+6%]. Crits from at least 8 m away pull non-bosses toward you at 12.5 m/s [+2.5 m/s]. Cooldown 4s. |
| Bastion Sigil | Shots grow 18% [+8%] and explode in a 1 m [+0.3 m] radius. Gain 35 max HP per copy. |
| Briar Mirror | Shots split on impact into 2 shards [+1 per 2 extra copies, max 4] at 55% damage. Reflect 150% [+75%] of incoming damage once per second. |
| Crimson Fang | Add Fire. Reactions gain 8% [+5%] AP. Gain 6% crit chance per copy. Killing blows worth at least 300% AP, including crits, heal 6 HP plus 0.6% of max HP per copy. |
| Ember Core | Add Fire. Kills pull in non-bosses, blast foes within 6.2 m for 165% [+75%] AP and scatter 3 [+1, max 6] sparks. Cooldown 0.2s. |
| Executioner's Seal | Shots pierce 1 foe [+1 per 2 extra copies]. Deal 40% [+20%] more damage to foes below 35% [+1%] HP. |
| Fox Mask | Backstabs fire 2 [+1, max 6] crescents at 120% [+60%] AP. Cooldown 2s [-0.05s]. Shots grow 15% [+6%] and pierce 1 foe [+1 per 2 extra copies]. |
| Gale Fan | Dash to fan out 2 crescents [+1 at 3 copies] at 35% [+10%] AP and erase enemy shots within 4 m [+1 m]. Pylon shots are unaffected. |
| Gilded Duck Idol | Shots bounce once [+1 per 2 extra copies]. Earn 10% more gold per copy. |
| Glacial Heart | Frost chills foes for 1s [+0.3s]. Hits have a 22% [+8%] chance to leave a frost field for 3.5s. Cooldown 2.2s. Combine with Fire or Lightning for a reaction. |
| Glass Crown | Shots grow 12% [+5%] and split into 1 shard [+1 per 2 extra copies]. Survive a hit that leaves you at or below 25% HP to gain 1.5s [+0.5s] of invulnerability. Cooldown 24s. |
| Hawk's Eye | Shots gain 3 [+1.5] homing and 10% [+5%] speed. Gain 10% crit chance per copy. |
| Honey Key | Shots explode in a 1.5 m [+0.4 m] radius. Opening a chest restores 25% [+10%] of your missing HP. |
| Hourglass Pearl | Every 4th primary attack fires a Frost shot at 45% [+14%] AP. Crits within 4 m cut your equipment cooldown by 2s [+1s]. Cooldown 2s. |
| Iron Knuckle | Shots grow 15% [+8%] and explode in a 2.4 m radius [+0.6 m, max 4.5 m]. Deal 7.5% more damage per copy. |
| King's Kite | Hit a foe while falling to bounce up at 5.8 m/s and fire 1 [+1, max 5] downward crescent at 180% [+120%] AP. Cooldown 3s. |
| Lotus Ward | Crits, secondary attacks and specials fire a Frost prism at 36% [+12%] AP. When hit, repel non-bosses and grant 44 [+24.2] Barrier to yourself and allies within 6.2 m. Cooldown 5s. |
| Lucky Abacus | Every 5th primary attack fires 2 Lightning shots at 32% [+10%] AP. Earn 8 [+4] gold every 3 kills without taking damage. A hit resets the count. |
| Meteor Boot | Land at 6 m/s or faster to fire 4 [+2, max 8] ground waves at 85% [+30%] AP. Launch non-bosses within 5 m upward at 6.5 m/s [+1 m/s]. Cooldown 3s. |
| Phantom Feather | Shots split into 1 shard [+1 per 2 extra copies]. Gain 1 extra midair jump per copy. |
| Riptide Comb | Dash to fire a Frost crescent at 48% [+16%] AP. Chill lasts 1s [+0.2s]. Stun non-bosses within 4.5 m of takeoff for 1s [+0.35s]. Stun cooldown 4s. |
| Shard Urchin | When a hit breaks your Barrier, blast foes within 6 m for 180% [+90%] AP and scatter 6 [+2, max 12] shards in all directions. Cooldown 4s. |
| Soul Chalice | Gain 2 [+0.75] homing. Crits, secondaries and specials fire 1 prism [+1 per 2 extra copies] at 42% [+12%] AP. Kills heal 18 [+8.4] HP, 75% for allies within 16 m. Cooldown 0.6s. |
| Spring Drum | Dash to fire a crescent at 38% [+12%] AP. Shots bounce once. Kills within 5 m cut your next Dash recharge by 0.8s [+0.4s]. |
| Sunfire Lantern | Add Fire. Reactions gain 25% [+15%] AP. Hit the same foe 3 times in a row within 4s to blast foes within 3.4 m for 180% [+35%] AP. |
| Swift Spool | Every 3rd primary attack fires 1 [+1, max 5] full-range shot at 80% [+25%] AP. Melee fires crescents, ranged fires bolts. Gain 10% attack speed per copy. |
| Tempest Quiver | Shots gain 5 [+2] homing. Crits have a 55% [+15%] chance to fire 2 [+1, max 5] bolts at 95% [+40%] AP. Cooldown 0.65s. |
| Tollkeeper's Coin | Shots gain 24% [+10%] speed and 2 [+1] homing. Earn 4 [+2] gold per kill from at least 12 m away. |
| Volt Coil | Lightning shots bounce 1 [+1, max 5] time. Hit two different foes within 4s to shock both and everyone between them for 90% [+40%] AP. |
| Windrunner Bell | Dash to fire 1 crescent [+1 per 2 extra copies, max 3] at 90% [+35%] AP. Shots gain 18% [+8%] speed and 1 pierce [+1 per 2 extra copies]. Gain 65 move speed per copy. |

## Pair & build combinations

All 465 two-relic pairs follow the additive rules, caps, and elemental reactions above in any pickup order. Treat [Config/Balance/Relics.ini](../Config/Balance/Relics.ini) and [Source/Duck/UI/DuckSandboxCatalog.cpp](../Source/Duck/UI/DuckSandboxCatalog.cpp) as the live source of truth.
