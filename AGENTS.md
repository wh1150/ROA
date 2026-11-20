# AGENTS.md

## Purpose

This file defines how Codex should work on this Unreal Engine project.

The project primarily uses `ue-mcp` (`UE_MCP_Bridge`) for standard Unreal Engine workflows, and optionally supports **NarshaMCP** on an **on-demand basis** (only when explicitly requested by the user).

> **Important (On-Demand NarshaMCP Rule):**
> - By default, `[mcp_servers.narshamcp]` is configured with `enabled = true` and `--no-auto-start` so that the NarshaMCP daemon does **not** auto-launch or consume resources in the background when Codex starts.
> - Do **not** start the NarshaMCP daemon or invoke NarshaMCP tools unless the user explicitly asks to use NarshaMCP.
> - When the user explicitly requests NarshaMCP:
>   1. Check/start the daemon on demand via terminal: `"Plugins/Marketplace/NarshaMCP/Source/ThirdParty/bin/narshamcp.exe" daemon --no-gui --project-path .`
>   2. Once the daemon is running, `narshamcp connect` bridges automatically and you can invoke NarshaMCP tools.
>   3. When the user asks to stop NarshaMCP, run: `"Plugins/Marketplace/NarshaMCP/Source/ThirdParty/bin/narshamcp.exe" stop --project-path .`

These instructions supplement the user's request. The user's explicit request always takes precedence.

---

## 1. Think Before Coding

Before making changes:

1. Understand the requested outcome.
2. Inspect the relevant files, symbols, assets, configuration, and existing conventions.
3. State important assumptions when they affect the implementation.
4. Identify ambiguity, conflicting interpretations, or missing information.
5. If the ambiguity could materially change the result, ask before editing.
6. Mention simpler viable approaches when they are relevant.
7. Do not silently choose a complex interpretation.

### Project identity and scope

- Use the project path explicitly requested by the user. Confirm the checkout root, current branch, and applicable AGENTS.md before relying on project-specific findings or making changes.
- Do not reuse another checkout's file paths, line numbers, cached findings, or tool metadata without checking them against the current files.
- When switching projects or branches, revalidate earlier findings; removed or already-fixed code must not remain listed as a current problem.
- Respect the requested exclusions, including plugin folders. State the actual scan scope; do not imply that uninspected Blueprints, shaders, Niagara assets, or binaries were covered.

For multi-step work, define a short plan:

```text
1. Inspect [target] → verify [evidence]
2. Modify [target] → verify [expected result]
3. Test [behavior] → verify [test or diagnostic output]
```

---

## 2. Simplicity First

Implement the smallest change that satisfies the request.

- Do not add unrequested features.
- Do not introduce abstractions for one-time use.
- Do not add configurability, extensibility, or fallback logic without a clear need.
- Do not handle impossible scenarios speculatively.
- Prefer existing project patterns and utilities.
- If the implementation becomes disproportionately large, stop and reconsider the design.

Every added line should have a clear connection to the requested outcome.

---

## 3. Surgical Changes

When editing existing code or assets:

- Change only what is necessary.
- Preserve existing style, naming, structure, and formatting.
- Do not refactor adjacent code that is unrelated to the request.
- Do not clean up unrelated dead code.
- Do not rewrite comments unless the change makes them incorrect.
- Remove only imports, variables, functions, or assets made unused by your own changes.
- Preserve unrelated user changes in the working tree.

Before editing, inspect the current state. After editing, review the diff and confirm that every changed item is justified.

---

## 4. Goal-Driven Execution

Translate vague requests into verifiable success criteria.

Examples:

- “Add validation” means invalid inputs are covered by tests or checks and are rejected correctly.
- “Fix a bug” means reproduce the failure, apply the smallest fix, and verify the original failure no longer occurs.
- “Refactor a function” means behavior is preserved and relevant tests or builds pass.
- “Modify an asset” means the asset is changed as requested and references or validation remain correct.

Do not stop at “the code looks correct.” Verify using the narrowest reliable method available:

