# Duck workspace

Read GEMINI.md and HANDOFF.md at session start. Use the Windows overrides below on this machine. The handoff backlog is context, not an instruction to change gameplay.

## Manager and workers

For multi-domain work, follow .agents/skills/manager-worker-orchestration/SKILL.md. The main agent coordinates. Assign independent workers in parallel, specifying exclusive paths, shared interface names and verification gates. Read each relevant .agents/skills/<name>/SKILL.md before specialized work.

- Gameplay owns Source/Duck and the DuckEditor build. Use ue-cpp-foundations and the relevant GAS, networking, AI or animation guides.
- Tech art owns /Game/Duck/{Materials,VFX,PCG,UI,Maps} via unreal-mcp. Use ue-tech-art-and-vfx and the relevant Niagara or UI guides.
- Asset pipeline owns Tools/blender, Tools/audio, AssetsStaging and /Game/Duck/{Meshes,Audio,Textures}. Use blender-to-unreal-pipeline and blender-unreal-pipeline.
- After integration, QA runs visual-playtest-qa-loop and ue-testing-debugging for visual, UI or gameplay changes. Report PIE evidence, logs and performance. For setup work, test the actual connections and configuration.

Keep simulation server-authoritative and tuning data-driven. Preserve existing work. Ask before deleting Source/Duck or Content/Duck files, hard resets or forced cleans. Never assume a port check proves the correct editor is connected.

## Windows

- Verify unreal-mcp at http://127.0.0.1:8000/mcp against Duck.uproject and /Game/Duck/Maps/L_DuckArena. Stop PIE before builds. From the root in PowerShell use
  `& "$HOME\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" DuckEditor Win64 Development "-Project=$PWD\Duck.uproject" -WaitMutex`
- Use Blender's bundled Python, `$py = 'C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe'`. For a connection test use `& $py Tools/blender/test_duck_mcp.py`. The Windows blender server runs over stdio. Each client starts a fresh background scene. Explicitly export work before disconnecting. It does not control an existing UI or require port 9876. When native tools are unavailable use the stdio client pattern in the test or run Blender directly with --background --python.
- To register the Windows bridge and session and shell hooks, run `& $py Tools/setup_duck.py` and reopen the project. Use --check for validation without writing. Keep the machine-specific configuration local. The original Linux launcher and add-on remain separate.
