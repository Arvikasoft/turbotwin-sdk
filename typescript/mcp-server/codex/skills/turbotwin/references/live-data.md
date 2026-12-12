# Connect a reading

Choose the cheapest path that answers the user's question. Check the actual project modules and allowed costs first. The server, client and installed guide can be different releases. Discover every reducer and its parameters before use.

| What the user has | What to use |
|---|---|
| Core alone | A bounded local script can update a typed property, its unit, source and observation time. No dedicated stream or scheduled polling. |
| A small HTTPS JSON endpoint and Telemetry | Use the database REST poller. It runs after the browser closes. This path does not use a Connector database or a connector process. |
| A local instrument, MQTT broker, Modbus or OPC UA | A connector program near the source, with the correct project permissions and modules. A saved configuration by itself moves no data. Keep hosted workers off for Free. |

## One REST reading through MCP

1. Check Reader or Writer access and confirm the target. For a read-only task, use `list_telemetry_streams` and inspect `twin_telemetry_link`. Stop there.
2. With permission to write, choose a public or authorised endpoint. Inspect a small response. Confirm the unit, timestamp format, quality and missing-value convention. Never treat a missing value as zero. Use the console for credentials. Keep secrets out of URLs, mappings and prompts.
3. On the intended model check `dtdl_telemetry`. Adding a definition affects every twin of this model. On a new model use a DTDL Telemetry with a primitive schema, such as Double. For an existing model inspect `AddModelTelemetry`. Read back `twin_telemetry_link` before creating a link. The server can create the link automatically. Check the twin ID, telemetry name and stream name. Create the matching stream via `CreateNewStream` only if absent.
4. Use `CreateRestEndpoint` and read its ID back from `rest_endpoint`. For a numeric reading shaped like `{"value":[{"value":7.5,"date":1780000000000}]}`, use `CreateResponseMapping` with `jsonPath` set to `value[*].value`, `eventTimeJsonPath` to `value[*].date` and `eventTimeFormat` to `unix_millis`. Set the exact target stream, twin and type. Each array item can produce a reading. Prefer a latest-only endpoint for this test.
5. Check `rest_response_mapping` and existing polling sessions. For the first test use `StartRestPolling` with the endpoint ID, `intervalMs` of 60000 and **maxPolls of 1**. Zero means continuous. Confirm the count, final status and error count in `rest_polling`. Check `rest_poll_log` for values written. If a test session remains active, stop only that session with `StopRestPolling`.
6. Compare the latest value and event time from `list_telemetry_streams` with the source. Check the linked twin in the web client. A 200 response can still produce zero values. Report the last successful observation, any gaps and whether polling stopped. Get permission and a budget before scheduling ongoing work.

## Local connector

Confirm the project has both Telemetry and Connector. Confirm the user can obtain a project-scoped service connection. Leave the configuration disabled until the user is ready to run the local process. An administrator may need to provision the databases or connection. Never elevate the user or create a hosted service to get past that step. Verify a heartbeat, then one real reading with the correct timestamp. Stop the local test and check that it stopped.