- targeted test
- compile or build
- Unreal validation
- editor inspection
- symbol or reference search
- Blueprint/asset structure inspection
- relevant diagnostic tool

If full verification is unavailable, state exactly what was and was not verified.

---

## 5. Unreal Engine Workflow

For Unreal Engine tasks:

1. Check project/tool health when the task depends on indexed metadata, PDBs, or editor connectivity.
2. Search before editing:
   - C++ symbols and callers
   - Blueprint structure and references
   - Gameplay Tags, abilities, and input bindings
   - Asset dependencies
   - Configuration and module declarations
3. Make the smallest safe change.
4. Run the most relevant validation or build.
5. Inspect the final diff and report remaining risks.

Prefer project-aware tools over heuristic text searches when available.

Verify that indexed metadata and editor connections refer to the requested checkout. Daemon health alone does not establish project identity or index freshness. If project scoping cannot be verified, use the current files as evidence and report the limitation.

For runtime code changes, apply the performance rules in section 12 to the affected execution paths. This does not authorize an unrelated project-wide optimization pass.

For bulk or potentially destructive asset changes, use a staged workflow:

```text
Discovery → Impact analysis → Strategy → Dry run → Execute → Validate
```

Do not perform bulk modifications without an impact check and a way to verify the result.

---

## 6. NarshaMCP Tool Guidance

Use the appropriate tool for the task. Tool names or operations may change; verify the currently available interface before relying on undocumented behavior.

### Code and symbols

- `ue_analyze_symbols`
  - Search symbols
  - Find callers
  - Inspect methods
  - Trace class hierarchies

- `ue_generate_code`
  - Generate or scaffold Unreal C++ classes
  - Use only when generation is simpler and safer than a small manual edit

- `ue_fix_errors`
  - Diagnose compilation errors
  - Run preflight or dependency checks
  - Prefer diagnostic or preview modes before applying automatic fixes

### Blueprint and gameplay

- `ue_manage_blueprint`
  - Inspect, create, or modify Blueprints

- `ue_trace_execution`
  - Trace Blueprint, input, animation, or ability execution

- `ue_manage_gameplay`
  - Inspect Gameplay Tags, GAS abilities, and input routing

- `ue_manage_ai`
  - Inspect or modify StateTree and BehaviorTree systems

- `ue_manage_pcg`
  - Inspect or modify PCG graphs and parameters

### Assets, editor, and systems

- `ue_search_assets`
  - Search assets and references

- `ue_manage_material`
  - Inspect or modify materials

- `ue_manage_niagara`
  - Inspect or modify Niagara systems

- `ue_manage_rigging`
  - Inspect Control Rig, IK Rig, and retargeting data

- Sequencer tools
  - Inspect structure
  - Manage tracks
  - Edit keyframes
  - Control playback

- Editor tools
  - Manage actors and assets
  - Run automation
  - Inspect editor diagnostics

- `ue_analyze_config`
  - Search or modify Unreal configuration

- `ue_analyze_insights`
  - Analyze Unreal Insights performance data

- `ue_check_health`
  - Check editor, metadata, indexing, or server health

Use `ue_run_workflow` only when a multi-step workflow clearly reduces risk or repeated work. Do not invoke broad workflows for a simple one-file change.

---

## 7. Diagnostics and Error Handling

When diagnosing a problem:

1. Record the observed symptom.
2. Reproduce or inspect the failure.
3. Identify the most likely root cause.
4. Apply the smallest supported fix.
5. Re-run the reproducing check.
6. Report unresolved uncertainty.

Do not claim a build, test, asset validation, or editor operation succeeded unless it was actually executed and observed.

When a tool is unavailable, stale, or returns incomplete data:

- Do not invent the result.
- Use a narrower alternative.
- State the limitation.
- Ask for user input only when the limitation prevents safe progress.

---

## 8. Safety and Change Boundaries

Do not perform destructive operations unless explicitly requested and the exact target is known.

Before changing project-wide assets, configuration, generated files, or source control state:

- Confirm scope.
- Check references and dependencies.
- Preserve recoverability where practical.
- Prefer dry runs or previews.
- Verify the result afterward.

