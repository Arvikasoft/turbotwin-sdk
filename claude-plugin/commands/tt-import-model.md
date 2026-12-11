---
name: tt-import-model
description: Import DTDL models from a JSON file into TurboTwin
---

# Import DTDL Model

Import Digital Twin Definition Language (DTDL) models from a JSON file on disk into TurboTwin.

## Steps

1. Ask the user which file to import if not provided as an argument. The file should be a `.json` file containing DTDL model definitions (either a single model object or an array of models).

2. Read the file from disk using the Read tool to get its contents.

3. Validate the JSON is well-formed. Check that it contains DTDL-like structure (look for `@type`, `@id`, `@context` fields). If it looks invalid, warn the user before proceeding.

4. Confirm the parameters with `get_reducer_info` (`name: "AddModelsFromJson"`), then call `call_reducer` with:
   - `reducerName`: `"AddModelsFromJson"`
   - `params`: `{ "json": "<the file contents as a string>" }`

5. After the reducer call, verify the import by querying the models:
   - Call `query_table` with `tableName: "dtdl_interface"` to list the imported models
   - For each model, call `query_table` with `tableName: "dtdl_property"`, `filterField: "parentDtmi"`, `filterValue: "<the model's @id>"` to show its properties

6. Present a summary:
   - Number of models imported
   - For each model: its DTMI (`@id`), display name, and list of properties/telemetry/relationships defined

If the reducer returns an error, show the error message and suggest common fixes:
- Ensure `@context` is set to a valid DTDL version (e.g., `"dtmi:dtdl:context;3"`)
- Ensure each model has a unique `@id` in DTMI format (e.g., `"dtmi:com:example:Thermostat;1"`)
- Check for circular `extends` references
