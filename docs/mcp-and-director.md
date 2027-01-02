# MCP and Director Mode

- [Entities, spatial queries and captures](inspection.md)
- [Playtests and tapes](playtests.md)
- [Director controls and playbooks](director.md)

Use the HTTP endpoint printed by `myce status` (normally `http://127.0.0.1:7801/mcp`). For JSON-RPC `tools/call`, pass `params` as `{"name":"list_processes","arguments":{}}`. Check `result.isError`. Host replies include `structuredContent`. Game replies use `content` text blocks containing JSON or PNG image blocks.

Discover the current inventory with `myce tools` or MCP `tools/list` whenever you attach. Read the schema with `myce tools <name>` and call through your MCP client or `myce call <name> '<arguments>'`, replacing the placeholder with a JSON object. Both CLI commands use the running checkout's verified host. For example, `myce call read_logs '{"process":"standalone","tail":5}'` fetches recent output.

The [host](../pkg/dev/src/mcp.blood) adds supervision and export tools to the [protocol definitions](../pkg/protocol/src/tools.blood) and replaces the annotation definitions. Use the running host’s schemas for the current set of tools and arguments. Below, `?` marks optional inputs and `=` gives defaults. Names, slugs, paths and process IDs are strings. Use raw unsigned 64-bit entity numbers without rounding.

## Host supervision

| Tool | Arguments and effect |
| --- | --- |
| `list_processes` | `{}` → roles and processes. Use `id` as `process` when selecting among running instances. `connected` reports the game socket. `director_bound` reports whether a T3 thread was selected. |
| `start_process` | `role`, `name?` (process ID, 1–64 ASCII letters, digits, hyphens or underscores), `headless=false`, `director_thread?` (except server). Reuses a running instance by ID and role. Unnamed clients get `client-1`, `client-2`, etc. |
| `stop_process` | `process?`. Stop one instance and keep its logs. |
| `restart_process` | `process?`. Restart with the same instance ID and data directory. |
| `build_status` | `{}` → build, diagnostics, reload and fault information. Fix failed builds before forwarding game tools. |
| `read_logs` | `process?`, `tail=200` (unsigned), `errors_only=false`. |
| `export_game` | `target` is `native`, `macos-app`, `web` or `server`. Writes a release. |

## Shared annotation queue

Read [project notes](../pkg/dev/src/annotations.blood) before editing. Offline, read `world.annotations.json`. Preserve human text and spatial references. Use MCP to serialize writes. On revision conflict, reload the record and reassess.

| Tool | Arguments |
| --- | --- |
| `list_annotations` | Optional `id`, `kind` (`note`, `rule`, `instruction`), `status` (`saved`, `queued`, `working`, `needs_input`, `ready`, `resolved`), `entity`, `pin`, `lineage` and `near:{"pos":[x,y,z],"radius":r}` in global coordinates. |
| `add_annotation` | `text`, `kind="note"` or `"rule"`, `process?`. Host assigns the ID. Optionally choose one anchor source — `from` (existing annotation ID), `pos` (global triple), `entity`, or a combination of bookmark names `pin`, `zone`, `clip`. |
| `update_annotation` | `id`, `revision` (current unsigned integer), optional `text` for agent notes/rules, nonempty `reply` or `status`. Only active instructions accept `working`, `needs_input` or `ready`. |
| `delete_annotation` | `id` and current `revision`. Only agent-authored notes and rules can be deleted. |

Work only on the instruction assigned to you. Set `working` when starting. Reply with a specific question and `needs_input` when blocked, or evidence and `ready` when done. Leave `resolved` to the owner. Fetch the current revision before each update.

### Connect Director to T3 Code

Run `myce dev` or `myce dev --web` from the intended T3 thread in the game checkout. [myce](../pkg/myce/src/attach.blood) passes `T3CODE_THREAD_ID` on launch and reattach. For MCP, call `start_process` with `{"role":"standalone","director_thread":"<thread-id>"}`. Thread IDs accept 1–256 ASCII letters, digits, dots, underscores and hyphens, with no leading hyphen. Omit the thread to keep an existing binding or inherit the supervisor's launch thread for a new game. The server has no Director.

The [supervisor](../pkg/dev/src/director_route.blood) uses `T3CODE_CLI_PATH` if set at startup. Otherwise it prefers `~/.t3/bin/t3` and falls back to `t3` on PATH. It checks the project and worktree before delivery. To switch threads on a running game, finish work and drain the old queue, then repeat the launch command from the new thread. Both threads must be reachable.

| What you see | What to do |
| --- | --- |
| **Agent busy** or waiting count | Leave the supervisor running. It delivers one turn at a time per thread across games. Busy threads and temporary CLI outages hold pending work. |
| **Needs input** | Open the instruction and **Reply** from a game bound to the asking thread. Replies made while offline travel together in order. An answer to a pending T3 question takes precedence over queued work. A question posted through MCP can outlive a completed turn. Replies return to the original thread. Check T3 directly if the question belongs to another turn or multiple requests are pending. |
| **Ready** | Review the reply and change, then **Resolve** or **Reply** to follow up. |
| **Queued** after an unbound launch, full queue or host restart | The record survives in `world.annotations.json`. Reattach to the intended thread, check T3 and use **Retry** if still needed. Reopening the inbox, undoing a change and restarting the supervisor never submit saved records. |
| Delivery uncertain or disconnected during submission | Check the inbox and T3 before resending. An interrupted CLI may already have sent the message. The host never repeats an uncertain send automatically. |

Only **Send**, **Reply** and **Retry** request delivery. The host accepts up to 256 outstanding submissions and a 1 MiB prompt including annotation context. A queued status alone does not confirm receipt. Undo and Delete cannot recall a turn that reached T3.
