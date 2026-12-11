# Highlight Subsystems

Runtime visual-effect subsystems that drive twin highlighting and cascaded visual effects on related twins.

Each file below documents its own behaviour in its header.

## Files

| File | Role |
|------|------|
| `TwinHighlightSubsystem.cpp` | `UTickableWorldSubsystem`. Explicit highlight API for AI agents and scripts: `HighlightTwin`, `HighlightGeo` (named geo properties of any geometry, labelled, the twin's other geo dimmed; the `HighlightGeo` player command), `HighlightArea`, `HighlightRoute`. Manages pulse animation, auto-clear timers, and overlay MIDs. Broadcasts `OnHighlightCreated` / `OnHighlightCleared`. |
| `TwinRelationshipCascadeSubsystem.cpp` | `UWorldSubsystem`. Listens to selection and highlight events. When a twin is triggered, traverses its DTDL relationships and applies cascaded visual effects (Transparent, Highlight, Hide, Wireframe) to related twins. Rules are loaded from the STDB `relationship_cascade_rule` table at session-ready and live-synced via table events. |

## Quick reference — cascade rules

Rules are stored in the SpacetimeDB core module's `relationship_cascade_rule` table. They are managed via reducers (`add_relationship_cascade_rule`, `update_relationship_cascade_rule`, `delete_relationship_cascade_rule`) and synced live to all connected Unreal clients. The `FCascadeRule` struct in `TwinRelationshipCascadeSubsystem.h` is the Unreal-side representation.

| Field | Meaning |
|-------|---------|
| `RelationshipName` | Exact DTDL relationship name. Case-sensitive string match. |
| `TriggerDtmi` | Optional DTMI filter. Empty = global (any twin). When set, rule only fires if the trigger twin matches this DTMI or inherits from it. |
| `Direction` | `All`, `Outgoing` = trigger twin is the source, `Incoming` = trigger twin is the target. |
| `Triggers` | Which events fire this rule — `Highlight`, `Select`, or both. |
| `Effect` | `Transparent`, `Highlight`, `Hide`, or `Wireframe`. |
| `Opacity` | Only used for `Transparent` **when `bUseOverrideOpacity=true`**. |
| `OverrideColor` | Tint color. Only used **when `bUseOverrideColor=true`**. |
| `bUseOverrideColor` | Override the effect material's authored color with `OverrideColor`. |
| `bUseOverrideOpacity` | Override the effect material's authored opacity with `Opacity`. Only relevant for `Transparent`. |
| `MaxDepth` | Extra hops beyond the direct relationship: `0` = direct only, `N` = N + 1 hops, `-1` = unlimited (loop-detected, breadth-first). |

When multiple rules match the same `(RelationshipName, Direction)`, DTMI specificity selects the most-specific match (exact DTMI > ancestor > global).

## Effect implementations

- **Transparent** and **Wireframe** swap every slot material on each mesh component for a MID. The base materials are configurable via Project Settings > Plugins > TurboTwin > Materials > Cascade Effects (`CascadeTransparentMaterial` and `CascadeWireframeMaterial`); defaults are `/TurboTwin/Materials/M_Transparant` and `/TurboTwin/Materials/M_Wireframe`. The slot swap is **ref-counted per target twin** (see below); the true originals are snapshotted once and restored once. Nanite meshes get the Highlight effect instead of Wireframe when the configured material cannot draw on Nanite (unset, the Wireframe flag on, or not opaque or masked): Nanite ignores the Wireframe flag and drops translucency. A Nanite-safe material, like a grid, keeps the swap.
- **Highlight** delegates to `UTwinHighlightSubsystem::HighlightTwin` with `bSuppressCascade` set, so a cascaded highlight never re-triggers cascade rules. The mesh materials stay untouched: the highlight is the CustomDepth stencil plus the global highlight post-process, whose `Color`, `Intensity * PulseAlpha`, `Opacity * PulseAlpha` and `FresnelPower` `ApplyTwinMarkerHighlight` pushes every tick (one global set, last writer wins on colour). The returned handle is stored; clearing removes via `ClearHighlight`. (Highlight is naturally per-trigger: each cascade target gets its own handle, so it needs no extra ref-counting.)
- **Hide** toggles the visual-model actor's `SetActorHiddenInGame`. Also **ref-counted per target twin** — the original `IsHidden()` state is captured once and restored once.

### Ref-counted shared target state (overlapping triggers)

`Transparent`, `Wireframe` and `Hide` all mutate state that is **shared per target twin** (its material slots, or its visibility). When several triggers want the same target affected at once — e.g. two overlapping highlights whose targets share a cascade parent, a selection plus a highlight, or a `SetTransparency` command on top of a cascade fade — they share one ref-counted entry:

- `SlotSwapTargets` (`TMap<FString, FSlotSwapTargetState>`) for Transparent + Wireframe, and `HideTargets` (`TMap<FString, FHideTargetState>`) for Hide. Both keyed by twin id.
- The true pre-effect state is snapshotted **once**, when the refcount goes `0 -> 1` (`AcquireSlotSwap` / `AcquireHide`), and restored **once**, when it returns to `0` (`ReleaseSlotSwap` / `ReleaseHide`). Intermediate triggers just bump/drop the count.
- `FCascadedEffect` no longer owns the snapshot; it only records `TwinId` + `EffectType` so a clear knows which shared entry to release.

This fixes the prior bug where two overlapping highlights on a shared parent left it **inverted** (opaque while a highlight was still active, transparent after all expired) and **orphaned** (no group referenced the parent, so nothing but a restart could restore it). The earlier code snapshotted each trigger's "original" at apply time, so the second trigger captured the already-swapped material.

**Known simplification:** `SlotSwapTargets` is keyed by twin id, so Transparent and Wireframe on the *same* twin share one override (both swap every slot, so they can't coexist visually anyway). The last writer wins on the visible MID; the true original is restored at refcount 0.

### None / unset materials

Every material setting under Project Settings > Plugins > TurboTwin > Materials accepts None as a value. When None, the corresponding effect skips the slot swap entirely and the underlying mesh material is left untouched (no fallback to `UMaterial::GetDefaultMaterial` either). Cascade rules still fire and traverse, the highlight subsystem still writes its CustomDepth stencil bit, etc., but no material change is applied.

## Command-driven transparency (not cascade-rule-driven)

`UTwinRelationshipCascadeSubsystem` also exposes a public API used by the multiplayer `cmd_set_transparency` command (issue #439) to fade specific twins on demand, with no `relationship_cascade_rule` involved:

```cpp
void SetCommandTransparency(const FString& TwinId, float Opacity, float DurationSeconds);
void ClearCommandTransparency(const FString& TwinId);
```

- **Reuses the `Transparent` slot-swap.** It builds a command-owned transparent MID (same `CascadeTransparentMaterial`, requested `Opacity`) and acquires the **same ref-counted `SlotSwapTargets` store** as cascade transparency via `AcquireSlotSwap` / `ReleaseSlotSwap`. Because they share the store, a command fade and a cascade fade on the same twin now **coordinate** (the twin stays faded until the last reference clears) instead of clobbering each other's snapshot.
- **Lightweight bookkeeping.** Tracked in `CommandTransparencies` (a `TMap<FString, FTimerHandle>` holding only each fade's auto-revert timer); the command owns exactly one reference into `SlotSwapTargets`. `Deinitialize` cancels timers and releases those references.
- **Revert contract:** `duration_ms` timer expiry auto-reverts; an `opacity >= 1.0` command routes to `ClearCommandTransparency` (immediate restore); omitting `duration_ms` keeps the twin faded until an explicit restore. The dispatcher (`PlayerCommandDispatcher.cpp`, `SetTransparency` case) defaults a missing opacity to `0.25`.

Wire/command reference: [multiplayer-commands.md](/docs/public/api-reference/multiplayer-commands.md#cmd_set_transparency).

## Selection visuals (separate from cascade / highlight)

Selection state (`UTurboTwinToolsFrameworkSubsystem::SetSelected`) drives two independent visual systems:

1. **Outline post-process** — driven by `SelectionOutlinePostProcessMaterial` (default `/TurboTwin/Materials/PP_SelectionOutline`). Reads `CustomDepth` + `Stencil` written by `SetCustomDepthOnMeshes` (selection writes stencil bit 0). If the setting is None, no PP component is created and no outline is drawn.
2. **Selection material swap** — driven by `SelectionMaterial` (default **None**). When set, the configured material is slot-swapped onto every `UMeshComponent` of the selected actor's visual model (snapshot on `ApplySelectionMaterial`, restore on `RestoreSelectionMaterial`). When None, no swap happens and selection is outline-only.

Both run from `HighlightMaterial` / `ClearHighlightMaterial` in `TurboTwinToolsFrameworkSubsystem`, so the lifecycle matches the existing select/deselect flow.

### Required project setting: Custom Depth-Stencil Pass

The outline/highlight post-process materials are full-screen (`bUnbound`) and mask via the **custom-depth stencil** buffer (`SetCustomDepthOnMeshes` writes `SetCustomDepthStencilValue`). This requires the project's **Custom Depth-Stencil Pass = "Enabled with Stencil"** (`r.CustomDepth=3`). The engine default is `1` (depth only, no stencil); with stencil unallocated the PP material samples garbage and **smears across the entire screen**.

`EnsurePostProcessSetup` enforces this at runtime — it forces `r.CustomDepth=3` (via the console variable, `ECVF_SetByCode`) the first time the PP component is created, so any project using the plugin works without manual config. For packaged builds (and to avoid a one-frame pop on first selection) it's still recommended to also set it explicitly in `Config/DefaultEngine.ini`:

```ini
[/Script/Engine.RendererSettings]
r.CustomDepth=3
```

## Debug logs

Category: `LogTwinCascade`. Set to `Verbose` (`Log LogTwinCascade Verbose`) to see per-twin apply/clear events.

Key messages to watch:
- `TwinRelationshipCascadeSubsystem initialized (binding deferred to OnWorldBeginPlay)` — subsystem construction.
- `Bound to UTwinHighlightSubsystem (world=...)` / `Bound to UTurboTwinToolsFrameworkSubsystem (world=...)` — delegate binding on `OnWorldBeginPlay`. Errors at this step mean the matching trigger type won't fire.
- `Loaded N cascade rules from STDB` — fired by `RebuildActiveRules` on session-ready and on every table change. `N=0` means no rules are published for this project.
- `Created N cascade effects for selection on twin '...'` — a rule fired and produced effects.
- `Rule '...' matched trigger on '...' but found no related twins` — probable relationship-name mismatch or no instances in the DB.
- `twin '...' has no visual model meshes` — likely `bAutoLoadVisualModels=False` and the target's model isn't loaded.
- `AcquireSlotSwap: twin '...' refcount 0->1 ...` / `ReleaseSlotSwap: twin '...' refcount 1->0 (restored originals)` — the ref-counted shared-state transitions (same for `AcquireHide` / `ReleaseHide`). For overlapping triggers on one parent you should see the count rise then fall back to 0 exactly once; an acquire/release imbalance trips the `ensureMsgf` in `Deinitialize` (dev), which then force-restores as defensive teardown.

## Common gotchas

1. **Delegate binding must happen in `OnWorldBeginPlay`**, not `Initialize`. `UWorldSubsystem` Initialize order is not guaranteed — both dependent subsystems may still be null at that point.
2. **Relationship name is case-sensitive** and must match the DTDL spelling exactly. `locatedIn` ≠ `isLocatedIn` ≠ `LocatedIn`.
3. **`Direction=Incoming`** means "the trigger twin is the TARGET" of the relationship. For "fade everything located in the selected area", the rule is `locatedIn / Incoming`.
4. **Rules live in STDB, not INI.** Earlier versions backed rules with `+RelationshipCascadeRules=...` entries in `DefaultGame.ini`. That UPROPERTY has been removed — INI entries are silently ignored. Use the webclient Project Config → Cascade Rules tab, or call the `add_relationship_cascade_rule` reducer directly.

See the full doc for architecture diagrams, the OnSelectionModified lifecycle, debugging walkthroughs, and known limitations.
