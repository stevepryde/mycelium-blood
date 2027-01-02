# Director controls and playbooks

## Native Director controls

[Input routing](../pkg/client_dev/src/dev_session.blood) · [Editor](../pkg/director/src/editor.blood) · [Selection](../pkg/director/src/state.blood) · [History and captures](../pkg/client_dev/src/interaction.blood)

**Tab** enters Director and pauses standalone play. Multiplayer continues. **Cmd+Tab**, **Ctrl+Tab** and **Alt+Tab** never toggle Director. Switching away releases held actions and pointer capture immediately.

Director takes input while the game HUD and menus remain visible underneath. **Game paused** means the game was already paused or has its own pause active. **Paused** means Director paused a running game. **Space** plays or pauses the simulation. **Esc** backs out one layer at a time. Finish or dismiss an open draft before using **Tab** to return to play with the previous pause state. While typing, use the on-screen buttons for camera and selection actions.

| Action | Controls |
| --- | --- |
| Fly | Hold the right mouse button to look. Use **WASD** to fly, **Q/E** to descend or rise, **Shift** for 4× speed and the wheel to change speed. |
| Select | Click a surface to open Compose. **Shift-click** toggles additional targets. **Inspect** shows the last pin's name, local coordinates and available entity ID. **Focus** glides toward the first pin. **Teleport** moves the local player or active camera to that surface in live standalone play. In Detail, use **F** or **T** for the same actions on a saved pin. |
| Mark an area | Choose **Area** or press **Z**, choose **Box** or **Cylinder**, then drag between two hits. Adjust dimensions in the draft. Pins and zones become persistent on save or send. |
| Display | **?** or **F1** opens help. **Tools** toggles markers, the game HUD and the last agent view (**P**). Open **Diagnostics** for ticks, input ownership, hitches and build errors. **H** hides or restores only Director controls. Hiding the game HUD in **Tools** lasts until you exit Director. |
| Tune | **F2** or **Tools → Live tuning** opens the drawer. Scrub values, toggle switches or select options. **Commit to Source** writes dirty values and **Revert** restores source values. |

### Compose, detail, edit and reply

Use **Ctrl** or **Cmd** for shortcuts. **Shift+Enter** inserts a line break. Drag or use **Shift+arrows** to select text. **Ctrl+A/C/X/V** selects all, copies, cuts or pastes. **Ctrl+Z** undoes up to 32 draft edits. Native [clipboard access](../pkg/host_dev/src/clipboard.blood) uses `pbcopy`/`pbpaste`, `wl-copy`/`wl-paste`, `xclip` or PowerShell. Paste accepts up to 1 MiB of UTF-8.

- **Compose** — **Enter** sends an instruction. **Ctrl+S** saves a note and **Ctrl+Shift+S** saves a rule. Both stay in the project for reference.
- **Detail** — Open a pin badge or choose a record in **Notes** (**N**). **Refresh** reloads the shared inbox. **Copy** includes replies, ID and tick. **Delete** removes the entry. Use **Undo** in Notes or **Ctrl+Z** outside text entry to reverse a local annotation change if its revision still matches.
- **Edit** — Change a note or rule. **Enter** keeps its kind, or choose **Save note** or **Save rule** to change it. Saved anchors stay attached.
- **Reply** — Open an instruction and press **Enter** in the reply field to append and send a follow-up. If another writer changed the record, copy the draft, refresh and reopen before retrying.

### Revisit a view or clip

**View** restores the saved camera in the live world, falling back to the first pin when available. **Compare** alternates a saved PNG and the current scene at that viewpoint using **Show current** and **Show before**.

Native dev sessions report active gameplay frames of 50 ms or longer in **Diagnostics** and `build_status.runtime_diagnostics`, at most once per second. The likely cause uses measured simulation and render time, upload volume and available GPU timings. Unaccounted time includes presentation and host scheduling. Hosts that advance gameplay or hydrate media before stepping can call `DevSession.record_frame_work(sim_ms, hydrate_ms, sim_ticks)` before each frame. Set `DevSession.hitch_threshold_ms` to adjust the threshold.

