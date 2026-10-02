# Dialogue path settings

Open **Ter Dialogue Editor > Path Settings**. Each existing rule exposes:

- Source JSON folder: filesystem path relative to the project directory.
- Dialogue asset root: Unreal package directory starting with `/Game/`.
- Speaker asset root: Unreal package directory starting with `/Game/`.
- Localization JSON file: filesystem path relative to the project directory.

`Validate + Apply` writes the existing RuleSet JSON, preserving unrelated fields,
backs up the previous file as `.bak`, and refreshes sources. A restart is not
required for a rule change. Existing generated assets are **not** moved by changing
an output root; use Unreal asset migration/rename tooling to preserve references.

For initial setup, choose paths and Apply first, then use New JSON. Neither the
source folder nor a JSON file needs to exist beforehand. Apply creates the source
folder and the localization JSON's parent folder, but does not create a dummy JSON.
The first successful Save + Compile initializes a valid localization document with
the configured target, native culture, and the rule's StringTable alias mapping.
Later compilations synchronize text while preserving unrelated entries. An existing
unreadable/malformed file is reported, not overwritten as though it were missing.

Root and Line Presentation are optional. Omitted/empty root tags and Line emotion
remain unset; UI/presentation consumers choose their fallback behavior. Non-empty
tags still require registration and the applicable project schema constraints.

## Moving source folders safely

1. Refresh Sources while the originals still exist. Successful discovery maintains
   `<RuleSetFile>.inventory.json`, including source/layout JSON and existing target PO.
2. Commit that inventory with the sources so other checkouts can validate migrations.
3. Copy the originals, layout sidecars, and localization JSON to their new locations.
   Preserve subdirectories and filenames. Preserve/migrate target translations too.
4. Enter the new paths in Path Settings and use Validate + Apply.
5. Save + Compile and run the Localization pipeline before removing the old copy.

Apply permits empty/new destinations when there are no existing originals to migrate.
It rejects missing migrated originals, missing inventoried files, invalid package
paths, and filesystem paths outside the project. Refresh reports inventoried files
deleted outside the editor instead of silently recording a smaller inventory.

The inventory checks file **presence**, not semantic equivalence. It cannot recover
files deleted before the first inventory was created. Restore those from source
control first. For deliberate removal of a source/culture/rule, review and remove its
inventory entry in the same source-control change; do not discard the whole inventory
to bypass an unexplained missing-file warning.

Localization authoring scan root remains a separate NKM Localization setting: if the
localization JSON is moved outside that root, update it in Texts as well. PO/LocRes
output remains `Content/Ter/Localization/Targets/<TargetName>`; this window does not
change that policy. Target renames may also require renaming target-specific PO files.
