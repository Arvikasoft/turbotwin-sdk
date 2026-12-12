# Change what you see when you select a twin

Use a cascade rule to see through a building or highlight the equipment
inside it. Set the rule once for the project. Both the web viewer and
Unreal receive the rule, though they [render some effects differently](#acting-on-the-selected-twin).

## How It Works

For example, to highlight a pump when you select its room, first check
that the pump has a `locatedIn` [relationship](relationships.md) to the room.

1. Open **Project → Config → Cascade Rules → Add Rule**.
2. Choose `locatedIn`, **Incoming**, **Select** and **Highlight**. Leave
   **Max Depth** at `0` to affect only direct links.
3. Save, then select the room. Check that the pump lights up. Deselect
   the room to restore the original appearance.

For a rule that changes the selected building itself, choose [Self only](#acting-on-the-selected-twin).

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

    style Room fill:#e07012,stroke:#161616,color:#0a0a0a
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

Leave `relationship_name` empty. TurboTwin ignores `max_depth` and rejects
**Hide** for this direction. Use `trigger_dtmi` to restrict the effect to a
model and its descendants. A specific model takes priority over a global
rule. You can combine rules to fade a building and highlight its contents.

!!! note "Web 3D viewer"
    **Transparent** fades whole GLB models. Streamed 3D Tiles retain their
    normal appearance. **Highlight** and **Hide** work with both formats.
    **Wireframe** appears as a pulsing glow. To see inside a GLB, use
    **Transparent** with **Select**. An AI agent's highlight glow takes
    precedence over a **SelfOnly** fade triggered by **Highlight**.

### Color and Opacity Overrides

To tint an effect, set `use_override_color` and supply `override_color`.
For **Transparent**, set `use_override_opacity` and supply `opacity` between
0 and 1. Leave a flag off to keep the corresponding material default.
The web viewer honors opacity but ignores the **Transparent** color override.

## Model Specificity

When multiple rules match the same relationship and direction, the system picks the **most specific** DTMI match:

| Rule | `trigger_dtmi` | What it matches |
|------|---------------|-----------------|
| Global | `null` | Any twin |
| Base model | `"dtmi:com:example:Asset;1"` | Twins of this model or any child model |
| Specific model | `"dtmi:com:example:Pump;1"` | Pump or a descendant without a more specific rule |

If all three exist for the same `locatedIn / Incoming` rule, selecting a Pump uses the Pump-specific rule. Selecting a Valve (which extends Asset but isn't a Pump) uses the Asset rule. Selecting an unrelated twin uses the global rule.

Rules targeting **different** relationships are independent and all fire simultaneously.

## Managing Rules in the Webclient

Manage project-wide rules from **Config** or focus on a single model in **Model Details**.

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

Choose **Add Rule** to open the editor. Select an existing relationship,
then choose a trigger, direction and effect. For a global rule leave
**Trigger DTMI** empty. To scope it to a model and its descendants, choose
the model's DTMI.

**Self only** hides the relationship and depth controls and removes **Hide**
from the effects. For a color override, choose a color and alpha. The opacity
slider appears only for **Transparent**. Save and check the status message.

### Model Details — Relationships tab (per-relationship view)

Open **Project → Models**, select a model, then choose **Relationships**.
Each row shows rules for that relationship, including global rules and rules
from ancestor models. **Add Rule** fills in the name and model for you.
Use the pencil to edit a rule or the trash icon to delete it. Manage
**SelfOnly** rules in **Project → Config → Cascade Rules**.

If you remove the last declaration of a relationship and no instances
remain, the confirmation dialog offers to remove its rules too. Leave the
box unchecked to keep them.

### Live sync

Connected clients receive edits immediately. Select or highlight the twin
again to test the change.

### Direct reducer calls (advanced)

These examples show reducer arguments in order. Use the generated bindings for your language.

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

To hide equipment in stockpile areas only, add a more specific rule. This example assumes **Stockpile Area** uses the `StockpileArea` model.

```
add_relationship_cascade_rule(
    "locatedIn", "dtmi:mining:StockpileArea;1", "Incoming", ["Select"],
    "Hide", 0.0, false,
    { r: 0.0, g: 0.0, b: 0.0, a: 1.0 }, false, 0
)
```

Select **Stockpile Area** to hide Loader-01. The global fade still applies when you select **Processing Area**.

## Related

- [Relationship Patterns](relationships.md) — how to define and create DTDL relationships
- [Camera System](../unreal-plugin/camera-system.md) — orbit and focus behavior when selecting twins
