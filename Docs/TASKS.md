# Duck · Gameplay backlog

Reviewed 2026-12-19 against the [handoff](../HANDOFF.md), [QA runbook](../Tools/qa/README.md), working tree and local December 18 reports. Check off a task when its evidence is recorded. Keep scripted, unassisted, co-op and packaged results separate.

## P0 · Verify the gold economy with two players

- [ ] **Recheck automatic pickup.** Repeat `Duck.Polish.Verification` in three fresh sessions. The 25 m drop failed in `polish-noshards` and passed in `final-verify`. Confirm the 37 gold reaches the wallet exactly once without pressing Interact. Record pickup time and wallet deltas if it fails again.
- [ ] **Test competing pickups.** With a listen server and client, alternate which player is nearest, then down the nearer player before collection. Verify only the nearest living player receives gold, both views lose the drop and a nearby relic keeps its interaction prompt.
- [ ] **Check both forges.** Have each player try a weapon upgrade and the Rift Anvil with insufficient and sufficient gold. Verify costs, upgrade level, attack power and relic ownership on both peers. Check vault and boss rewards for obsolete shard prompts.

## P1 · Complete a co-op run

- [ ] **Test shared interactions.** Attempt simultaneous relic pickup and shrine activation. Verify each reward and cost applies once to its intended recipient. Revive a teammate at a totem and confirm both players can move, fight and enter the rift.
- [ ] **Play through all three bosses.** Compare both views of the Prism Warden's pylons at 65% and 30%, Veil of the Eclipse's teleport and final seal detonation, and Caldera King's landing and quake. Record any disagreement in damage, boss death, loot or progression. Confirm both peers reach stage four.
- [ ] **Check controls and pause.** Rebind Interact, cancel a second rebind and verify keyboard and gamepad prompts. Confirm solo Options pauses and resumes combat, while opening Options on one peer leaves the other free to play.

## P2 · Balance, sound and release review

- [ ] **Compare melee and ranged runs.** Start each from Embark with sound enabled and no overrides. Record class, seed, first upgrade time, patrol pressure, deaths and boss clear times. Check whether rapid casts mask attack cues and whether music transitions and mute work across stages.
- [ ] **Review the Highlands in motion.** Run the opening and patrol suites separately from fresh starts. Inspect the arch, Belfry and updated mist ridges on seeds 32–35 for blocked sightlines, visible patrol spawns and mountain seams. Save matched captures.
- [ ] **Verify the Linux package.** Follow the QA runbook for a fresh build, co-op smoke test and package. Launch the staged game interactively with sound, inspect menu, inventory and forge readability, then return to menu. Attach run IDs, captures and human review separately.

The December 18 co-op smoke test passed (`c6264a0e0dd143e7b7d91ffb9d2beaad`). Its coverage ends before the interactions and fights above. Highlands Opening passed separately in `11112222333344445555666677778888` after earlier runs rejected their launch conditions.
