# Performance and budgets

## Measure the connected frame

Require zero steady-state heap allocations and GPU resource creation, including movement and Director requests.

- Fix device, resolution, preset, seed and route. Compare idle, turning, first step, sustained travel, combat and streaming. Verify displacement and heading. Toggle expensive effects from the same view.
- Measure the visible connected client from input through settlement and control traffic. Count worker allocations separately. Confirm Director updates arrive.
- Compare cold and warm runs, paced and uncapped. Separate CPU, GPU, queue waits and pacing. Report median, p95, worst and over-budget frames, allocations, uploads, resource creation and pipeline misses. Inspect spikes. Retest without instrumentation.

## Keep work proportional to changes

| Change | Work |
| --- | --- |
| Camera | Retain meshes and materials. Upload only new or revised content. |
| Tick | Borrow rows and candidates. Reuse query scratch. Invalidate paths on walkability changes and handles on reload, rewind or swap. |
| First action | Preload delayed sounds and effects. Reserve event queues and HUD slots. |
| Prop | Update transforms. Use `Mesh3d.moving_structure` for room occlusion changes. Select direct shadows separately. |
| Water height | Preserve `WaterField3d` identity, `reset_revision`, footprint and displacement bounds while valid. |
| Retirement | Disable draws and shader preloads before releasing inputs. Test reload on both sides. |

## Benchmarks and profiles

In `pkg/game_logic/src/*_bench.blood`, define `pub fn bench_motion(mut b: std.perf.Bencher) -> u64`. Warm once, perform one operation per `while b.step()`, consume with `.black_box()` and return a stable per-operation checksum. Release owners. Test warmed operations with a private `@budget(max_heap_allocs: 0, max_buffer_copies: 0)` wrapper. Verify the workload actually ran.

```sh
mkdir -p out
myce bench motion --samples 5 --save ./out/motion.json
myce bench motion --samples 5 --compare ./out/motion.json
blood profile ENTRY --alloc --save ./out/profile.json
blood profile ENTRY --alloc --compare ./out/profile.json
blood profile ENTRY --static
```

Use a finite deterministic entry point. Interleave comparisons on one machine. For native PGO build with `--release --opt 3 --pgo generate`, exercise representative routes, merge with matching `llvm-profdata merge *.profraw -o out/game.profdata` and export with `--pgo out/game.profdata`. Keep profiles local.
