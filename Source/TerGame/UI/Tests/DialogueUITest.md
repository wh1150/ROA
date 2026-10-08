# Dialogue integration playground

Open `/Game/Ter/UI/L_UITest`, Play, then select **START**. START stays in the same world and publishes `Ter.UI.FrontEnd.StartInCurrentLevel`; the map's `DialogueUITestActor` starts the authored dialogue. Original `L_MainMenu` and external game Experiences are not connected to this receiver.

The actor owns a cube, floor, point light and camera. The existing Experience activates `BP_TerUITestPolicy`, root layout, front-end HUD and main menu. The dialogue pushes the existing `/Game/Ter/UI/WBP_LetterBox` onto `Ter.UI.Layer.Menu`; it does not use AddToViewport or create an independent UI policy.

## Authored sources

Edit `UITest*.dialogue.json` under `Content/Ter/Localization/Dialogue/Source/Test` in Ter Dialogue Editor. Save + Compile uses `Config/Dialogue/DialogueRules.json` and updates the normal Dialogue localization JSON and `ST_Ter_Dialogue`. Generated scripts are under `/Game/Ter/Localization/Dialogue/Scripts/Test`; speakers are under `/Game/Ter/Localization/Dialogue/Speakers/Test`.

| Test | Expected result |
| --- | --- |
| Entry / plain Line / Choice | Any key reveals or advances manual text. Previous line and speaker remain visible while three labeled choices are displayed above Lower. |
| Choice → Action → Branch | Selection publishes a message which changes session-local context tags, not a player ASC. Left/right cases and the default route dispatch distinct animations. |
| WaitForCompletion | Cube moves for 2 seconds. Only after reaching its endpoint does the receiver acknowledge the exact request ID and the result line appear. |
| SubDialogue → nested SubDialogue | Nested End resumes `Child.Resumed`; child Return resumes `Root.Resumed`, preserving both call sites. |
| Jump | Redirects to FireAndForget. |
| FireAndForget | A 3-second cube movement runs concurrently with a 4-second Timed line. Input cannot skip this line. No completion acknowledgement is sent for this policy. |
| End | Normal flow completes, then the harness starts the isolated timeout scenario. |
| WaitForCompletion + timeoutSeconds=0.5 | A 3-second animation exceeds the deadline. Runner fails, its request is retired, and the next node must not display. Animation continues; its late completion is rejected. The harness starts a separate result dialogue, not a recovery transition inside the failed runner. |

The timeout failure is intentional. It must never be treated as a successful Action or silently bypassed by modifying the runner.

## Repeatable tests

### Expanded nodes: named playback

The four animation Actions now use registered **typed payloads**, not `parameters.operation`.
The original all-node/timeout tests retain their legacy parameters as a separate example.

### Typed payload example

Project Settings > Game > Ter Dialogue > Actions contains these registrations from `DefaultGame.ini`:

| Action Tag | Payload USTRUCT | Version |
| --- | --- | --- |
| `Ter.Dialogue.Test.Action.CubePayload` | `FTerDialogueMovePayload` (existing movement schema) | 1 |
| `Ter.Dialogue.Test.Action.LightPayload` | `FTerDialogueUITestLightPayload` (custom test schema) | 1 |

`TerDialogueUITestPayload.h` defines editable `TargetKey: FName`,
`TargetIntensity: float` and `Duration: float`. These UPROPERTY names are the exact,
case-sensitive JSON keys. Selecting the registered Action Tag initializes that payload
in the Dialogue Editor Details panel. For an old Action, use **Use Registered Action Payload**
explicitly; legacy string parameters are not converted automatically.

The actual authored `Expanded.JoinLight` node contains:

```json
{
  "nodeId": "Expanded.JoinLight",
  "type": "Action",
  "actionTag": "Ter.Dialogue.Test.Action.LightPayload",
  "payloadVersion": 1,
  "payload": {"TargetKey": "Light", "TargetIntensity": 5000, "Duration": 1},
  "waitPolicy": "WaitForCompletion",
  "timeoutSeconds": 5,
  "next": "Expanded.Join"
}
```

