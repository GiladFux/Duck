# Duck relic synergies

This guide covers all 34 relics in [Relics.ini](../Config/Balance/Relics.ini) and how combat combines their shared properties in any pickup order.

## Try these in Sandbox

| Relics | What to do | What to watch for |
|---|---|---|
| Echoing Armory + any weapon | Attack, then swap weapons on the Gear tab | The extra shot changes with the weapon. |
| Briar Mirror + a sword | Hit an enemy | A green slash follows each sword hit. |
| Briar Mirror + Kingfisher Beak | Shoot a line of enemies | The shot splits in two on the first hit, then keeps going. |
| Volt Coil + 3 copies | Hit an enemy in a group | An orb crosses to a random enemy and shocks everything on the way. |
| Riptide Comb + Gale Fan + Ember Core | Dash toward a group | A crescent flies at the crosshair, nearby foes are stunned and some kills implode. |
| Hourglass Pearl + Executioner's Seal | Attack three times | The shortest interval wins. All three shots fire together. |
| Soul Chalice + Aether Prism | Wait for four prisms, then use your secondary | Four homing prisms launch together. |
| Meteor Boot + Phantom Feather | Jump twice, then land by a group | Faster landings deal more damage, up to triple. |
| Maestro's Lyre + Ember Core | Kill enemies in a group | The implosion and its fire orb deal 10% more. |
| Evergreen Bonsai + Riptide Comb | Dash near enemies | The dodge and the stun last 15% longer. |
| Sunfire Lantern | Keep hitting a boss | Each hit adds 2% damage taken for 5 seconds, so one hit per second holds at 10%. |

## Echoing Armory

The equipped weapon picks the shot, whichever hero holds it. Every shot also carries the pierce, split and speed of your other relics. Extra copies add 50% damage. Tune it under `[Relic.EchoArmory]` in Relics.ini.

| Weapon | Shot | Fires | Damage |
|---|---|---|---|
| Greatsword | Crescent, 8 m | Every left-click swing | 28% of the swing |
| Carbine | Heavy round with 4 bounces, +15% each | Every 3rd left click | 60% AP |
| Staff | Star that falls on the aimed foe or spot, 3 m blast | Every 3rd left click | 110% AP |
| Scythe | Slow orb that pulls non-bosses together, 3.2 m blast | Every 3rd left click | 90% AP |
| Halberd | 3 ground thorns that stun non-bosses for 0.5s | Every 3rd left click | 90% AP, shared by the thorns |

## How attacks combine

- **Crescents** always fly at the crosshair, whatever triggered them.
- **Melee** hits turn Briar Mirror's split into one extra slash. Pierce and speed need a projectile, so pair them with Echoing Armory or a relic that launches one. A charged volley replaces the sword crescent on that swing.
- **Ranged** shots inherit modifiers and keep their native element.
- **Primary volleys** fire crescents for melee or bonus bolts for ranged. Use the shortest attack interval and add all counts and AP values for that trigger. Dash waves and orbiting prisms each have their own count and damage pool. Ready prisms launch on secondary or special. Crits launch Aether Prism's share only. They recharge one at a time every 2.4 seconds before cooldown reduction.
- **Volley damage** uses the listed attack power (AP) multiplier divided by the shot count raised to 0.35 for each projectile. For example, Executioner's Seal and Hourglass Pearl give three shots every third attack at 155% AP before scaling, about 106% AP each.
- **Splitting** rolls the shot's proc coefficient on the first direct hit and makes 2 smaller shots. Each deals 55% [+55%] of the hit, with up to one pierce. They ignore the original victim and cannot split again.
- **Maestro's Lyre** boosts damage relics deal themselves: shots, crescents, splits, echo slashes, blasts, shocks and frost. Stat bonuses such as Iron Knuckle, Executioner's Seal's execute bonus and Sunfire Lantern's mark stay the same.
- **Evergreen Bonsai** lengthens relic effects (fire orb, frost field, slows, stuns, dodge, Glass Crown, Sunfire marks) and ability effects (Thunder Pylon, pools, gravity well, cloak, hover, Void-Scythe, Binary Stars, Briar Patch, stuns and slows). Starfall Cataclysm drops more meteors instead of slowing down. Cooldowns, wind-ups, dash invulnerability and equipment effects keep their time.
- **Ember Core's** implosion kills cannot set off another implosion, but the orb's kills can.
- **Stack limits** apply to the relic contributions. Fractional counts add before rounding down. Caps are 5 primary volley shots, 3 dash waves, 5 prisms, 5 pierces, +200% speed and 80% slow. Bounces, homing, size and blast radius still work as Relics.ini keys, but no relic uses them. Extra projectiles share a 28-projectile budget per player.