Never overwrite unrelated user work.

---

## 9. Communication

Keep updates concise and evidence-based.

Before implementation, communicate:

- assumptions
- important ambiguity
- brief plan
- verification criteria

After implementation, report:

- what changed
- files or assets affected
- verification performed
- remaining limitations or risks

If unrelated issues are discovered, mention them without modifying them.

For each performance finding, provide the location, execution condition/frequency, observed work, a one- or two-sentence explanation of its cost, the proposed improvement, and verification or remaining uncertainty. Distinguish static candidates from measured bottlenecks and pattern-match counts from confirmed issues.

For repository/wiki code links, verify the remote, branch or commit, repository-relative path, and line number against the inspected source. If uncommitted changes affect the cited lines, identify that the remote may differ. Distinguish local target validation from successful HTTP access; report unavailable remote verification without claiming the link was tested.

---

## 10. Useful Workflows

### Find all references to a symbol

1. Search with `ue_analyze_symbols`.
2. Find callers and subclasses.
3. Inspect Blueprint or asset references when applicable.
4. Change only after confirming the impact.

### Fix a compilation error

1. Capture the complete error.
2. Inspect the relevant symbol, include, module, or declaration.
3. Use `ue_fix_errors` in diagnostic or preview mode when appropriate.
4. Apply the smallest fix.
5. Rebuild or run the narrowest available verification.

### Trace input to gameplay behavior

1. Locate the input action.
2. Trace gameplay tag or ability bindings.
3. Trace Blueprint and C++ execution.
4. Verify the final behavior in the editor or test environment.

### Modify multiple assets

1. Discover all targets.
2. Analyze references and dependencies.
3. Run a dry run.
4. Execute the change.
5. Validate every affected asset or a representative, clearly justified subset.

---

## 11. Reference Information

The following project resources may help when available:

- `docs/POLICY_TOOLS_OVERVIEW.md`
- `docs/TOOL_REFERENCE.md`
- `docs/getting-started/platforms/CODEX_SETUP.md`
- NarshaMCP repository: `https://github.com/Next-Stage-Inc/ue-code-mcp`

Documentation is a reference, not proof that a tool, operation, metric, or workflow is currently available. Verify against the current project and tool interface.

---

## 12. Runtime Performance Rules

Preserve behavior while preventing unnecessary frame work, synchronous stalls, allocation churn, and retained memory. Prefer the existing project systems and the smallest supported change. An API's presence alone is not a performance defect; explain its execution context and likely cost.

### Tick and recurring execution

- Inspect Tick, TickComponent, NativeTick, NativePaint, NotifyTick, Control Rig Execute, recurring timers, and their callees. Expensive work may be hidden in helper functions.
- Move noncontinuous work to state-change events when practical. Disable idle component/actor Tick and re-enable it from the event that starts the work; an early-returning Tick still has dispatch overhead.
- Avoid evaluating the same state, context, or movement plan more than necessary in one frame. Check existing ordering requirements before removing a repeated evaluation.
- Replacing Tick with a timer is not sufficient by itself: consider cost per call, frequency, and concurrent instance count.
- Preserve continuous movement, animation, collision accuracy, pause behavior, and time-dilation behavior when changing update cadence.

### Asset loading and residency

Review LoadClass, LoadObject, StaticLoadObject/StaticLoadClass, ConstructorHelpers, LoadSynchronous, TryLoad/TryLoadClass, RequestSyncLoad, WaitUntilComplete, and FlushAsyncLoading in the affected paths.

- Avoid first-use synchronous loading during combat, input handling, UI presentation, and drop spawning. Use existing AssetManager, bundles, Experience, and Game Feature async preload mechanisms where appropriate.
- Do not request async loading and immediately wait synchronously for completion. A soft reference followed by first-use LoadSynchronous merely moves the stall.
- Review ConstructorHelpers for class/CDO initialization cost and dependency residency. A static finder does not imply a fresh disk load for every instance.
- Keep required shared hard references when justified; do not convert every reference to soft references without a loading/lifetime plan.
- Distinguish editor validation and bundle-authoring loads from gameplay loads. Already-resident assets do not imply repeated disk I/O on every loader call.
- Review strong-reference caches and load handles for intended ownership and release; do not retain unused assets indefinitely by default.

