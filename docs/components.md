# Components, events and tuners

## Typed component access

Use the component type in game logic. After adding a field such as `stamina: u32 = 2`, run `myce gen`. It updates the layout, default bytes and scratch sizes together. Code that reads or writes the component needs no buffer edits.

| Operation | Game component | Engine component |
| --- | --- | --- |
| Read one entity | `Reserve.get(world,id)` | `mycelium.api.Transform3d.ROWS.get(world,id)` |
| Queue an insert or replacement | `value.insert(world,mut q,id)` | `mycelium.api.Transform3d.ROWS.insert(world,mut q,id,pose)` |
| Queue removal | `Reserve.remove(world,mut q,id)` | `mycelium.api.Transform3d.ROWS.remove(world,mut q,id)` |
| Read matching entities | `Reserve.each(world,visit)` | `mycelium.api.Transform3d.ROWS.each(world,visit)` |
| Edit matching entities | `Reserve.each_mut(mut world,visit)` | `mycelium.api.Transform3d.ROWS.each_mut(mut world,visit)` |

`get` returns `.None` if the component is unregistered or the entity lacks it. Queries visit each match in host page order. Unregistered components have no matches and queue no changes. Use `each` with a nested `get` to filter on another component or to queue structural changes.

```blood
Reserve.each(world,{ id,reserve =>
    if reserve.charges == 0 && SampleActor.get(world,id).is_some() {
        Reserve.remove(world,mut q,id)
    }
})
```

Queued changes become visible at the phase barrier. To update existing rows immediately, use `each_mut`. The callback borrows the world exclusively. Read input and tuning before the visit. Keep entity lookups or structural edits that require the same world in a separate read pass.

```blood
Reserve.each_mut(mut world,{ _,mut reserve =>
    if reserve.charges < reserve.capacity.maximum { reserve.charges += 1 }
})
```

## Events, intents and global tuners

| Directive | Queue a value | Read from the world |
| --- | --- | --- |
| `@event` | `event.emit(mut q)` | `Charged.each(world,{ event => ... })` |
| `@intent` | `intent.send(player,mut q)` | `Spend.each(world,{ player,intent => ... })` |
| `@tune` | `rules.write(mut q)` | `ChargeRules.get(world) ?? ChargeRules {}` |

The next phase sees queued changes. Event and intent readers visit matching payloads, including empty markers. An intent carries the player ID separately. Validate the sender and request on authority. Reading does not consume a message; events and intents expire at the end of the tick, so emit or send them in an earlier phase than their readers.

In `mycelium.api`, use `CollisionEvent3d.each`, `CrushEvent3d.each` and `PlaySoundEvent.each` the same way. A `PlaySoundEvent` also supports `emit`. The [courtyard systems](../examples/showcase/pkg/game_logic/src/game.blood) show one-shot audio.

Use `Environment3d.TUNER`, `GraphicsSettings3d.TUNER` and `AudioSettings.TUNER` for global settings. Each offers `.get(world)` and `.write(mut q,value)`. For example, read the current mix, edit one field and queue the whole row. A per-entity `.ROWS` override still takes precedence.

```blood
if mycelium.api.AudioSettings.TUNER.get(world) is .Some(mix) {
    mix.music_volume = 0.5
    mycelium.api.AudioSettings.TUNER.write(mut q,mix)
}
```
