---
name: ue-networking-replication
description: "Use for Unreal Engine multiplayer C++: property replication, OnRep, RPCs (Server/Client/NetMulticast), authority, relevancy, dormancy, and FastArray."
---

# UE Networking & Replication

Duck is server-authoritative; replicate persistent state and use unreliable multicasts or Gameplay Cues for cosmetics. Reference notes below target UE 5.8—verify unfamiliar APIs against local **UE 5.9** headers.

**Token rule:** Do not read `references/full-guide.md` whole. Open only the exact line range for the section you need.

## Section Index

| Topic | Reference |
|---|---|
| Net Roles, Net Modes and Authority | `references/full-guide.md` (`L30-L60`) |
| Property Replication | `references/full-guide.md` (`L61-L139`) |
| Lifetime Conditions | `references/full-guide.md` (`L140-L177`) |
| Push Model | `references/full-guide.md` (`L178-L214`) |
| Fast Array Serialization | `references/full-guide.md` (`L215-L245`) |
| Remote Procedure Calls | `references/full-guide.md` (`L246-L276`) |
| Ownership, Relevancy and Dormancy | `references/full-guide.md` (`L277-L304`) |
| Subobject Replication | `references/full-guide.md` (`L305-L338`) |
| Physics Replication | `references/full-guide.md` (`L339-L349`) |
| Iris Replication System | `references/full-guide.md` (`L350-L367`) |
| Replication Graph | `references/full-guide.md` (`L368-L399`) |
| Net Driver and Connections | `references/full-guide.md` (`L400-L424`) |
| Deprecated — do not use | `references/full-guide.md` (`L425-L443`) |
| Common Mistakes | `references/full-guide.md` (`L444-L465`) |

**Deep-dive references:** `references/replication-patterns.md`, `references/rpc-decision-guide.md`
