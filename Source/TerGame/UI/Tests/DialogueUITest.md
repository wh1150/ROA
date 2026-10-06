# Dialogue integration playground

Open `/Game/Ter/Map/Tests/L_UITest`, Play, then select **START**. START stays in the same world and publishes `Ter.UI.FrontEnd.StartInCurrentLevel`; the map's `DialogueUITestActor` starts the authored dialogue. Original `L_MainMenu` and external game Experiences are not connected to this receiver.

The actor owns a cube, floor, point light and camera. The existing Experience activates `BP_TerUITestPolicy`, root layout, front-end HUD and main menu. The dialogue pushes the existing `/Game/Ter/UI/WBP_LetterBox` onto `Ter.UI.Layer.Menu`; it does not use AddToViewport or create an independent UI policy.

## Authored sources

Edit `UITest*.dialogue.json` under `Content/Ter/Localization/Dialogue/Source` in Ter Dialogue Editor. Save + Compile uses `Config/Dialogue/DialogueRules.json` and updates the normal Dialogue localization JSON and `ST_Ter_Dialogue`. Generated scripts are under `/Game/Ter/Localization/Dialogue/Scripts`.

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
