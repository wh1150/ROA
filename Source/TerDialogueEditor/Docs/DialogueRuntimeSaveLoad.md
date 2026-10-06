# Dialogue runtime Save / Load

`UTerDialogueRunner::CaptureSnapshot` and `RestoreSnapshot` store a checkpoint of an
already compiled Dialogue. They do not save the source JSON, create SaveGame slots,
or replace the game's player/world save system.

## Blueprint flow

1. Add a variable of type **Ter Dialogue Snapshot** to your `SaveGame` Blueprint.
   For C++, use `UPROPERTY(SaveGame) FTerDialogueSnapshot Dialogue;`.
2. While the runner is waiting on a Line or Choice, call **Capture Snapshot**.
   Save its output only when the returned bool is true; otherwise inspect `Out Error`.
   Use the normal Unreal `SaveGameToSlot` / `AsyncSaveGameToSlot` API.
3. Load the game save and restore the player/world state first. Create the runtime
   Dialogue context, attach the current Target Actor and Action Handler, and register
   Providers under the same stable IDs/classes. Wait until Localization String Tables
   are ready.
4. Create the runner, bind `OnLineReady`, `OnChoicesReady`, and `OnDialogueFailed`,
   then call **Restore Snapshot** with the loaded snapshot and reconnected context.
   Do **not** call `StartDialogue` first: that would execute the entry flow again.
5. A true return means the restore was accepted. Unloaded script assets load
   asynchronously; `GetState` is `Loading` until the presentation or failure event.
   Already loaded assets can publish the event before the call returns.
   A false return includes `Out Error`. Synchronous validation rejection leaves the
   existing session unchanged; an accepted asynchronous restore has already replaced
   the session and can subsequently fail through `OnDialogueFailed`.

## Saved state

- Snapshot version and persistent script object paths, Dialogue IDs, active Node IDs.
- Full Sub-Dialogue return stack (up to the runner's existing 32-frame limit).
- Runtime graph fingerprints. Changes to graph, bindings, timing, or text references
  reject an old checkpoint instead of resuming a different action/branch silently.
- The active Line/Choice boundary and remaining timed-line duration. Restored timed
  lines still block click-based advancement; an expired duration advances next tick.
- Dialogue-local tags and registered `UTerDialogueValueMapProvider` maps, preserving
  `FText`, `int64`, `double`, and `ENKMTextGender` values.

No Action is replayed on restoration. A later user Continue/Choice executes only
the subsequent flow. Loading, in-flight Actions, stopped/completed/failed sessions,
and unsaved/transient script assets are not checkpointable. Save after an Action
reaches a Line/Choice, or have the game's save policy defer the save request.

## Ownership and compatibility

- Generic gameplay Providers, Actor/ASC state, Action Handler state, audio playback
  position, typewriter/UI animation state and pending request IDs are **not** saved.
  A ValueMap subclass stores its inherited local map, not arbitrary extra properties.
  Save gameplay-owned data with the game and reconnect it before restore.
- Local ValueMap Providers must be re-registered with the same ID and exact class.
  Their values are replaced by the checkpoint. Invalid providers, duplicate keys,
  changed graphs, and failed text formatting are rejected; temporary values/tags
  are rolled back on synchronous preflight failure.
- Texts/Choice labels are resolved again from String Tables using the current
  Localization state, rather than saving already rendered translations. Updating
  a translation does not invalidate the graph fingerprint.
- Script assets referenced by saves must be included in the game's cook, including
  Sub-Dialogues. A save file soft path alone does not make an asset cookable.
  Asset renames/removals, graph updates and future snapshot versions require an
  explicit game-specific migration or restarting that Dialogue; there is no
  automatic node-name guessing or Action retry.
- Call these APIs on the game thread. Restore outside runner event dispatch.
  Provider resolution should remain side-effect-free. Use `StopDialogue` to cancel
  a pending restore; late load/action/timer completions cannot release its new session.

## Regression checks

Run `Automation RunTests Ter.Dialogue.Save` in `TerGameEditor` for persistent asset
round trips, nested return stacks, SaveGame/property-filtered serialization, rollback,
timers, Action safety and asynchronous disk reload. Fixtures create and clean only
GUID-scoped `Content/__TerDialogueSnapshot_*` test assets.

Editor/headless automation and a non-editor game-target build do not replace a
shipping build cook/package smoke test on the actual game save/UI implementation.