The existing cube schema demonstrates `FVector`, `float`, `FName` and `bool`:

```json
"payload": {
  "TargetKey": "Cube",
  "Offset": {"x": 0, "y": 250, "z": 0},
  "Duration": 2,
  "bRelative": true
}
```

`TargetKey` is a receiver-local alias: this test actor maps Cube/Light to its owned
components. It is not a UObject reference, asset path, Provider ID or global actor name.
`Duration` controls the animation; `timeoutSeconds` is the runner's separate deadline.
`payloadVersion` must match the registered schema version, not the top-level JSON schemaVersion.

The receiver reads the typed value directly:

```cpp
const auto* LightPayload = Request.Payload.GetPtr<FTerDialogueUITestLightPayload>();
// Validate type/version/target and value ranges before using them.
// Job duration and target intensity come from LightPayload, never the node name.
// On reaching the endpoint:
Playback->CompleteReceiverAction(Request.SessionId, Request.RequestId, this, true, FText());
```

The gameplay message envelope remains `FTerDialogueActionRequest` so SessionId,
RequestId and CompletionOwner still drive routing/cancellation. Its `Payload` holds
the registered USTRUCT. Logs include `PAYLOAD type=... version=... target=... duration=... from=... to=...`.
The compiled graph test checks all serialized field values; the real-time test checks
actual component endpoints and Join/Merge behavior. Edit values through Details or source JSON,
then Save + Compile before replaying. Fixed fixture assertions may need updating if you change
the sample's expected values.

Typed-payload verification on 2026-10-07: formal Editor build and normal compile
pipeline passed (1 updated script, 7 unchanged). Named-cheat real-time execution passed
35 checks, including actual component endpoints, typed fields with no legacy parameters,
Join completion, Merge cancellation and stale response rejection. Full Dialogue automation
passed 65 tests (1 existing warning); the legacy real-time suite passed 57 checks.
Evidence: `Saved/Logs/DialoguePayloadSmoke.log`, `DialoguePayloadLegacySmoke.log`,
`DialoguePayloadCompile.log`, `DialoguePayloadBuild.log`, and
`Saved/Tests/DialoguePayload_20261007/index.json`. Execution was NullRHI, not a rendered
UI or packaging test.

In `/Game/Ter/UI/L_UITest` PIE, enter:

```text
TerDialoguePlay UITestExpandedNodes
TerDialogueTestExpandedAuto
TerDialogueStop
```

The first command is interactive (any key advances each Line). The second automatically
advances Lines and asserts the same real-time flow. `TerDialoguePlay UITestAllNodes`
and other compiled names also work. Full `/Game/...` asset paths remain supported.
The named UI-test path targets the existing map actor, so it has the registered world
animation receiver. Other maps do not acquire these test receivers automatically.

`UITestExpandedNodes.dialogue.json` exercises Delay(0.75 seconds), hidden UI,
Fork with cube(2 seconds)/light(1 second), Join(AND), restored UI, Parallel with
cube(3 seconds)/light(0.5 seconds), Merge(OR), losing cube cancellation and UI restore.
The slow cube stops at its current location, rather than undoing movement already applied.
XOR is not implemented and is not advertised as part of this test.

Ownership and response routing are intentionally explicit in `TerDialogueUIExpandedTest.cpp`:

```text
Cheat name -> L_UITest actor -> World PlaybackSubsystem.PlayDialogue
  -> PlaybackSession (SessionId; owns root Runner / Presentation / Widget)
    -> root Runner -> per-lane Runners -> Action gameplay messages
      -> registered actor receiver (cube and light; one job per RequestId)
        -> PlaybackSubsystem.CompleteReceiverAction(SessionId, RequestId, receiver)
          -> originating lane Runner -> Join/Merge -> root continuation
Merge/Stop -> CancelDialogueAction -> remove losing animation job
Session terminal -> ReleaseDialogue -> receiver cleanup
```

The same actor provides two action channels, not two independent receiver objects.
Registration declares readiness; `RegisterListener` separately receives messages.
Never filter lane requests using `Request.Runner == root Runner`: all lanes share
the session ID, but each owns a distinct Runner and request ID. Logs in
`LogTerDialogueExpandedTest` include receiver/subsystem/session/root/lane identities,
DISPATCH, COMPLETE, CANCEL and RELEASE. The actor's `TestReport` contains assertions.

