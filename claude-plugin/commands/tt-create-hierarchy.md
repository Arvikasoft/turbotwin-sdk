---
name: tt-create-hierarchy
description: Build a parent-child twin hierarchy with relationships
---

# Create Twin Hierarchy

Guide the user through building a hierarchical tree of digital twins connected by relationships.

## Steps

1. **Understand the hierarchy.** Ask the user to describe the hierarchy they want to build. For example:
   - "A building with 3 floors, each floor has 2 rooms"
   - "A factory with production lines and machines"
   - "A vehicle with subsystems"

2. **Check available models.** Call `query_table` with `tableName: "dtdl_interface"` to list available DTDL models. Show the user what models exist. If the needed models are missing, suggest importing them first with `/tt-import-model`.

3. **Check available relationship types.** For each model that will be a parent, call `query_table` with `tableName: "dtdl_relationship"`, `filterField: "parentDtmi"`, `filterValue: "<parent model DTMI>"` to see what relationship types are defined in the model.

4. **Plan the hierarchy.** Present a tree-view plan to the user showing:
   - Each twin to be created (with proposed twin IDs)
   - The relationships connecting them
   - Ask user to confirm or adjust before proceeding

5. **Create twins top-down.** Confirm the parameters of `AddTwin` and `AddRelationship` with `get_reducer_info` once. For each twin in the hierarchy (starting from the root):
   - Call `call_reducer` with `reducerName: "AddTwin"`, `params: { "twin_data": { "twin_id": "<id>", "dtmi": "<model DTMI>" } }`

6. **Create relationships.** For each parent-child connection:
   - Call `call_reducer` with `reducerName: "AddRelationship"`, `params: { "source_twin_id": "<parent twin ID>", "target_twin_id": "<child twin ID>", "relationship_name": "<relationship name from the DTDL model>", "properties": [] }`

7. **Verify the hierarchy.** After all twins and relationships are created:
   - Call `query_table` with `tableName: "digital_twin"` to list all created twins
   - Call `query_table` with `tableName: "twin_relationship_instance"` to list all relationships
   - Present the completed hierarchy as an indented tree view

## Tips for the User

- Relationship names must match those defined in the DTDL model (e.g., `"hasFloor"`, `"contains"`)
- Twin IDs must be unique across the entire system
- For large hierarchies (10+ twins), consider using `/tt-import-model` with a JSON file containing the full graph via `ImportDtdlGraphFromJson` instead
