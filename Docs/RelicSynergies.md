# Duck relic synergies

This guide covers all 40 relics in [Relics.ini](../Config/Balance/Relics.ini) and how combat combines their shared properties in any pickup order.

## Try these in Sandbox

| Relics | What to do | What to watch for |
|---|---|---|
| Echoing Armory + any weapon | Attack, then swap weapons on the Gear tab | The extra shot changes with the weapon. |
| Briar Mirror + a sword | Hit an enemy | A green slash follows each sword hit. |
| Briar Mirror + Kingfisher Beak | Shoot a line of enemies | The shot splits in two on the first hit, then keeps going. |
| Volt Coil + 3 copies | Hit an enemy in a group | An orb crosses to a random enemy and shocks everything on the way. |
| Riptide Comb + Gale Fan + Ember Core | Dash toward a group | A crescent flies at the crosshair, nearby foes are stunned and some kills implode. |
| Hourglass Pearl + Aether Prism | Attack four times | Two shots fire on the fourth attack and the prisms follow on a crit. |
| Soul Chalice + Aether Prism | Wait for four prisms, then use your secondary | Four homing prisms launch together. |
| Meteor Boot + Phantom Feather | Jump twice, then land by a group | Faster landings deal more damage, up to 4x. |
| Maestro's Lyre + Ember Core | Kill enemies in a group | The implosion and its fire orb deal 10% more. |
| Evergreen Bonsai + Riptide Comb | Dash near enemies | The dodge and the stun last 20% longer. |
| Brass Spyglass + Ember Core | Kill enemies in a group | The implosion and its fire orb reach 20% further. |
| Downy Nest + Golden Yolk | Take damage and wait | Every heal counts 30% more, regeneration included. |
| Early Bird Whistle | Hit a fresh enemy | A second strike follows for 110% AP. |
| Sunfire Lantern | Keep hitting a boss | Each hit adds 1% damage taken for 4 seconds, so one hit per second holds at 4%. |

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
- **Volley damage** uses the listed attack power (AP) multiplier divided by the shot count raised to 0.35 for each projectile. For example, two Hourglass Pearls fire two shots at 150% AP before scaling, about 118% AP each.
- **Splitting** rolls the shot's proc coefficient on the first direct hit and makes 2 smaller shots. Each deals 55% [+55%] of the hit, with up to one pierce. They ignore the original victim and cannot split again.
- **Maestro's Lyre** boosts damage relics deal themselves: shots, crescents, splits, echo slashes, blasts, shocks and frost. Stat bonuses such as Iron Knuckle, Executioner's Seal's bonus and Sunfire Lantern's mark stay the same.
- **Evergreen Bonsai** lengthens relic effects (fire orb, frost field, slows, stuns, dodge, Glass Crown, Sunfire marks) and ability effects (pools, gravity well, stuns and slows). Some effects do more instead of lasting longer: Starfall Cataclysm drops more meteors, Ricochet Glaive bounces more often, the thrown scythe and Omnislash cut more often and Epidemic Bloom jumps to more foes. Cooldowns, wind-ups, dash invulnerability and equipment effects keep their time.
- **Brass Spyglass** widens relics (Ember Core, Glacial Heart, Meteor Boot, Lotus Ward, Volt Coil, crescents) and abilities (swings, slams, pools, beams, throws) and Phantom Step, the one movement it lengthens. Equipment keeps its size.
- **Golden Yolk** raises every heal, including lifesteal, Berry Tart, Puddle Boots, potions and regeneration. Barrier is not healing.
- **Early Bird Whistle** strikes again when a hit lands on a foe at full health and leaves it alive.
- **Ember Core's** implosion kills cannot set off another implosion, but the orb's kills can.
- **Stack limits** apply to the relic contributions. Fractional counts add before rounding down. Caps are 5 primary volley shots, 3 dash waves, 5 prisms, 5 pierces, +200% speed and 80% slow. Bounces, homing, size and blast radius still work as Relics.ini keys, but no relic uses them. Extra projectiles share a 28-projectile budget per player.

## Proc coefficients

Every hit has a proc coefficient from 0 to 1. Everything a hit or crit can trigger multiplies its chance by it: 1 is the full chance, 0.3 is 30% of it and 0 never triggers. Area damage uses 0, bursts of many small hits use a low value and single slower hits use 1. The same rule covers cooldown relics: a hit that fails its roll leaves the relic ready. Fox Mask is the exception: it always fires, and the coefficient scales its damage and its crescents' own coefficient instead.

