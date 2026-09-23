# AGENTS.md

## Purpose

This file defines how Codex should work on this Unreal Engine project.

The project uses NarshaMCP tools for Unreal Engine C++, Blueprint, gameplay systems, assets, editor automation, diagnostics, and code generation.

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