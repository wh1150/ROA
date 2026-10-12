# Dialogue playback manager

## Implemented foundation

`UTerDialoguePlaybackSubsystem` is created for Game/PIE worlds only. It creates one
`UTerDialogueRunner` per request; runners are not subsystems. `TerDialoguePlay` and
the authored `L_UITest` actor use this entry point. The transient Choice cheat
remains an isolated legacy test harness.

Use `PlayDialogue(FTerDialoguePlayRequest)` in C++/Blueprint. Retain its returned
`UTerDialoguePlaybackSession`; bind `OnStarted` / `OnFinished` immediately. Work
is deferred until the next tick. `OnStarted` is emitted after preparation and
before the first graph node, so line/choice listeners can be bound there.
The handle preserves terminal state/error/runner for inspection, while the
manager removes terminal sessions from its active map.

The request supplies a compiled Script soft reference, a loaded PlaybackPolicy,
an optional Context, a TargetActor, a Player for UI, and an optional Owner.
Supplied Context target must match TargetActor. Game-owned providers should be
registered on Context before playback; `bCreateDefaultProviders` is an explicit
development convenience and never instantiates Actor/component providers.

Create a Data Asset of `TerDialoguePlaybackPolicy` to configure:

- UI widget class, layer tag and presentation options.
- Required action tags whose completion receivers must declare readiness.
- Preparation timeout and explicit replacement of another UI session.

Without UI, no local player is needed. Set the document's **Execution Mode** to
`CinematicOnly` in graph Details (deselect nodes). Schema 7 stores this as
`"executionMode":"CinematicOnly"`; omitted mode preserves ordinary Dialogue.
The manager loads the script first, then skips UI class loading, local-player
requirements and TerUI waiting for CinematicOnly, even if Policy.bShowUI is true.
No widget is pushed and no dialogue UI input focus is taken. Timed Lines can
still emit resolved text and voice; manual Lines and Choices fail compilation.
Sub-dialogues inherit the caller's headless restriction and are checked before
entry. A visible Dialogue cannot call a CinematicOnly asset: start it as a separate
session. This mode does not change cameras, movement input, or other HUD widgets.
Policy.bShowUI=false on an ordinary Dialogue remains the legacy external-input
workflow; it is not a substitute for CinematicOnly validation.

Add **Delay** from the control-flow palette. Set Delay Seconds and connect NEXT.
JSON uses `{"nodeId":"Pause","type":"Delay","seconds":1.5,"next":"End"}`.
Positive delays enter WaitingForDelay and resume using the World's game-time
timer (subject to pause/time dilation); zero follows NEXT immediately. Negative,
non-finite and overflowing durations fail validation. Stop, failure, replacement
and world teardown clear timers; session/node guards reject old callbacks.
Delay is not an Action timeout and does not cancel fire-and-forget receiver work.
Checkpoints remain supported only at stable Line/Choice presentations, not during
Delay. Recompile sources after this schema upgrade; changed checkpoint fingerprints
are explicitly rejected, never silently resumed against changed graphs.

Preparation asynchronously loads Script/UI/default-provider classes and waits
for Localization, TerUI and declared receivers. The current TerUI root supports
only the primary local player; other UI players are explicitly rejected.
Default concurrent UI behavior is rejection. Request IDs cannot be reused during
the same world lifetime, protecting against stale async callbacks.

## Message entry points

Broadcast `FTerDialoguePlayRequest` on `Ter.Dialogue.Play.Request`. Message callers
must set `World` and should generate RequestId before sending. Missing or other
world requests are ignored. Direct API callers may omit World/RequestId.

Stop with `FTerDialogueStopRequest` on `Ter.Dialogue.Stop.Request`, supplying the
same World and RequestId. Result messages use `FTerDialoguePlaybackEvent`:

- `Ter.Dialogue.Play.Started`
- `Ter.Dialogue.Play.Completed`
- `Ter.Dialogue.Play.Failed`
- `Ter.Dialogue.Play.Cancelled`