**Affected:** Volt Coil, Glacial Heart, Sunfire Lantern, King's Kite, Fox Mask, Tempest Quiver, Anchor Bell, Early Bird Whistle, Aether Prism's crit launch and Briar Mirror. Effects on kills, dashes, landings, taken damage and chests, lifesteal and plain stats are not.

**Seeing it in game.** Tooltips show only the description. Holding Alt adds current damage with your stats and relics, crits and the proc coefficient (Tab view, shops, altar and sandbox; the champion screen shows coefficients only). `DuckDetails` in `Source/Duck/GAS/DuckDamageDetails.cpp` builds the text. A new ability lists its hits in `GetDamageParts`, sharing its constants with the damage call. In the Tab view, hold Tab before Alt, because Alt then Tab switches windows.

**"Every Nth attack"** (Hourglass Pearl, Echoing Armory) counts left-click attacks only.

**Chains.** Damage dealt by a relic has its own coefficient, so it can trigger other relics. A relic never triggers itself, even through others: King's Kite can set off Volt Coil, but nothing in that chain can set off King's Kite again.

| Hero | Left click | Secondary | Dash | Special |
|---|---|---|---|---|
| Ironbeak | Rocket Knuckle 1 | Tether Hook 1 | Pilebunker 1, dive 1 | Comet Punch 1 |
| Ricochet | Longshot Revolver 1, fanned round 0.4 | Ricochet Glaive 0.5 | Gunslinger Roll 0 | Deadeye Mark 1 |
| Solaris | Tri-Star 0.3 per star | Singularity Well 0 | Ion Ascent 0 | Starfall beam 1, meteors 0 |
| Vex | Reaper's Reave 0.6, wave 0.3 | Hunting scythe 0.5 | Phantom Step 0.5 | Omnislash 0.3, side hits 0 |
| Bramble | Spore-Volley 0.25 | Lotus Flask 0 | Spore-Leap 0 | Epidemic Bloom 0.3 |

| Relic or equipment | Coefficient of its damage |
|---|---|
| King's Kite, Gale Fan | 1 |
| Fox Mask, Echoing Armory carbine | 0.5 |
| Aether Prism, Soul Chalice, Tempest Quiver, Hourglass Pearl, Echoing Armory halberd, Stormcaller Bell | 0.3 |
| Briar Mirror, Echoing Armory sword | 0.2 |
| Volt Coil, Glacial Heart, Ember Core, Meteor Boot, Early Bird Whistle, Echoing Armory staff and scythe, Jade Mirror, Galewing, Cinder Censer | 0 |

Blast splash around a shot is always 0. Change relic values with `ProcCoefficient` in Relics.ini and equipment with `ActiveProcCoefficient`. Ability values sit in each ability's constructor in `Source/Duck/GAS/DuckAbilities.cpp`. All of them appear in the in-game tooltips.

## All 40 relics and duplicate stacks

Normal chests and shrines drop 70% Common, 22% Rare, 7% Epic and 1% Legendary. Set them under `[RelicDrops]` in Relics.ini. Elite enemies and the Rift Forge promise Rare or better and use the last three. Large chests drop 75% Rare, 21% Epic and 4% Legendary (`[RelicDrops.LargeChest]`). Bosses drop 75% Common and 25% Rare (`[RelicDrops.Boss]`).

A relic from a chest has a 2% chance to become the **Sacrifice** of its rarity instead (Common, Rare, Epic or Legendary Sacrifice). It has no effect in a fight. At the altar in Duck Haven one Sacrifice replaces the three relics you would have to give. Shops and the altar never offer it.

Brackets give the increase per extra copy (`[+1/2]` = +1 per 2 extra copies) unless a different interval is shown. Shared caps apply after adding all sources.