Headless real-time execution (Development only):

```text
UnrealEditor-Cmd.exe C:/Ter/TerGame.uproject /Game/Ter/UI/L_UITest -game -nullrhi -unattended -nosound -TerDialogueExpandedSmoke
```

This exits with status 0 only after the scenario passes, or status 1 on failure/timeout.
Results are written to `Saved/Tests/DialogueSmoke.txt`. Structural coverage is
`Ter.Dialogue.UITest.ExpandedGraphCoverage`; it does not replace the real-time test.

Verified on 2026-10-07:

- TerGameEditor Development formal build succeeded.
- Normal compile pipeline: 1 new script, 7 existing scripts up to date; localization JSON/StringTable synchronized.
- Named CheatManager command through `PlayerController.ConsoleCommand`: 26 checks passed, 0 failures, exit 0.
- Full `Ter.Dialogue` automation: 65 passed (1 with an existing warning), 0 failed/not run.
- Existing real-time all-node suite: 57 checks passed, 0 failures, exit 0.
- Evidence: `Saved/Logs/ExpandedNodesNamedCheatSmoke.log`, `ExpandedNodesLegacySmoke.log`,
  `ExpandedNodesCompile.log`, `ExpandedNodesBuildVerified.log`, and
  `Saved/Tests/DialogueExpanded_20261007/index.json`.

These runs use NullRHI: session/UI widget structure, timers and world component state were
verified, not rendered appearance or physical keyboard/gamepad input. No Computer-Use
or screen capture was used. This increment was not separately Cooked/packaged.

Development console commands:

- `TerDialogueTestAll`: restart the interactive test. Choose one movement branch.
- `TerDialogueTestAllAuto`: run left, right and default routes, nested returns, timed/forget concurrency, timeout and late acknowledgement in real time (roughly 25–35 seconds).
- `TerDialogueStop`: stop playback and pending cube/test work.

The automation functions can also be called on the map actor via Blueprint or MCP. Inspect `bSuiteRunning`, `bSuitePassed`, `ChecksPassed`, `ChecksFailed` and `TestReport` on the PIE actor. Output Log category is `LogTerDialogueUITest`, with correlated MESSAGE/LINE logs and PASS/FAIL assertions. No screenshots or Computer-Use are required.

`Ter.Dialogue.UITest.AuthoredGraphCoverage` validates compiled assets, all nine node types, sub-dialogue references, timeout metadata, choices, cube, light and camera. The actual movement/completion contract is verified by `TerDialogueTestAllAuto` in PIE, not by this structural test alone.

The test actor loads these small test assets synchronously at session startup. This playground is not a replacement for production Experience bundle preloading. Soft asset references are declared on the actor for normal asset discovery.

## Verified implementation

- TerGameEditor Development build passed.
- The normal compile commandlet generated five scripts and three speaker assets, synchronized StringTable/localization JSON, and preserved all eight existing localization entries.
- START → existing LetterBox, speaker label, three choice-button labels and retained previous Line were inspected through MCP runtime data.
- The real-time suite ran twice in PIE: **52 passed, 0 failed** each time, including distinct left/right/default endpoints, completion synchronization, both sub-dialogue return paths, concurrent forget movement, timeout retirement and rejected late acknowledgement.
- Restart and stop commands were invoked through the registered cheat extension; stop released the active runner.
- 37 Dialogue and 3 FrontEnd regression tests passed. AsyncDiskReload requires actual engine frames, so it was run separately with UnrealEditor-Cmd `-nullrhi -unattended`, not inside the synchronous MCP automation call.
- The saved map was unloaded/reloaded and verified. Original L_MainMenu and B_MainExperience hashes were unchanged.

Evidence logs: `Saved/DialogueUITest/Compile.log`, `PIE_FirstPass.log`, `Verification.log`, `AsyncRegression.log`. Rendered appearance and packaged-game behavior were not screenshot-tested; verification uses code, native asset/runtime inspection and real-time execution only.