Subscribe before broadcasting. Duplicate request IDs are rejected and do not
replace the original session. Callers needing immediate acceptance feedback
should use the direct API rather than assuming a broadcast was accepted.

## Receiver readiness and lifetime

The gameplay receiver registers its actual `FTerDialogueActionRequest` message
listener, then calls `RegisterReadyReceiver(Receiver, TargetActor, Actions)`.
This declares readiness only; it does not create listeners or load action
resources. Match is exact action tag + exact target actor (including null).
More than one completion owner for a required tag/target fails preparation.
Call `UnregisterReceiver` before destroying the listener or unloading its owner.

RequiredActions is an explicit preparation contract, not automatic enumeration
of every action inside every sub-dialogue. At each managed dispatch (including
sub-dialogues), exactly one registered tag/target owner is required. Missing or
ambiguous owners fail immediately instead of leaving a waiting Action to timeout.
Message observers may still see the broadcast. Only execute gameplay work when
`Request.CompletionOwner == this`; do not treat every subscriber as an executor.

`ReceiverLoadPolicy = OnDemand` preserves existing readiness-only receivers.
With `PreloadBeforePlay`, receivers must implement `TerDialogueActionReceiver`:

- `PrepareDialogue(SessionId, Script, Context, OutError)` returns Ready, Pending,
  or Failed. Gather and async-load your own resources, not the runner's graph.
- Pending receivers later call `CompleteReceiverPreparation(SessionId, this,
  bSucceeded, Error)`. This is accepted once, on the game thread, only while that
  receiver registration/session is still pending. Inline completion is supported.
- PreparationTimeoutSeconds also bounds receiver preload. Cancel, failure,
  unregister and world teardown retire the session; late callbacks return false.
- `CancelDialogueAction(Request)` stops the outstanding animation/load/timer
  associated with that exact request. The manager invokes it on failure/timeout
  and cancellation, not for successfully acknowledged actions. Cleanup should
  be idempotent: a receiver may already be finishing when cancellation arrives.
- `ReleaseDialogue(SessionId, Runner, bCancelled)` releases per-session prepared
  resources. This also runs when no Action was dispatched. Normal completion
  (`bCancelled == false`) must not stop independently running FireAndForget work;
  retain its resource handles until the receiver's own work completes.

Use `CompleteReceiverAction(Request.SessionId, Request.RequestId, this, success,
Error)` for owned Action completion. Waiting Actions resume only after a valid
owner response. FireAndForget acknowledgement removes tracking but never
advances/fails the graph. The old runner `CompleteMessageAction` API remains for
standalone/legacy receivers; it validates request identity but cannot validate
the calling UObject. New receivers should use the manager API.
After the whole session has already completed, a late FireAndForget completion
also returns false; this is expected and must not prevent the receiver from
finishing its own cleanup.

An Experience Action can use itself as Request.Owner and call
`StopDialoguesForOwner(this)` on deactivation. No new Experience Action or global
level configuration is installed by this foundation. World end/deinitialization
rejects new requests, unregisters request listeners and cancels active sessions.
Cancellation stops runner/UI/manager loads and invokes the receiver cancellation
contract. A receiver must actually implement cleanup. Already applied world
changes are not automatically rolled back; non-interface legacy receivers retain
their old independently running behavior.

## Typed Action payloads

Project Settings > Game > Ter Dialogue > Actions > Action Schemas defines exact
ActionTag, schema Version, and DefaultPayload (select a native USTRUCT).
`FTerDialogueMovePayload` is a small example with TargetKey (FName), Offset
(FVector), Duration (float), and bRelative (bool). Select the same ActionTag on a
new Action node: the Details panel initializes those defaults and exposes native
typed fields. Enum fields use Unreal's enum selection. The struct type itself
cannot be changed independently of the tag in node Details.

Legacy Parameters are still separate FName values and are never guessed into a
typed payload. To explicitly adopt or replace defaults after changing a tag or
schema, use **Use Registered Action Payload** on the node. This replaces the
typed values intentionally; it does not delete legacy Parameters. Existing typed
values are preserved on tag change, and incompatible tag/type/version fails save
or compile until explicitly corrected.