| Relic | Rarity | Effect |
|---|---|---|
| Aether Prism | Legendary | Orbit 2 [+1, max 5] prisms on crit/ability (95% [+35%] AP). +8% CDR (to 24%). |
| Anchor Bell | Rare | Crits pull the foe to you at 12.5 [+2.5] m/s and grant 15 [+10] Barrier (4s CD). |
| Bastion Sigil | Common | Gain 35 [+35] max HP. |
| Berry Tart | Common | Kills heal 10 [+10] HP. |
| Brass Spyglass | Common | Your relics and abilities have 20% [+20%] more range and radius. |
| Briar Mirror | Epic | Shots split in 2 on the first hit. Sword hits slash the foe once more. Each deals 55% [+55%] of the hit's damage. |
| Comet Fletching | Common | Shots fly 50% [+50%] faster. |
| Crimson Fang | Epic | Crits deal 35% [+35%] more damage. |
| Downy Nest | Common | +66% [+66%] base health regeneration. |
| Early Bird Whistle | Common | Hitting a foe at full health strikes it again for 110% [+110%] AP. |
| Echoing Armory | Legendary | Fires an extra shot chosen by your weapon (see above). [+50% damage] |
| Ember Core | Rare | Kills have a 22% chance to implode foes in 8 m for 100% [+100%] AP, leaving a fire orb that burns for 80% [+80%] AP/s for 2s. |
| Evergreen Bonsai | Common | Your relic and ability effects last 20% [+20%] longer. |
| Executioner's Seal | Rare | Deal more damage the lower a foe's HP, up to 30% [+15%] at 35% [+1%] HP. |
| Fox Mask | Rare | Left-click backstabs fire 2 crescents (40% [+40%] AP x the hit's proc coefficient). |
| Gale Fan | Rare | Dash fires a crescent (90% [+90%] AP) and erases shots in 4 m [+1 m]. |
| Gilded Duck Idol | Common | Earn 10% [+10%] more gold. |
| Glacial Heart | Rare | Hits leave a frost field: 60% [+60%] AP/s and a 35% [+10%] slow to grounded foes in 2.5 m for 3.5s (3.5s CD). |
| Glass Crown | Epic | Surviving a hit at 40% HP or less heals you back to 40% and gives 1.5s of invulnerability (120s [-20%] CD). |
| Golden Yolk | Epic | Receive 30% [+30%] more healing. |
| Hawk's Eye | Common | Gain 10% [+10%] crit chance. |
| Honey Key | Common | Opening a chest restores 25% [+10%] missing HP and gives 20 [+10] Barrier and 5 [+5] gold. |
| Hourglass Pearl | Epic | Every 4th left-click attack fires 2 shots (75% [+75%] AP). |
| Iron Knuckle | Common | +7.5% [+7.5%] damage. |
| King's Kite | Rare | Falling hits rebound you and fire a crescent (180% [+180%] AP, 3s CD). |
| Kingfisher Beak | Rare | Shots pierce 1 [+1] more foe. |
| Lotus Ward | Rare | When hit, repel foes and grant you & allies 44 [+24.2] Barrier in 6.2 m (5s CD). |
| Lucky Abacus | Rare | Every 10 kills give +1 [+1] Attack Power for the rest of the run, up to 15 times. |
| Maestro's Lyre | Rare | Your other relics deal 10% [+10%] more damage. |
| Meteor Boot | Rare | Heavy landings launch foes within 5 m for 120% [+120%] AP, up to 4x from a high fall (3s CD). |
| Phantom Feather | Rare | Gain 1 [+1] midair jump. |
| Puddle Boots | Common | Dashing heals 15 [+15] HP. |
| Riptide Comb | Rare | Dash gives a 50% chance to dodge attacks for 0.35s [+50%] and stuns foes in 4.5 m for 1s [+0.35s] (1s CD). |
| Soul Chalice | Legendary | Orbit 2 [+1, max 5] prisms that launch on ability use (85% [+85%] AP). |
| Spring Drum | Common | Your abilities and dash recharge 7% faster. Each copy cuts 7% of what is left (14 copies: 64%). |
| Sunfire Lantern | Epic | Every hit makes the foe take 1% [+1%] more damage for 4s. Hits add up. |
| Swift Spool | Common | +10% [+10%] attack speed. |
| Tempest Quiver | Epic | Crits (55% [+15%], 0.65s CD) fire 2 [+1, max 5] bolts (95% [+40%] AP). |
| Volt Coil | Rare | Every 4s [-20%], the next foe you hit releases an orb that shocks it, a random nearby foe and all between (90% [+20%] AP). |
| Windrunner Bell | Common | +15% [+15%] of your base move speed. |

## Pair & build combinations

All 780 two-relic pairs follow the additive rules and caps above in any pickup order. Treat [Config/Balance/Relics.ini](../Config/Balance/Relics.ini) and [Source/Duck/UI/DuckSandboxCatalog.cpp](../Source/Duck/UI/DuckSandboxCatalog.cpp) as the live source of truth.
