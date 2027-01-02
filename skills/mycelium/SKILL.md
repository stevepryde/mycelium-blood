---
name: mycelium
description: Create, recognize, repair, upgrade and run Mycelium games in Blood. Use for engine.ron workspaces, myce development, hot reload, renderer integration, Director, MCP and supervised playtests.
---

# Mycelium for Blood

Use this skill to integrate Mycelium with the project in front of you. The game owns its launch roles, renderer and build choices. Keep durable project details in the game repository so a new agent can resume with no chat history.

## Discover the project

1. Find the game root from `engine.ron`, `workspace.blood`, and the owning Git checkout. Read its instructions, annotations, package graph and launch roles. Check the Blood version and the actual engine revisions with `package.lock` and `blood pkg why`. Distinguish Git pins from a local engine and generated adapters from handwritten ones.
2. Use the matching Blood CLI. From the matching engine checkout, `mkdir -p out && blood build myce.main -o out/myce` builds it. Run that binary from the game root. Inspect the [CLI guide](../../docs/README.md) for SGL compiler and SDK requirements. If installed separately, open these paths from the corresponding engine checkout.
3. If the game already has `.agents/skills/mycelium/SKILL.md`, read it. Run `myce status` before starting anything. Match the returned endpoint to this checkout, especially with simultaneous worktrees. Preserve live sessions and human edits.

## Initialize or upgrade

- For a new game, use `myce new <dir>` with the intended engine source, or `myce init` in an empty project. A Git URL pins published packages. A path copies a local snapshot. Respect the project's source policy. For existing games, run `myce init` from the directory containing `engine.ron` without creation flags. It refreshes managed integrations and preserves the game code.
- Read the diff. Resolve duplicated or stale instructions in context. Keep the project's working CLI path or discovery rule, native tools, web and server roles, required launch flags, custom adapters, gameplay and rendering entry points, test commands and task-specific constraints outside the managed blocks. Preserve other servers, unrelated team guidance, notes and file permissions. If markers conflict, understand who owns the content before merging. Run init again to verify the result is stable.
- For a dependency upgrade, follow [the upgrade notes](../../docs/README.md#updating-an-existing-game). Update the requested pins and regenerate the lock. Diff the matching starter against each maintained shell and adapt only relevant changes. Do not overwrite bespoke clients, game systems or hand-authored hot adapters. Keep the host and logic plugin on compatible ABIs. For a game-owned SGL renderer, use one session factory for native, web and dev through `DevSession.with_client`. Use the same renderer for play, load, Director, capture, scene reset and hot reload. Review [renderer integration](../../docs/README.md#game-owned-renderers).
- Match the project's `.mcp.json` and editor's registered Mycelium HTTP endpoint to `myce status`. Use the editor's project-scoped integration interface when necessary. In T3 Code use its MCP server tools for authorized registration, and verify Director routing to the active thread. Never print session credentials. Avoid changing unrelated workspaces.

## Prove the running workflow

1. Use the installed project skill for normal work. Reuse the running game or launch `myce dev`. Discover live tools on attach and on resume through MCP `tools/list` or `myce tools`. Inspect individual inputs with `myce tools <name>`. If a client caches schemas or lacks a tool, use `myce call <name> '<JSON object>'` from the checkout. Consult [Director tools](../../docs/mcp-and-director.md) for semantics and role limits.
2. Call `list_processes`, `build_status` and `list_annotations`. Check the correct role, data directory, PID, connection, generation and diagnostics. Follow the current human submission and its revision only. For selections, use `get_director_focus`, inspect lineage and compare the same view with `observe_view`. Run experiments on an isolated `fork_world` target and always `dispose_fork`.
3. Confirm an actual logic change reaches the running process in a newer generation with the same PID. Verify the behavior through the host. Asset changes require the corresponding paths, diagnostics and observable content. Shell changes require a supervised rebuild. Review `read_logs` for runtime faults. Check warm game frames including the control connection. Preserve the play window unless shutdown was requested.
4. Use the [gameplay API](../../docs/gameplay-api.md) and [world and content guide](../../docs/world-and-content.md) as needed. Run targeted probes, tapes and the relevant checks. Record outcomes in the appropriate human instruction and leave resolution to its author.
