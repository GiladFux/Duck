---
name: ue-animation-system
description: "Use for Unreal Engine C++ animation: UAnimInstance, thread-safe updates, montages, anim notifies, curves, blend spaces, and root motion."
---

# UE Animation System

Duck character animations and root-motion dashes live in `Source/Duck/Character/`. Reference notes below target UE 5.8—verify unfamiliar APIs against local **UE 5.9** headers.

**Token rule:** Do not read `references/full-guide.md` whole. Open only the exact line range for the section you need.

## Section Index

| Topic | Reference |
|---|---|
| AnimInstance and Proxy | `references/full-guide.md` (`L24-L205`) |
| Montages | `references/full-guide.md` (`L206-L292`) |
| Anim Notifies | `references/full-guide.md` (`L293-L320`) |
| Animation Curves | `references/full-guide.md` (`L321-L338`) |
| Blend Spaces and State Machines | `references/full-guide.md` (`L339-L369`) |
| Linked Anim Graphs and Layers | `references/full-guide.md` (`L370-L392`) |
| Root Motion | `references/full-guide.md` (`L393-L413`) |
| 5.8 Animation Plugins | `references/full-guide.md` (`L414-L428`) |
| Deprecated — do not use | `references/full-guide.md` (`L429-L448`) |
| Common Mistakes | `references/full-guide.md` (`L449-L464`) |

**Deep-dive references:** `references/anim-notify-reference.md`, `references/locomotion-setup.md`
