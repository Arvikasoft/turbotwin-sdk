---
name: tt-query
description: Natural language queries against TurboTwin data
---

# Natural Language Query

Translate the user's natural language question into the appropriate MCP tool calls and return the results.

## Steps

1. **Understand the question.** The user will ask something in plain English about their digital twin data. Examples:
   - "How many twins are there?"
   - "Show me all thermostats"
   - "What properties does twin sensor-1 have?"
   - "Which twins are connected to building-1?"
   - "Find anything related to temperature"
   - "What was the temperature at 3pm yesterday?"

2. **Translate to tool calls.** Map the question to the right MCP tool:

   | Question Type | Tool | Parameters |
   |--------------|------|------------|
   | Count/list twins | `query_table` | `tableName: "digital_twin"` |
   | Filter by model type | `query_table` | `tableName: "digital_twin"`, `filterField: "dtmi"`, `filterValue: "<dtmi>"` |
   | Twin properties and values | `get_twin_info` | `twinId: "<id>"` |
   | Outgoing relationships | `query_table` | `tableName: "twin_relationship_instance"`, `filterField: "sourceTwinId"`, `filterValue: "<id>"` |
   | Incoming relationships | `query_table` | `tableName: "twin_relationship_instance"`, `filterField: "targetTwinId"`, `filterValue: "<id>"` |
   | Keyword search | `search_tables` | `query: "<keywords>"` |
   | Historical/time data | `query_temporal` | `module: "core"` or `"telemetry"`, `sql: "<temporal SQL>"` |
   | Telemetry values | `query_table` | `tableName: "primitive_telemetry_double"` (or String/Bool/Integer/Long), `filterField: "streamId"` |
   | Model schema | `query_table` | `tableName: "dtdl_interface"` then `dtdl_property`/`dtdl_relationship`/`dtdl_telemetry` |

3. **Run the tool calls** and answer with the returned data values, not only metadata.

4. **Offer follow-ups.** Suggest related questions the user might want to ask next.

## Key Table Names Reference

- `digital_twin` - Twin instances (fields: twinId, dtmi)
- `twin_property` - Property names per twin (fields: propertyId, twinId, name). The values live in `primitive_property_<type>` (fields: propertyId, twinId, value).
- `twin_relationship_instance` - Relationships (fields: sourceTwinId, targetTwinId, name)
- `dtdl_interface` - Model definitions (field: dtmi)
- `dtdl_property` - Model property schemas (fields: parentDtmi, name)
- `dtdl_relationship` - Model relationship schemas (fields: parentDtmi, name)
- `dtdl_telemetry` - Model telemetry schemas (fields: parentDtmi, name)
- `twin_telemetry_link` - Twin-to-stream links, in core (fields: twinId, streamName, telemetryName)
- `primitive_telemetry_double`, `primitive_telemetry_string`, ... - one row per stream, keyed by the unique `streamName`, holding its latest `value` and `eventTime`. To find a stream, call `list_telemetry_streams` (optional `query` name fragment): it returns the exact name, type, latest value and linked twins.
- `simulation_config` - Simulator configurations
- `active_simulation` - Active simulations
