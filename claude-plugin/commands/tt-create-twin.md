---
name: tt-create-twin
description: Interactively create a digital twin with properties
---

# Create Digital Twin

Guide the user through creating a new digital twin instance.

## Steps

1. **Choose a model.** Query available DTDL models:
   - Call `query_table` with `tableName: "dtdl_interface"` to list all models
   - Present the models to the user with their DTMI and display name
   - Ask the user to pick a model (or let them type a DTMI directly)

2. **Set the twin ID.** Ask the user for a unique twin ID. Suggest a sensible default based on the model name (e.g., for `dtmi:com:example:Thermostat;1`, suggest `thermostat-1`).

3. **Create the twin.** Confirm the parameters with `get_reducer_info` (`name: "AddTwin"`), then call `call_reducer` with:
   - `reducerName`: `"AddTwin"`
   - `params`: `{ "twin_data": { "twin_id": "<user's twin ID>", "dtmi": "<selected model DTMI>" } }`

4. **Set properties (optional).** Query the model's properties:
   - Call `query_table` with `tableName: "dtdl_property"`, `filterField: "parentDtmi"`, `filterValue: "<the model DTMI>"`
   - Show the user each property with its name, schema type, and description
   - Ask if they want to set values for any properties

5. **For each property the user wants to set**, call `update_twin_property` with
   `{ "twinId": "<twin ID>", "propertyName": "<property name>", "propertyValue": "<value as plain text, no added quotes; an object or list as JSON>" }`.

6. **Verify and summarize.** Call `get_twin_info` with `{ "twinId": "<twin ID>" }`. It returns the twin's model and its properties with their current values. Present a summary of what was created.
