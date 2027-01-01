# Agent hub

A local page to start, watch, message and stop Claude, Codex and Gemini agents on Duck, and to run the project's checks as pipelines.

Run `python3 -B Tools/agents/hub.py`, then open http://127.0.0.1:4700. It needs Python and whichever of `claude`, `codex` and `agy` (Gemini) you use, already signed in.

- **New folder** agents work in `Saved/worktrees/hub-*` on a `hub/*` branch and leave changes uncommitted for you to review and merge.
- The hub refuses a second agent in the same folder, on the same claimed paths, or with the Unreal editor. Claims are checked at launch and told to each agent; Project lists files changed in more than one folder.
- **Pipelines** run the jobs in `pipelines.json` on any worktree, stage by stage: a failed stage stops the later ones. Unreal jobs run one at a time. They check uncommitted changes too. A new agent can run a preset by itself when it finishes, and a failed job can be sent back to it.
- **Work map** shows what was done as cards on a canvas, for hub agents and for Claude, Codex or Gemini (`agy`) sessions used in the last day. It also appears inside each pipeline. Cards come from recorded edits, commands and messages (`steps.py`); files edited through shell commands are estimated from the command text. Hub agents name their own milestones with `STEP added: ...` lines. **Name with AI** sends the untitled steps to Claude Haiku, only when clicked. **Save for Obsidian** downloads a `.canvas` file.
- **Recorded pipelines:** builds and tests that any AI runs in a terminal appear by themselves (`runs.py` reads `Saved/DuckQA` in every worktree and Unreal's build logs, last 3 days). Runs in one folder less than 20 minutes apart form one pipeline; the newest result of each test counts.
- **Terminal sessions:** shown as Working, Your turn or Idle, with the helper agents they started. Reply in the terminal.
- **Tokens:** showing the site uses none. Lists, maps, pipelines, diffs and plan usage are plain code reading local files and each tool's own status command (`usage.py`). Only these run an AI: starting or messaging an agent, reviews, **Ask agent to fix**, **Name with AI**, and the manager, whose 30-minute check is off unless you turn it on.
- **Mark done** removes a hub worktree only if it has no uncommitted work. The branch is kept.
- Terminal sessions are shown read-only. Skills are saved in `.agents/skills`.
- Closing the hub does not stop agents; it picks them up again when restarted. State and raw output are in `Saved/AgentHub` (not in git).
- It can run commands on your PC, so it only listens on 127.0.0.1. Do not expose the port publicly.

The page is Preact with htm in `web/`, with no Node and no build step: edit `web/app.js` or `web/style.css` and reload. Restart the hub after changing Python.

Tests: `python3 -B Tools/agents/test_hub.py` (fake CLIs, no AI usage).
