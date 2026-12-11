"""
Antigravity run_workflow script: Batch-design, icon-generate, and balance-audit
new roguelike Relics for Duck in parallel.

Run via Antigravity `run_workflow` tool:
    run_workflow(
        ScriptPath="/home/gilad/Projects/Duck/Tools/workflows/batch_relic_pipeline.py",
        Args={"themes": ["Storm", "Molten", "Glacial", "Vampiric", "Co-op Aura"]},
        Description="Batch design and balance-audit Duck roguelike relics"
    )
"""
import json
from pathlib import Path

themes = args.get("themes", ["Storm", "Molten", "Glacial", "Vampiric"])

RELIC_SCHEMA = {
    "type": "object",
    "properties": {
        "id": {"type": "string"},
        "display_name": {"type": "string"},
        "rarity": {"type": "string", "enum": ["Common", "Uncommon", "Rare", "Epic", "Legendary"]},
        "stacking_mode": {"type": "string", "enum": ["Linear", "Hyperbolic", "Logarithmic"]},
        "proc_type": {
            "type": "string",
            "enum": [
                "None", "ChainLightning", "ExplosiveNova", "VampiricHeal",
                "TempFrenzyBuff", "HomingMissiles", "FrostZone", "GrantBarrier"
            ]
        },
        "proc_chance": {"type": "number"},
        "base_value": {"type": "number"},
        "per_stack_value": {"type": "number"},
        "coop_synergy_note": {"type": "string"},
        "icon_prompt": {"type": "string"},
    },
    "required": [
        "id", "display_name", "rarity", "stacking_mode", "proc_type",
        "proc_chance", "base_value", "per_stack_value", "coop_synergy_note", "icon_prompt"
    ],
}

phase("Design Relics in Parallel")
log(f"Fanning out relic design across {len(themes)} themes: {themes}")

designed = await parallel(
    themes,
    lambda theme: agent(
        prompt=(
            f"Design one exciting, balanced co-op roguelike Relic for Duck matching the theme '{theme}'. "
            f"Read Source/Duck/DuckTypes.h and Source/Duck/Items/DuckRelicData.h so values match our exact types. "
            f"Include a strong co-op synergy hook and a concise icon_prompt."
        ),
        schema=RELIC_SCHEMA,
        role=f"Relic Designer ({theme})",
        type_name="research",
    ),
)

phase("Balance & Synergy Audit")
audit = await agent(
    prompt=(
        "Review these candidate Relics for Duck (online co-op roguelike) for power creep, "
        "stacking edge cases (1, 5, and 15 stacks), and co-op fun. Return adjusted specs and a brief summary.\n\n"
        + json.dumps(designed, indent=2)
    ),
    schema={
        "type": "object",
        "properties": {
            "summary": {"type": "string"},
            "relics": {"type": "array", "items": RELIC_SCHEMA},
        },
        "required": ["summary", "relics"],
    },
    role="Balance Auditor",
    type_name="research",
)

out_path = Path(WORKSPACES[0]) / "AssetsStaging" / "Data" / "RelicBatchSpec.json"
out_path.parent.mkdir(parents=True, exist_ok=True)
out_path.write_text(json.dumps(audit, indent=2) + "\n")
log(f"Wrote audited relic batch to {out_path}")
print(audit["summary"])
