---
name: ue-niagara-effects
description: "Use for driving Niagara VFX from Unreal Engine C++: spawning systems, User parameters, data interfaces, Data Channels, pooling, and completion callbacks."
---

# UE Niagara Effects

Duck VFX assets live in `/Game/Duck/VFX/` and bursts in `Source/Duck/Combat/DuckVfxBurst.*`. Reference notes below target UE 5.8—verify unfamiliar APIs against local **UE 5.9** headers.

**Token rule:** Do not read `references/full-guide.md` whole. Open only the exact line range for the section you need.

## Section Index

| Topic | Reference |
|---|---|
| System and Component Model | `references/full-guide.md` (`L29-L51`) |
| Spawning Systems | `references/full-guide.md` (`L52-L115`) |
| Lifecycle Control | `references/full-guide.md` (`L116-L135`) |
| Setting User Parameters | `references/full-guide.md` (`L136-L176`) |
| Data Interfaces | `references/full-guide.md` (`L177-L234`) |
| Custom Data Interfaces | `references/full-guide.md` (`L235-L238`) |
| Niagara Data Channels | `references/full-guide.md` (`L239-L296`) |
| Completion Callbacks | `references/full-guide.md` (`L297-L367`) |
| Simulation Caches | `references/full-guide.md` (`L368-L392`) |
| Lightweight Emitters | `references/full-guide.md` (`L393-L398`) |
| Component Pooling | `references/full-guide.md` (`L399-L417`) |
| Scalability and Tick Behavior | `references/full-guide.md` (`L418-L441`) |
| Build Setup | `references/full-guide.md` (`L442-L449`) |
| Deprecated — do not use | `references/full-guide.md` (`L450-L463`) |
| Common Mistakes | `references/full-guide.md` (`L464-L479`) |

**Deep-dive references:** `references/niagara-data-interfaces.md`, `references/niagara-parameter-types.md`