Schema 6 JSON stores `payloadVersion` and `payload` with exact top-level reflected
field identifiers (not display names or case-folded guesses). Nested value structs
use Unreal's JSON representation. The tag registry selects the type; JSON cannot
request an arbitrary class. Compiled nodes and message requests retain an
FInstancedStruct plus version. In C++, read `Request.Payload.GetPtr<MyPayload>()`
after checking type. Blueprint can use the engine's InstancedStruct extraction
nodes with the matching struct type. Soft references are passed without loading;
the receiver's policy owns those loads.
Message payload memory is callback-scoped. For asynchronous work, copy the
request/payload into receiver-owned, GC-tracked storage; do not retain a raw
`GetPtr` pointer into the broadcast parameter.

Supported fields are scalar numeric/bool, FString/FName, enums, value structs and
soft asset references. Hard UObject pointers, containers, fixed arrays and FText
are rejected. Wrong types, unknown top-level fields, duplicate tag registrations,
non-finite numbers and schema mismatches fail validation. Integer JSON numbers
must be exact and within the C++ type range (safe JSON integer precision limit
2^53 - 1). Omitted fields inherit registered defaults. Legacy schema 4/5 sources
remain supported; typed fields require schema 6. Recompile affected scripts after
changing payload types/defaults. Saved checkpoint graph fingerprints can change
after this upgrade and are explicitly rejected rather than replaying stale data.

## Validation

Automation prefix: `Ter.Dialogue.Playback`. Existing `Ter.Dialogue.Runtime`,
`Ter.Dialogue.Presentation`, `Ter.Dialogue.Save` and authored UI coverage should
also be run after changes to this layer.

## Editor source browsing and navigation

Dialogue Sources now groups registered JSON by rule and relative folder. Expand
or collapse folders; rows display filenames only, with full paths in tooltips.
The source search matches rule/folder/file names, case-insensitively; all entered
words must match. Matching ancestors expand temporarily. Clearing search restores
the session's folder expansion state. Search never removes sources from Compile
All, closes the current graph, or edits files. Click a file to open it; existing
Save / Discard / Cancel protection applies. Folder context menus cannot delete
directories; JSON deletion remains the recoverable, single-file operation.

Select a SubDialogue and click **Open Sub-Dialogue**, or double-click its node.
The editor loads the referenced compiled script and resolves GeneratedSourcePath
and GeneratedRuleId against the registered source inventory. It clears the file
filter and reveals the destination when opening succeeds. Missing/unregistered
source and ambiguous inventory are errors; similarly named files are never used
as a substitute. Refresh Sources after externally adding files, and recompile
the referenced JSON after moving its source to update generated metadata.

Select one Jump node to display the searchable **Jump target** dropdown in the
graph toolbar. It lists same-graph Node IDs with input pins, excluding self and
ambiguous duplicate IDs. Selecting one updates the actual purple JUMP TARGET
wire. There is no second stored target ID to get out of sync. Dragged wires and
dropdown selections use the same graph schema, JSON serialization, and Undo/Redo.

## In-graph UI visibility (schema 8)

Add **Set UI Visibility** from the control-flow palette, set **UI Visible**, and
connect NEXT. JSON stores `{"nodeId":"Hide","type":"SetUIVisibility","visible":false,"next":"Pause"}`.
Hide removes only the session's Dialogue widget from the CommonUI layer and
deactivates it, releasing its input routing; other menus/HUD widgets are untouched.
Show pushes the preloaded class again and binds the existing presentation
controller. Timed text/voice and gameplay Actions continue while hidden. If UI
policy/player/class is no longer available, restoration fails instead of leaving
an invisible input wait. The UI slot remains reserved to this session while hidden.
The controller preserves the preceding Line/speaker for Choices after restoration.

