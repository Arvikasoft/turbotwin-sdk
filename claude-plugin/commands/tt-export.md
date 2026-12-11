---
name: tt-export
description: Export twins, relationships, and properties to JSON or CSV
---

# Export TurboTwin Data

Export digital twin data from TurboTwin to a file on disk.

## Steps

1. **Ask what to export.** Offer these options:
   - **Full graph** - All twins, relationships, and properties
   - **Twins only** - Just twin instances
   - **Specific twins** - Filter by model type or twin ID pattern
   - **Telemetry data** - Export telemetry readings

2. **Ask for output format:**
   - **JSON** (default) - Structured DTDL-compatible format
   - **CSV** - Flat tabular format

3. **Ask for output file path.** Suggest a default like `./export-<date>.json`.

4. **Gather the data using MCP tools:**

   **For twins:**
   - Call `query_table` with `tableName: "digital_twin"` (with optional filters) to get all twins
   - For each twin (or the filtered set), call `get_twin_info` with `twinId: "<twin ID>"` to get its properties and current values. It returns at most 25 properties plus the total count. When the count is higher, read the values from the `primitive_property_<type>` tables (filter by `twinId`) and the names from `twin_property` (join on `propertyId`).

   A tool result carries at most 4096 characters of a string, so a value that ends in `… (clipped: N chars in all)` is cut. Export it as it came, and in the report name each twin and property that was cut: the TypeScript SDK's `TableRegistry.queryTable` reads such values whole. A collected property (a JSON array of rows) says so in that note; `query_collected_rows` returns its rows, at most 200 per call.

   **For relationships:**
   - Call `query_table` with `tableName: "twin_relationship_instance"` to get all relationships

   **For models:**
   - Call `query_table` with `tableName: "dtdl_interface"` to get model definitions

   **For telemetry:**
   - Call `query_table` with the appropriate telemetry table (e.g., `primitive_telemetry_double`)

5. **Format the data:**

   **JSON format** - Structure as a DTDL graph:
   ```json
   {
     "twins": [
       { "twinId": "...", "dtmi": "...", "properties": { "prop1": "val1" } }
     ],
     "relationships": [
       { "sourceTwinId": "...", "targetTwinId": "...", "relationshipName": "..." }
     ]
   }
   ```

   **CSV format** - Create flat tables:
   - `twins.csv` - twinId, dtmi columns
   - `properties.csv` - twinId, propertyName, propertyValue columns
   - `relationships.csv` - sourceTwinId, targetTwinId, relationshipName columns

6. **Write the file(s)** to the user's specified path using the Write tool.

7. **Report the results:**
   - Number of twins, properties, and relationships exported
   - File path and size
   - Suggest using `/tt-import-model` or `ImportDtdlGraphFromJson` to re-import the data later