### Dynamic material instances (MIDs)

MID setters can incur CPU lookup/comparison and render-side update work. Cost can accumulate across parameters, instances, and frames; a setter call is neither proof of a distinct GPU upload nor a shader recompilation.

- Set constants at initialization or configuration changes. Update changing outputs only when needed, and stop updates when the effect finishes.
- Consider passing a start time, duration, seed, and other fixed inputs once, then computing time-based growth/fades in the shader. Preserve pause, time dilation, and restart semantics.
- Reuse fixed FNames or name arrays. Do not repeatedly construct parameter names with FString::Printf, concatenation, and FName conversion in hot loops.
- Avoid resending an entire parameter set when only a small subset changed. Account for existing engine same-value checks rather than assuming every setter causes rendering work.

### Searches, allocations, and object lifecycle

- Review whole-world Actor/UObject iteration in recurring or latency-sensitive paths. Prefer existing registered candidate sets or spatial queries when they reduce work.
- Reuse frequently accessed component references, fixed bone topology, rest data, and names where justified. Invalidate caches when owners, inputs, assets, or hierarchy change.
- Review temporary TArray/TMap/TSet construction, FString formatting, repeated sorting, and copying in hot loops. Reuse capacity or small inline storage where useful without adding elaborate caches for trivial work.
- For recurring effects, review NewObject, MID creation, RegisterComponent, and destruction together. Pool or reuse bounded resources when creation/registration/GC churn matters; define pool limits and cleanup.

### Collision, pathfinding, camera solving, and Control Rig

- Estimate work from candidates x samples x iterations x concurrent instances. Use actual loop limits and early exits; do not present worst-case bounds as typical measurements.
- Consider early termination, previous-result reuse, per-frame budgets, or work spread across frames for expensive path, cover, and camera searches.
- Check whether visual-effect traces duplicate gameplay hit detection. Share suitable results without changing collision semantics or missing fast motion.
- Disabled features should skip unnecessary queries, not only discard their results. Keep any required blend-back or cleanup behavior.
- Check whether Rig Alpha=0 actually skips simulation/solving. Continuing hidden simulation may preserve continuity; define sleep/reset/reactivation behavior before adding an early return.
- Avoid rebuilding fixed bone chains, rest information, and names on every Rig evaluation. Respect topology changes and evaluation context when caching.
- Do not move World/UObject access or physics queries onto worker threads without verifying supported APIs, thread affinity, and lifetime safety.

### UI, render targets, and persistence

- Avoid forcing layout invalidation every frame when layout inputs have not changed. Distinguish layout work from paint-only animation.
- Stop completed text effects from repeatedly setting final text and unchanged values. Check whether a partial data change requires rebuilding the entire widget list.
- Review CaptureScene and DrawMaterialToRenderTarget for trigger conditions, resolution, pass count, and concurrent instance count. Cache outputs only while their dependencies remain unchanged.
- Keep synchronous GPU readback such as ReadPixels out of ordinary frame/input paths where possible. Saving can also hitch: distinguish GPU waits, pixel copies, serialization, and disk writes.
- Use asynchronous readback/save only with verified thread restrictions, resource lifetimes, completion handling, and preserved save behavior.
- Guard debug preparation as well as output: disabled debug features should not still format strings, build rows, or collect expensive diagnostics.

### Verification proportional to the change

- Use targeted functional checks and relevant build/editor validation. For performance claims, measure representative first-use and steady-state scenarios with Unreal Insights or appropriate CPU/GPU counters when available.
- Static inspection can confirm loops, call paths, allocation, and blocking APIs; it cannot establish milliseconds saved or the actual bottleneck without measurement.
- Do not treat Cast, Tick, SpawnActor, hard references, or missing ReplicatedUsing as defects solely because they appear in the code. Optimize supported costs without speculative abstractions or unrelated cleanup.
