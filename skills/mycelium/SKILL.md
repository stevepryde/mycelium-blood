---
name: mycelium
description: Create, repair or upgrade Mycelium games. Use the installed project skill for everyday development.
---

# Mycelium integration

1. Locate `engine.ron`. Read project rules, annotations, roles and pins. Check `blood pkg why`. Identify custom shells and handwritten adapters. [Build the matching CLI](../../docs/README.md#bootstrap).
2. Create with `myce new <dir> --engine <url|path>`. A URL pins Git packages. A path copies a snapshot. For existing games run `myce init` without creation flags. Review the diff. Keep local CLI paths, roles, adapters, renderer, routes and budgets outside managed blocks. Rerun to confirm stability.
3. For [upgrades](../../docs/README.md#updating-an-existing-game), compare a matching starter. Preserve custom code and [renderer parity](../../docs/README.md#game-owned-renderers). Rebuild hosts and plugins together.
4. Follow the game's `.agents/skills/mycelium/SKILL.md`. Run `myce status`, reuse or start `myce dev`. Match `.mcp.json`, editor registration and Director routing to this checkout and thread. Use T3 MCP tools for authorized registration. Protect credentials.
5. Discover tools with `myce tools [name]` or call `myce call <name> '<json>'`. Verify a real logic reload in the same process and inspect the result through [Director](../../docs/mcp-and-director.md). Leave sessions running.
