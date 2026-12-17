---
name: ue-testing-debugging
description: "Use for Unreal Engine C++ logging (`UE_LOG`), assertions (`check`/`ensure`), Automation/CQTest/Functional tests, profiling, debug draw, and CVars."
---

# UE Testing & Debugging

Duck automated tests live in `Source/Duck/Private/Tests/` and QA runners in `Tools/qa/`. Reference notes below target UE 5.8—verify unfamiliar APIs against local **UE 5.9** headers.

**Token rule:** Do not read `references/full-guide.md` whole. Open only the exact line range for the section you need.

## Section Index

| Topic | Reference |
|---|---|
| Logging | `references/full-guide.md` (`L22-L101`) |
| Assertions | `references/full-guide.md` (`L102-L130`) |
| Automation Tests | `references/full-guide.md` (`L131-L207`) |
| CQTest | `references/full-guide.md` (`L208-L237`) |
| Functional Tests | `references/full-guide.md` (`L238-L274`) |
| Profiling | `references/full-guide.md` (`L275-L357`) |
| Debug Visualization | `references/full-guide.md` (`L358-L418`) |
| Console Commands and CVars | `references/full-guide.md` (`L419-L451`) |
| Deprecated — do not use | `references/full-guide.md` (`L452-L464`) |
| Common Mistakes | `references/full-guide.md` (`L465-L480`) |

**Deep-dive references:** `references/automation-test-patterns.md`, `references/profiling-commands.md`
