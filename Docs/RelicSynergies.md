# Duck Relic Synergies

Live source of truth for all 40 relics, stack values, and Sandbox demos: `Config/Balance/Relics.ini`, `Source/Duck/UI/DuckSandboxCatalog.cpp`, and in-game **Alt** tooltips. All 780 two-relic pairs follow the additive rules and caps below in any pickup order.

## Drop Rates & Sacrifice
- **Chests & shrines (`[RelicDrops]` in `Relics.ini`):** 70% Common, 22% Rare, 7% Epic, 1% Legendary. Elites & Rift Forge guarantee Rare+ (last 3 weights).
- **Large chests (`[RelicDrops.LargeChest]`):** 75% Rare, 21% Epic, 4% Legendary. **Bosses (`[RelicDrops.Boss]`):** 75% Common, 25% Rare.
- **Sacrifice:** 2% chest chance to replace drop with that rarity's **Sacrifice** (Common/Rare/Epic/Legendary). No combat effect; 1 Sacrifice replaces 3 relics at Duck Haven's altar. Never in shops/altar.

## Echoing Armory
Equipped weapon picks the extra shot for any hero; inherits pierce/split/speed from other relics. Extra copies: +50% dmg. Tuned in `[Relic.EchoArmory]` (`Relics.ini`).

| Weapon | Shot | Trigger | Damage |
|---|---|---|---|
| Greatsword | Crescent, 8m | Every LMB swing | 28% swing |
| Carbine | Heavy round, 4 bounces (+15% each) | Every 3rd LMB | 60% AP |
| Staff | Falling star at aim, 3m blast | Every 3rd LMB | 110% AP |
| Scythe | Slow orb pulling non-bosses, 3.2m blast | Every 3rd LMB | 90% AP |
| Halberd | 3 ground thorns (0.5s stun, non-bosses) | Every 3rd LMB | 90% AP shared |

## How Attacks Combine
- **Crescents** always fly at the crosshair.
- **Melee vs ranged:** melee turns Briar Mirror's split into 1 extra slash; pierce/speed need a projectile (Echoing Armory or projectile relic); charged volleys replace the sword crescent on that swing. Ranged shots inherit modifiers & native element.
- **Volleys, dash waves & prisms:** primary volleys fire crescents (melee) or bonus bolts (ranged), taking shortest interval and summing counts + AP for that trigger. Dash waves and orbiting prisms use separate count/damage pools; ready prisms launch on secondary/special (crits launch Aether Prism's share only) and recharge 1 at a time every 2.4s before CDR.
- **Volley scaling:** per-shot damage = `AP / count^0.35` (2x Hourglass Pearl -> 2 shots at 150% AP base -> ~118% AP each).
- **Splitting (Briar Mirror):** rolls proc coeff on first direct hit -> 2 smaller shots at 55% [+55%] hit dmg, <=1 pierce, ignoring original victim, cannot re-split.
- **Meta-relics:**
  - *Maestro's Lyre:* boosts relic-dealt dmg (shots, crescents, splits, echo slashes, blasts, shocks, frost); not Sunfire Lantern's mark. *Iron Knuckle* is its twin for the hero's own attacks, abilities and equipment, and leaves relic dmg alone (`FDuckProcInfo::IsRelicDamage`)
  - *Giantsbane Arrow* (ID `CometFletching`): all of the holder's dmg against elites, minibosses and bosses (`IsBigFoe`), relics included.
  - *Evergreen Bonsai:* lengthens relic effects (fire orb, frost field, slows, stuns, dodge, Glass Crown, Sunfire marks) & ability effects (pools, gravity well, stuns, slows); adds hits/bounces for Starfall Cataclysm, Ricochet Glaive, thrown scythe, Omnislash, Epidemic Bloom. Ignores cooldowns, wind-ups, dash invuln, equipment.
  - *Brass Spyglass:* widens relics (Ember Core, Glacial Heart, Meteor Boot, Lotus Ward, Volt Coil, crescents) & abilities (swings, slams, pools, beams, throws), and lengthens Phantom Step. Ignores equipment.
  - *Golden Yolk:* boosts all heals (lifesteal, Berry Tart, Puddle Boots, potions, regen); barrier != healing.
  - *Early Bird Whistle:* re-strikes if hit lands on full-HP foe and leaves it alive.
  - *Ember Core:* implosion kills can't re-trigger implosion; fire orb kills can.
- **Caps & budgets:** fractional counts sum before floor. Caps: **5** primary volley shots, **3** dash waves, **5** prisms, **5** pierces, **+200%** speed, **80%** slow. Bounces, homing, size, and blast radius still work as `Relics.ini` keys (unused). Shared extra-projectile budget: **28/player**.

## Proc Coefficients
Each hit has a `0..1` coeff multiplying on-hit/on-crit odds (`1`=full, `0.3`=30%, `0`=never; AoE=0, multi-hit bursts low, slow singles=1). A hit with `0` also never crits (`ApplyDamageToTarget`). Failed rolls keep CD relics ready. **Fox Mask** always fires; coeff scales its dmg & crescents' coeff.
- **Affected:** Volt Coil, Glacial Heart, Sunfire Lantern, King's Kite, Fox Mask, Tempest Quiver, Anchor Bell, Early Bird Whistle, Aether Prism crit launch, Briar Mirror. **Unaffected:** kill/dash/landing/hit-taken/chest effects, lifesteal, flat stats.
- **Alt tooltips:** hold **Alt** (Tab, shops, altar, sandbox; champion select = coeffs only; hold **Tab** before **Alt**) via `DuckDetails` (`Source/Duck/GAS/DuckDamageDetails.cpp`, `GetDamageParts`).
- **Every Nth attack** (Hourglass Pearl, Echoing Armory): LMB only.
- **Chains:** relic damage triggers other relics via its own coeff, never itself directly or indirectly (King's Kite -> Volt Coil never re-triggers King's Kite).
- **Tuning:** splash around shots = `0`. Keys: `ProcCoefficient` / `ActiveProcCoefficient` (`Relics.ini`); ability constructors (`Source/Duck/GAS/DuckAbilities.cpp`).

| Hero | LMB | Secondary | Dash | Special |
|---|---|---|---|---|
| Ironbeak | Rocket Knuckle 1 | Tether Hook 1 | Pilebunker 1, dive 1 | Comet Punch 1 |
| Ricochet | Longshot Revolver 1, fanned 0.4 | Ricochet Glaive 0.5 | Gunslinger Roll 0 | Deadeye Mark 1 |
| Solaris | Tri-Star 0.3/star | Singularity Well 0 | Ion Ascent 0 | Starfall beam 1, meteors 0 |
| Vex | Reaper's Reave 0.6, wave 0.3 | Hunting scythe 0.5 | Phantom Step 0.5 | Omnislash 0.3, side 0 |
| Bramble | Spore-Volley 0.25 | Lotus Flask 0 | Spore-Leap 0 | Epidemic Bloom 0.3 |

| Relic / Equipment | Coeff |
|---|---|
| King's Kite, Gale Fan | 1 |
| Fox Mask, Echoing Armory carbine | 0.5 |
| Aether Prism, Soul Chalice, Tempest Quiver, Hourglass Pearl, Echoing Armory halberd, Stormcaller Bell | 0.3 |
| Briar Mirror, Echoing Armory sword | 0.2 |
| Volt Coil, Glacial Heart, Ember Core, Meteor Boot, Early Bird Whistle, Echoing Armory staff/scythe, Jade Mirror, Galewing, Cinder Censer | 0 |
