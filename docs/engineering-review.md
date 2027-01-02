# Engineering review

Protect output quality first—never weaken review rigor or reasoning effort in
ways that cause extra rework rounds:

1. **Direct Implementer vs. Design Gate:**
   - For **complex rendering, ECS/CoW/hot-reload, physics, worldgen, netcode, or
     ABI architecture**, run a pre-coding **Design Gate (`gemini-4-carbon` at
     `high`, or `gpt-6.3-astra` at `high`/`xhigh`)** to pin down the model,
     invariants, and a **numbered contract checklist (3–6 items per pass)**.
   - For **routine engine wiring, plumbing, or well-specified fixes**, implement
     directly in one warm session without an extra coordinator hop.
   - Keep **`high` effort** for complex Blood engine/rendering/concurrency
     implementation; use `medium` only for straightforward, well-specified
     plumbing (or `gpt-6.2-sol` at `medium` for tightly-scoped mechanical
     checklists), and escalate immediately to `high` on any non-obvious failure.
2. **100% Verbatim Handover + Completion Matrix:**
   - Save the architect's or reviewer's **exact, verbatim** contract, math, and
     blockers to a `.md` file and pass that file path directly—**never summarize
     or paraphrase**.
   - Before declaring an implementation or remediation pass done, the implementer
     must emit a **Completion Matrix** mapping every numbered requirement
     `#1..#N` → exact `file:line` → exact test/assertion name (or `BLOCKED`), so
     nothing is silently dropped before review.
3. **Mandatory Fresh-Context Adversarial Review & Delta Re-Review until `APPROVE`:**
   - For non-trivial rendering, ECS, physics, worldgen, netcode, or engine
     changes, run a **fresh, zero-history adversarial reviewer at `high` effort**
     (`Carbon` for core rendering/physics/math/ABI parity; cross-model `Astra` ↔
     `Neon` for general engine work) scoped to the exact diff range and target
     files—probing invariants, coordinate/precision edge cases, boundary clamping,
     hot-loop CPU/GPU allocations, native vs `wasm32`/WebGPU parity, linear
     ownership/error paths, and test falsifiability.
   - After fixing any blockers, **always run a fresh delta re-review until
     verdict is `APPROVE`**. On any unexpected failure, stop and report the exact
     measurement instead of weakening assertions or improvising patches.