Visibility is local to a call frame: SubDialogue inherits caller visibility and
Return/End restores it. Both visible and hidden paths into a graph merge are
validated. Hidden manual Lines/Choices fail save/compile; hide -> Delay/Action ->
show -> manual Line/Choice is supported. SubDialogue graphs are also validated
against their inherited visibility at runtime. CinematicOnly cannot show UI.
Standalone runners expose `IsUIVisible` and `OnUIVisibilityChanged`; their UI
adapter is responsible for reacting to the event. Legacy Policy.bShowUI=false
continues to mean externally driven/headless UI ownership, not a CommonUI push.

Snapshot version 2 stores each call frame's visibility. Older checkpoints require
an explicit migration/restart and are rejected. Delay remains non-checkpointable;
hidden timed Lines can be saved/restored with their remaining time and visibility.

## Structured parallel flow (schema 9)

Fork and Parallel are equivalent concurrent-start nodes. Set **Parallel Lane Count**
(2-16), wire each **LANE** output, and connect **JOIN/MERGE BOUNDARY** to the
group's exclusive boundary node. The boundary wire is configuration, not an extra
execution lane. Every path in each lane must reach that boundary. Connect its NEXT
to the continuation. Increasing/decreasing the lane count rebuilds the output pins.

- **Join (AND)**: NEXT runs once after every lane arrives.
- **Merge (OR)**: NEXT runs once after the first successful arrival; unfinished
  lanes are stopped, pending loads/timers are cancelled, and managed receivers get
  CancelDialogueAction for their outstanding requests. A failure/timeout fails
  the group and cancels siblings; Merge is not a fallback that ignores failures.
- All outputs start before synchronous arrivals are resolved. Lanes execute on
  the game thread and independently await asynchronous work, not on worker threads.
  Simultaneous arrivals use dispatch/timer order, not randomized selection.

```json
{"schemaVersion":9,"dialogueId":"ParallelExample","entryNodeId":"Entry","nodes":[
  {"nodeId":"Entry","type":"Entry","next":"Start"},
  {"nodeId":"Start","type":"Parallel","lanes":["Move","Light"],"join":"Done"},
  {"nodeId":"Move","type":"Delay","seconds":1,"next":"Done"},
  {"nodeId":"Light","type":"Delay","seconds":2,"next":"Done"},
  {"nodeId":"Done","type":"Join","next":"End"},
  {"nodeId":"End","type":"End"}
]}
```

Replace the Delays with waiting Action requests to synchronize cube movement and
lighting. **FireAndForget counts as dispatch, not animation completion**; use
WaitForCompletion when the Join must wait for the actual animation endpoint.
Receivers must correlate by SessionId + RequestId + CompletionOwner/TargetActor,
not assume Request.Runner is the session's root runner. CompleteReceiverAction
routes the response to the correct lane runner. A standalone receiver can call
Request.Runner->CompleteMessageAction(Request.RequestId, ...), and must bind the
root's OnMessageActionCancelled to stop external work. Cancellation cannot undo
gameplay side effects already applied by a receiver.

Lanes support Delay, Action, Branch, Jump, nested groups and control-only
SubDialogue. Each lane has its own timers, request IDs and call stack but shares
the session context/providers; receivers should avoid conflicting writes. A
SubDialogue returns to its calling lane, and presentation nodes in a loaded child
are rejected before they can publish UI. Line, Choice and SetUIVisibility belong
before the Fork or after the boundary, never inside a lane. Cross-lane wiring,
early End/Return, unscoped/shared boundaries and lane cycles are compile errors.
The runtime also guards stale completion callbacks, 16 nested groups, and a
session-wide limit of 64 active lanes to prevent exponential group expansion.

Snapshots remain version 2. A running parallel group is not checkpointable; save
at a stable Line/Choice after it joins. Older schema 4-8 sources remain readable;
saving from the graph emits schema 9. Path Preview explicitly previews only the
first lane and is not a concurrency/timing simulator. XOR is not implemented:
exclusive choice uses Branch/Choice, not an ambiguous concurrent arrival rule.

Remaining design steps: migration and packaged regression. GUI focus and packaged
behavior still require project-level verification.
