---
name: tt-explore
description: Browse and explore twins, relationships, properties, and models
---

# Explore TurboTwin Data

Browse the digital twin graph interactively -- twins, their properties, relationships, and DTDL models.

## Steps

1. **Start with an overview.** Call `get_table_info` on `digital_twin`, `dtdl_interface` and
   `twin_relationship_instance` (each counts one table on the server; `list_tables` counts only the
   tables this session holds). Present a quick summary: the number of twins, models and relationships.

2. **Ask what to explore.** Offer these options:
   - **Twins** - List digital twins, filter by model type
   - **Models** - Browse DTDL interface definitions
   - **Properties** - View property values for a specific twin
   - **Relationships** - See how twins are connected
   - **Search** - Find anything by keyword

3. **Based on the user's choice:**

   **Twins:**
   - Call `query_table` with `tableName: "digital_twin"` (optionally `filterField: "dtmi"`, `filterValue: "<model>"` to filter by type)
   - Show twin IDs grouped by model type

   **Models:**
   - Call `query_table` with `tableName: "dtdl_interface"` to list all models
   - For a specific model, also query `dtdl_property`, `dtdl_relationship`, and `dtdl_telemetry` filtered by that model's DTMI

   **Properties:**
   - Ask which twin to inspect
   - Call `get_twin_info` with `twinId: "<twin ID>"`. It returns the properties with their current values and types.
   - Display properties as a name-value table

   **Relationships:**
   - Call `query_table` with `tableName: "twin_relationship_instance"`
   - Optionally filter by `filterField: "sourceTwinId"` or `filterField: "targetTwinId"`
   - Show relationships as `source --[name]--> target`

   **Search:**
   - Call `search_tables` with the user's search term
   - Show matching results across all tables

4. **Drill down.** After showing initial results, offer to explore further:
   - Click into a specific twin to see its properties and relationships
   - View a model's full definition
   - Follow a relationship to explore connected twins

Continue the exploration loop until the user is satisfied.