History starts off. Turn on **Tools → Record history** before the event you want to inspect. Turning it off discards the recorded window. Saved tapes remain available.

Drag the timeline through up to 60 seconds of read-only history. Blue marks show events, gold marks show annotations and green bars show clips. **Left/Right** steps one tick, or one second with **Shift**. **Space** plays or pauses. Cycle replay speed from 0.25× to 2×. **Latest** returns to the live tick and leaves standalone paused.

Choose **Select clip**, then drag a range. **Save clip** creates a session bookmark such as `@clip_1`. **Annotate** attaches the interval to a draft. Save writes the annotation and available tape first. Workers add the view and pin thumbnails under `.mycelium/annotations/<id>/` while play continues. A capture failure leaves the annotation available. For a range crossing a world edit, choose a shorter interval on one side of the edit. **Replay** uses the archived tape when present. Without one, replay requires the original bookmark and retained history.

## Browser Director

Run `myce dev --web` or use `myce dev --web --no-open` and open the exact printed URL directly in a top-level tab. The host supplies the launch proof once in the page. The tab keeps it in session storage for reloads. Keep the URL private. Use **Reconnect** after a socket interruption. If the proof is missing or refused, return to the connected tab or rerun `myce dev --web` once it disconnects.

For [multiplayer](README.md#local-multiplayer), configure the browser role before launch. The match continues while the panel is open. You can fly, inspect and annotate. Pause, local history, live tuning and teleport are unavailable in a connected match.

Press **Tab** or choose **Director** to open the [shared inbox](../pkg/dev/src/browser_shell.blood). Local play pauses and Director takes input. **Cmd+Tab**, **Ctrl+Tab** and **Alt+Tab** leave Director unchanged. **Shift+Tab** moves focus backward in the browser. Use the same send, save and newline shortcuts as native. Select a record to edit or reply. **Copy thread** includes replies, the annotation ID and tick.

- **Fly** moves independently with **WASD**, **Q/E**, **Shift** to boost, right-drag or arrows to look, and the wheel to change speed. **Done** holds that view while you work. **Player view** restores the gameplay camera. **Pause game** keeps a local game paused after closing the panel.
- **Add pin** highlights and picks a visible opaque or masked WebGPU surface. Shift-click to toggle several targets. For keyboard selection, use arrows and **Enter**, holding **Shift** for single-pixel steps. **Zone** accepts a click or a drag between surfaces. Choose a cylinder or box and edit its size in metres.
- **Tools** can show saved pins, inspect an entity, hide the game HUD until you close Director, or teleport the local player to a selected surface in live standalone play. New annotations retain the inspected tick, camera and field of view. **View** restores the saved camera or approaches the first pin.
- Enable **Tools → Record history** before playing. **Timeline** opens read-only local history. Step, scrub or play it at 0.25× to 2×. Choose **Clip start**, move to the other endpoint, then **Save clip** for a session bookmark or **Attach clip** for a draft. **Annotate** starts a note at the inspected tick. **Latest** returns to the live world. Replay requires this tab’s recording and the range to remain in history. A reload ends that recording.
- **F2** or **Tune** shows live standalone controls. A pin can select one component instance. **Revert all** restores mounted resource values and the original instance fields. Browser edits are temporary. Use the native Director for source commits, screenshot comparison and archived tape playback.

**Undo** reverses the last saved change in the connected session. **Cancel** discards the draft. **Close** or **Esc** from the inbox returns to play. A pending build reload waits for draft text and attachments to be saved or cancelled.

## Playbooks

- **Visual defect** — Read focus, capture `rgb` and `annotated`, pick a pixel and inspect lineage. Edit the owning prefab, stamp or generator. After a successful reload, repeat the pose and use `before_after` if the cached frame is still available.
- **Simulation defect** — Fork the inspected tick, reproduce with a sequence, stop on a predicate and read the trace. Save a tape when useful, dispose of the fork, then replay against the fix. Use `sim_batch` for seed-sensitive behavior.
- **Tune a value** — Test `set_tuner` on a fork, dispose of it, then present the live fields for selection. Review `dirty_tuners` before an authorized commit. Regenerate and check the source diff.