## Proc coefficients

Every hit has a proc coefficient from 0 to 1. Everything a hit or crit can trigger multiplies its chance by it: 1 is the full chance, 0.3 is 30% of it and 0 never triggers. Area damage uses 0, bursts of many small hits use a low value and single slower hits use 1. The same rule covers cooldown relics: a hit that fails its roll leaves the relic ready.

**Affected:** Volt Coil, Glacial Heart (slow and frost field), Sunfire Lantern, King's Kite, Fox Mask, Tempest Quiver, Anchor Bell, Aether Prism's crit launch and Briar Mirror. Effects on kills, dashes, landings, taken damage and chests, lifesteal and plain stats are not.

**"Every Nth attack"** (Executioner's Seal, Hourglass Pearl, Echoing Armory) counts left-click attacks only.

**Chains.** Damage dealt by a relic has its own coefficient, so it can trigger other relics. A relic never triggers itself, even through others: King's Kite can set off Volt Coil, but nothing in that chain can set off King's Kite again.

| Hero | Left click | Secondary | Dash | Special | Signature |
|---|---|---|---|---|---|
| Ironbeak | Rocket Knuckle 1 | Tether Hook 1 | Pilebunker 1 | Thunder Pylon 0.2 | Bulwark 0 |
| Ricochet | Scatterburst 0.2 per pellet, slug 1 | Ricochet Glaive 0.5 | Smokebomb 0 | Deadeye Mark 1 | Crossfire 0.3 |
| Solaris | Tri-Star 0.3 per star, comet 1 | Singularity Well 0 | Ion Ascent 0 | Starfall beam 1, meteors 0 | Binary Stars 0.3 |
| Vex | Reaper's Reave 0.8, wave 0.3 | Whirling Scythe 0.5, hover 0 | Chain-Dash 0.5 | Omnislash 0.3, side hits 0 | Death Mark 1, others 0 |
| Bramble | Spore-Volley 0.3 | Caustic Mortar 0 | Spore-Leap 0 | Epidemic Bloom 0.3, pools 0 | Briar Patch 0 |

| Relic or equipment | Coefficient of its damage |
|---|---|
| King's Kite, Gale Fan | 1 |
| Executioner's Seal, Fox Mask, Echoing Armory carbine | 0.5 |
| Aether Prism, Soul Chalice, Tempest Quiver, Hourglass Pearl, Echoing Armory halberd, Stormcaller Bell | 0.3 |
| Briar Mirror, Echoing Armory sword | 0.2 |
| Volt Coil, Glacial Heart, Ember Core, Meteor Boot, Echoing Armory staff and scythe, Jade Mirror, Galewing, Cinder Censer | 0 |

Blast splash around a shot is always 0. Change relic values with `ProcCoefficient` in Relics.ini and equipment with `ActiveProcCoefficient`. Ability values sit in each ability's constructor in `Source/Duck/GAS/DuckAbilities.cpp` and `DuckSignatures.cpp`. All of them appear in the in-game tooltips.

## All 34 relics and duplicate stacks

Drops are 70% Common, 22% Rare, 7% Epic and 1% Legendary. Set them under `[RelicDrops]` in Relics.ini. Sources that promise Rare or better use the last three.

A relic from a chest has a 2% chance to become the **Sacrifice** of its rarity instead (Common, Rare, Epic or Legendary Sacrifice). It has no effect in a fight. At the altar in Duck Haven one Sacrifice replaces the three relics you would have to give. Shops and the altar never offer it.

Brackets give the increase per extra copy (`[+1/2]` = +1 per 2 extra copies) unless a different interval is shown. Shared caps apply after adding all sources.

| Relic | Rarity | Effect |
|---|---|---|
| Aether Prism | Legendary | Orbit 2 [+1, max 5] prisms on crit/ability (95% [+35%] AP). +8% CDR (to 24%). |
| Anchor Bell | Rare | Crits pull the foe to you at 12.5 [+2.5] m/s and grant 15 [+10] Barrier (4s CD). |
| Bastion Sigil | Common | Gain 35 [+35] max HP. |
| Briar Mirror | Epic | Shots split in 2 on the first hit. Sword hits slash the foe once more. Each deals 55% [+55%] of the hit's damage. |
| Comet Fletching | Common | Shots fly 50% [+50%] faster. |
| Crimson Fang | Rare | +6% [+6%] crit chance and crit damage. Kills with a 300%+ AP hit (crit damage counts) heal 6 [+6] + 0.6% [+0.6%] max HP. |
| Echoing Armory | Legendary | Fires an extra shot chosen by your weapon (see above). [+50% damage] |
| Ember Core | Rare | Kills have a 15% chance to implode foes in 8 m [+1.5 m] for 30% [+15%] AP, leaving a fire orb that burns for 20% [+10%] AP/s for 2s. |
| Evergreen Bonsai | Rare | Your relic and ability effects last 15% [+15%] longer. |
| Executioner's Seal | Rare | +40% [+20%] damage under 35% [+1%] HP. Every 3rd left-click attack fires 1 [+1] wave (80% [+25%] AP). |
| Fox Mask | Rare | Backstabs fire 2 crescents (120% [+120%] AP, 2s CD). |
| Gale Fan | Rare | Dash fires a crescent (90% [+90%] AP) and erases shots in 4 m [+1 m]. |
| Gilded Duck Idol | Common | Earn 10% [+10%] more gold. |
| Glacial Heart | Rare | Hits slow foes by 35% [+10%] for 1.5s and leave a 3.5s frost field (2.2s CD). |
| Glass Crown | Epic | Surviving a hit at 40% HP or less heals you back to 40% and gives 1.5s of invulnerability (24s [-20%] CD). |
| Hawk's Eye | Common | Gain 10% [+10%] crit chance. |
| Honey Key | Common | Opening a chest restores 25% [+10%] missing HP and gives 20 [+10] Barrier and 5 [+5] gold. |
| Hourglass Pearl | Epic | Every 4th left-click attack fires 2 shots (75% [+75%] AP). |
| Iron Knuckle | Common | +7.5% [+7.5%] damage. |
| King's Kite | Rare | Falling hits rebound you and fire a crescent (180% [+180%] AP, 3s CD). |
| Kingfisher Beak | Rare | Shots pierce 1 [+1] more foe. |
| Lotus Ward | Rare | When hit, repel foes and grant you & allies 44 [+24.2] Barrier in 6.2 m (5s CD). |
| Lucky Abacus | Rare | Every 10 kills give +1 [+1] Attack Power for the rest of the run, up to 15 times. |
| Maestro's Lyre | Rare | Your other relics deal 10% [+10%] more damage. |
| Meteor Boot | Rare | Heavy landings launch foes within 5 m for 120% [+120%] AP, up to triple from a high fall (3s CD). |
| Phantom Feather | Rare | Gain 1 [+1] midair jump. |
| Riptide Comb | Rare | Dash gives a 50% chance to dodge attacks for 0.35s [+50%] and stuns foes in 4.5 m for 1s [+0.35s] (1s CD). |
| Soul Chalice | Legendary | Orbit 2 [+1, max 5] prisms that launch on ability use (85% [+85%] AP). |
| Spring Drum | Common | Kills restore 10% [+10%] of your dash cooldown. |
| Sunfire Lantern | Epic | Every hit makes the foe take 2% [+2%] more damage for 5s. Hits add up. |
| Swift Spool | Common | +10% [+10%] attack speed. |
| Tempest Quiver | Epic | Crits (55% [+15%], 0.65s CD) fire 2 [+1, max 5] bolts (95% [+40%] AP). |
| Volt Coil | Rare | Every 4s [-20%], the next foe you hit releases an orb that shocks it, a random nearby foe and all between (90% [+20%] AP). |
| Windrunner Bell | Common | +15% [+15%] of your base move speed. |

## Pair & build combinations

All 561 two-relic pairs follow the additive rules and caps above in any pickup order. Treat [Config/Balance/Relics.ini](../Config/Balance/Relics.ini) and [Source/Duck/UI/DuckSandboxCatalog.cpp](../Source/Duck/UI/DuckSandboxCatalog.cpp) as the live source of truth.
