# Cascade Rules

Cascade rules let you define how visual effects spread across related twins when a twin is selected or highlighted in the 3D scene. For example, selecting a building can automatically fade all equipment located inside it, or highlighting a sensor can wireframe every asset it feeds. A rule can also act on the selected twin itself: select a plant building and it turns transparent, so you see what is inside.

## How It Works

When a user selects or highlights a twin, the cascade system:

1. Checks all configured rules to find which ones apply
2. Walks the twin's DTDL relationships in the configured direction
3. Applies the specified visual effect to every related twin found
4. Restores the original appearance when the twin is deselected or the highlight clears

Rules are stored per project in SpacetimeDB and sync live to every connected client, the Unreal application and the web 3D viewer alike, with no rebuild or restart needed. Both clients evaluate the same rules the same way, so a rule authored once behaves identically in each.

## Rule Fields

| Field | Description | Example |
|-------|-------------|---------|
| `relationship_name` | DTDL relationship name to follow. **Case-sensitive.** Must be empty when `direction` is `SelfOnly`, and is required otherwise. | `"locatedIn"` |
| `trigger_dtmi` | Optional model filter. When set, the rule only fires if the selected twin matches this DTMI or inherits from it. Set to `null` for a global rule that applies to any twin. | `"dtmi:com:example:Building;1"` or `null` |
| `direction` | Which end of the relationship the selected twin is on, or `SelfOnly` for a rule that acts on the selected twin itself. | `"Incoming"`, `"Outgoing"`, `"All"`, or `"SelfOnly"` |
| `triggers` | Which user actions fire this rule. | `["Select"]`, `["Highlight"]`, or `["Select", "Highlight"]` |
| `effect` | Visual effect to apply to the related twins. | `"Transparent"`, `"Highlight"`, `"Hide"`, `"Wireframe"` |
| `opacity` | Opacity value (0.0–1.0) for the Transparent effect. Only used when `use_override_opacity` is true. | `0.15` |
| `use_override_opacity` | Whether to override the material's default opacity. | `true` / `false` |
| `override_color` | RGBA color override for effects that support tinting. Only used when `use_override_color` is true. | `{ r: 0.1, g: 0.9, b: 0.3, a: 1.0 }` |
| `use_override_color` | Whether to override the material's default color. | `true` / `false` |
| `max_depth` | Extra hops beyond the direct relationship. `0` = direct only, `1` = two hops, `-1` = unlimited. See [Traversal Depth](#traversal-depth). | `0` |

## Understanding Direction

Direction determines which end of the relationship the **selected twin** sits on:

- **Incoming** — the selected twin is the **target** of the relationship. Use this for containment: selecting a Room cascades to everything `locatedIn` the Room.
- **Outgoing** — the selected twin is the **source** of the relationship. Use this for feeds/outputs: selecting a Sensor cascades to everything the Sensor `feeds`.
- **All** — traverse in both directions.
- **SelfOnly**: follow no relationship. The effect lands on the selected twin itself. See [Acting on the selected twin](#acting-on-the-selected-twin).

```mermaid
flowchart LR
    Pump -->|locatedIn| Room
    Valve -->|locatedIn| Room
    Sensor -->|locatedIn| Room
    
    style Room fill:#f96,stroke:#333
```

In this example, selecting **Room** with a rule `locatedIn / Incoming` would cascade to Pump, Valve, and Sensor — because they all have `locatedIn` pointing **at** the Room.

## Visual Effects

| Effect | What it does |
|--------|-------------|
| **Transparent** | Replaces the twin's materials with a transparent material. Useful for fading context objects. |
| **Wireframe** | Replaces the twin's materials with a wireframe material. Useful for showing structure without obscuring the view. In the Unreal application, a twin whose model uses Nanite (most imported models) shows the pulsing highlight instead, because Nanite does not render wireframe materials. A project that sets an opaque or masked Wireframe material (for example a grid) keeps that material on Nanite models. |
| **Highlight** | Applies a pulsating highlight overlay. Same visual as the highlight system used by AI agents. |
| **Hide** | Hides the twin's visual model entirely. Useful for decluttering the scene around a selection. |

All effects are reversible — the original materials and visibility are restored when the trigger clears.

## Acting on the selected twin

A rule with direction **SelfOnly** follows no relationship. Its one target is the twin that was selected or highlighted. Use it with the Transparent effect on a container model (a building, an enclosure, a vessel) to see inside it the moment you select it:

```
add_relationship_cascade_rule(
    "",                                  -- relationship_name: empty for SelfOnly
    "dtmi:com:example:Building;1",       -- trigger_dtmi: only buildings
    "SelfOnly",                          -- direction
    ["Select"],                          -- triggers
    "Transparent",                       -- effect
    0.3,                                 -- opacity
    true,                                -- use_override_opacity
    { r: 1.0, g: 1.0, b: 1.0, a: 1.0 },  -- override_color
    false,                               -- use_override_color
    0                                    -- max_depth: ignored for SelfOnly
)
```

What is different for a SelfOnly rule:

- `relationship_name` must be empty, and `max_depth` is ignored.
- The **Hide** effect is refused: hiding the twin you just selected would leave nothing to see or click.
- `trigger_dtmi` works as for any rule. Leave it empty to make every twin react, or set it so only one model does. A model-specific SelfOnly rule takes priority over a global one, see [Model Specificity](#model-specificity).
- SelfOnly rules and relationship rules combine. Selecting a building can fade the building (a SelfOnly rule) and highlight the equipment located in it (a `locatedIn / Incoming` rule) at the same time.

!!! note "Web 3D viewer"
    The limits listed for the web viewer apply here too. A SelfOnly Transparent rule fades a model loaded as a whole GLB file; a model delivered as streamed 3D Tiles keeps its normal appearance for now. Wireframe shows as the highlight glow, so it does not reveal what is inside: use Transparent for that. When the twin is highlighted by an AI agent (the Highlight trigger), the agent's own highlight glow stays on the twin and a SelfOnly Transparent rule does not fade it; the Select trigger is the one to use for seeing inside.

!!! note "Web 3D viewer differences"
    The web viewer renders the same four effects with two differences from the Unreal application. **Wireframe** is shown as the pulsing highlight glow, because browser graphics APIs offer no wireframe rendering mode. **Transparent** applies to models loaded as whole GLB files; a model delivered as streamed 3D Tiles (large models are converted automatically) keeps its normal appearance under a Transparent rule for now, while Highlight and Hide work on both kinds. The Transparent effect's color override is not applied in the web viewer; the opacity override is.

### Color and Opacity Overrides

Each rule has independent flags for overriding the effect material's default color and opacity:

- **`use_override_color = false`** — the effect material uses its authored default color. Set to `true` and provide `override_color` to tint.
- **`use_override_opacity = false`** — the effect material uses its authored default opacity. Set to `true` and provide `opacity` to control fade level. Only meaningful for the Transparent effect.

You can override just color, just opacity, both, or neither.

## Model Specificity

When multiple rules match the same relationship and direction, the system picks the **most specific** DTMI match:

| Rule | `trigger_dtmi` | What it matches |
|------|---------------|-----------------|
| Global | `null` | Any twin |
| Base model | `"dtmi:com:example:Asset;1"` | Twins of this model or any child model |
| Specific model | `"dtmi:com:example:Pump;1"` | Only twins of this exact model |

If all three exist for the same `locatedIn / Incoming` rule, selecting a Pump uses the Pump-specific rule. Selecting a Valve (which extends Asset but isn't a Pump) uses the Asset rule. Selecting an unrelated twin uses the global rule.

Rules targeting **different** relationships are independent and all fire simultaneously.

## Managing Rules in the Webclient

The webclient provides two complementary places to manage cascade rules:

### Project Config — Cascade Rules tab (full editor)

`Project → Config → Cascade Rules`

This is the primary editor — a full table of every rule in the project with add, edit, and delete:

| Column | Description |
|--------|-------------|
| Relationship | The DTDL relationship name the rule targets, or *(self)* for a SelfOnly rule |
| Direction | Incoming, Outgoing, All, or SelfOnly |
| Triggers | Select, Highlight, or both — shown as chips |
| Effect | Transparent / Wireframe / Highlight / Hide — shown as a chip with a small color swatch when an override color is set |
| DTMI Filter | The model DTMI the rule scopes to, or *(global)* if it applies to any twin |
| Depth | `0` for the direct relationship only, `N` for N extra hops beyond it, `∞` for unlimited |
| Actions | Edit (pencil) and Delete (trash) icons per row |

Click **Add Rule** in the toolbar to open the rule dialog. The dialog fields:

- **Relationship Name** — strict dropdown populated from the DTDL relationships in this project. You can only pick from existing relationships, not type free-form names. Prevents typos that would cause a rule to silently never fire.
- **Trigger DTMI** — optional autocomplete populated from the project's DTMIs. Leave empty for a global rule that fires for any selected twin. Pick a specific DTMI to limit the rule to that model and its descendants.
- **Direction** — Incoming, Outgoing, All, or Self only. Choosing Self only hides the Relationship Name and Max Depth fields and removes Hide from the effects, because the rule acts on the selected twin itself.
- **Triggers** — multi-select chips for Select and Highlight.
- **Effect** — Transparent, Wireframe, Highlight, or Hide.
- **Override material's default opacity** — checkbox. Only shown when Effect is Transparent. When checked, exposes an opacity slider (0–1).
- **Override material's default color** — checkbox. When checked, exposes a native color picker plus an alpha slider.
- **Max Depth** — number input. Extra hops beyond the direct relationship: `0` = direct only, `1` = two hops, `-1` = unlimited.

Saving the dialog calls the appropriate reducer. The success/error result is reported back as a snackbar at the bottom of the screen.

### Model Details — Relationships tab (per-relationship view)

`Project → Models → (open a model) → Relationships`

Each relationship row on the Relationships tab now shows the cascade rules that apply to it (filtered to rules whose `relationship_name` matches AND whose `trigger_dtmi` is empty/global, the model's own DTMI, or one of its DTDL ancestors). SelfOnly rules belong to no relationship, so they are not listed here: find and edit them on the Project Config page.

For each relationship row:
- **Add Rule** icon (➕) opens the same dialog with the relationship name and the model's DTMI pre-filled. Quick way to scope a rule to "this model selecting via this relationship."
- Each existing rule shows its direction, effect, and trigger chips inline, plus:
  - **Edit** (pencil) — opens the dialog to modify the rule.
  - **Delete** (trash) — confirms then removes the rule.

This view is contextual — you see only the rules relevant to the model you're inspecting. To see *all* rules in the project, use the Project Config → Cascade Rules tab.

When you delete a relationship from a model and that leaves its cascade rules with nothing to fire on (no other model declares the relationship and no relationship of that name remains), the confirm dialog offers a checkbox to delete those rules too; leave it unticked to keep them.

### Live sync

All edits propagate immediately to every connected client, Unreal and web viewer. The next selection or highlight event uses the updated rules — no rebuild, no client restart, no page reload, no Unreal Editor reload.

### Direct reducer calls (advanced)

If you prefer to script changes, the underlying reducers are:

```
add_relationship_cascade_rule(
    "locatedIn",                         -- relationship_name
    null,                                -- trigger_dtmi (null = global)
    "Incoming",                          -- direction
    ["Select"],                          -- triggers
    "Transparent",                       -- effect
    0.15,                                -- opacity
    true,                                -- use_override_opacity
    { r: 1.0, g: 1.0, b: 1.0, a: 1.0 },  -- override_color
    true,                                -- use_override_color
    0                                    -- max_depth
)

update_relationship_cascade_rule(rule_id, ...)  -- same fields plus rule_id
delete_relationship_cascade_rule(rule_id)
```

The webclient just calls these on your behalf.

## Traversal Depth

The `max_depth` field is the number of **extra** hops to follow beyond the direct relationship:

| Value | Behavior |
|-------|----------|
| `0` | Direct relationships only (one hop) |
| `1` | Direct relationships plus one more level (two hops) |
| `N` | N + 1 hops in total |
| `-1` | Unlimited depth (with automatic loop detection) |

For most containment hierarchies (`locatedIn`, `partOf`), `0` (direct only) is sufficient. Use deeper traversal for graph structures like supply chains or network topologies.

!!! warning "Loop detection"
    The system tracks visited twins during traversal. If a relationship graph contains cycles (A → B → C → A), each twin is visited at most once per cascade evaluation. The walk is breadth-first, so every reachable twin is found at its shortest distance and the depth limit is exact. A hard cap of 100 nodes prevents runaway traversal.

## Example: Mining Site

A mining project with areas containing equipment:

```
Mine Site
├── Processing Area
│   ├── Crusher-01 (locatedIn → Processing Area)
│   ├── Conveyor-01 (locatedIn → Processing Area)
│   └── Screen-01 (locatedIn → Processing Area)
└── Stockpile Area
    └── Loader-01 (locatedIn → Stockpile Area)
```

**Rule:** When the user selects an area, fade all equipment inside it to 15% opacity.

```
add_relationship_cascade_rule(
    "locatedIn", null, "Incoming", ["Select"],
    "Transparent", 0.15, true,
    { r: 0.0, g: 0.0, b: 0.0, a: 1.0 }, false, 0
)
```

Selecting **Processing Area** → Crusher-01, Conveyor-01, and Screen-01 become transparent. Deselecting restores them.

**Adding a model-specific override:** When the user selects a *Crusher* specifically, hide the equipment instead of fading it.

```
add_relationship_cascade_rule(
    "locatedIn", "dtmi:mining:Crusher;1", "Incoming", ["Select"],
    "Hide", 0.0, false,
    { r: 0.0, g: 0.0, b: 0.0, a: 1.0 }, false, 0
)
```

Now selecting a Crusher hides its children, while selecting any other area type still fades them (the global rule applies).

## Related

- [Relationship Patterns](relationships.md) — how to define and create DTDL relationships
- [Camera System](../unreal-plugin/camera-system.md) — orbit and focus behavior when selecting twins
