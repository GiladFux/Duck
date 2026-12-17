---
name: ue-gameplay-abilities
description: "Use for Unreal Engine GAS in C++: UGameplayAbility, UGameplayEffect, UAttributeSet, AbilitySystemComponent, ability tasks, tags, and Gameplay Cues."
---

# UE Gameplay Abilities (GAS)

Duck GAS lives in `Source/Duck/GAS/` (ASC on `ADuckPlayerState`; use stable `SetByCaller` effects for replication). Reference notes below target UE 5.8—verify unfamiliar APIs against local **UE 5.9** headers.

**Token rule:** Do not read `references/full-guide.md` whole. Open only the exact line range for the section you need.

## Section Index

| Topic | Reference |
|---|---|
| GAS Architecture | `references/full-guide.md` (`L24-L35`) |
| ASC Ownership and Initialization | `references/full-guide.md` (`L36-L98`) |
| Gameplay Abilities | `references/full-guide.md` (`L99-L218`) |
| Ability Tasks | `references/full-guide.md` (`L219-L256`) |
| Gameplay Effects | `references/full-guide.md` (`L257-L293`) |
| Attribute Sets | `references/full-guide.md` (`L294-L358`) |
| Tags in GAS | `references/full-guide.md` (`L359-L391`) |
| Gameplay Cues | `references/full-guide.md` (`L392-L431`) |
| Project Settings | `references/full-guide.md` (`L432-L435`) |
| Deprecated — do not use | `references/full-guide.md` (`L436-L455`) |
| Common Mistakes | `references/full-guide.md` (`L456-L475`) |

**Deep-dive references:** `references/ability-task-reference.md`, `references/gameplay-effect-reference.md`, `references/gas-setup-patterns.md`
