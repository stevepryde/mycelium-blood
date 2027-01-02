# Mycelium

Use `workspace.blood` and `package.lock` for pins. Keep builds, inspection, playtests and exports agent-drivable. Read only the relevant [spec](specs/README.md) or [game guide](docs/README.md). Update changed contracts and [decisions](specs/decisions.md) together. Remove dead paths.

## Engineering

- State the model, invariants and falsifiable prediction before experimenting. Trace ports end to end. Revisit contradictory evidence and remove experiments. Verify isolated and real workloads.
- Implement settled designs directly with a 3–6 item contract. For design gates, handoffs, multi-item changes and nontrivial engine work, follow the mandatory [review rules](docs/engineering-review.md).
- Use Blood for code, RON for content, Slang for shaders and JSON for annotations, MCP and control messages. No embedded scripting. Keep modules focused. Consult `blood guide`, `blood map --sig` and `blood show`. Use `std.SecureMap` for untrusted keys.

## Boundaries

- Keep game logic capability-free. No FFI, GPU, host, audio, input or HTTP dependencies in logic, RON, schema, API, ECS, world or protocol. Keep servers headless and development code out of releases. Follow [architecture](specs/architecture.md) for loader and SGL FFI.
- Keep authoritative state in host ECS pages and arenas. Only values and host handles survive reload. Rebuild hosts and plugins together. Release linear owners even on failure.
- Keep physics and rendering chunk-local. Respect spatial query limits. Use one pinned SGL revision. Land reusable primitives upstream, never vendor. Use the shared TLS layer per D-51.
- Zero steady-state heap allocations or new GPU resources, including movement. Borrow, pool and reuse. Measure [connected frames and worker ticks](docs/performance.md#performance-and-budgets). Guard deterministic systems with state digests and allocation budgets.

## Check

Run `blood check`, `blood lint`, `blood test <package>` or full `blood test`. Verify affected native and WebGPU paths. Keep benchmarks in `*_bench.blood`.
