---
name: tt-simulate
description: Configure and run telemetry simulations
---

# Simulate Telemetry

Configure and control the TurboTwin simulator module to generate simulated telemetry data.

## Steps

1. **Check simulator status.** Call `get_connection_status` to verify the simulator module is connected. If not, inform the user that the simulator module must be deployed and connected.

2. **Ask what the user wants to do:**
   - **Create a simulation** - Set up a new simulated telemetry source
   - **Start/stop simulations** - Control existing simulations
   - **View simulations** - See current configurations and running simulations
   - **Quick start** - Create and start a simple simulation in one go

3. **Based on the user's choice:**

### View Simulations

1. Call `query_table` with `tableName: "simulation_config"` to list all configurations.
2. Call `query_table` with `tableName: "active_simulation"` to list running simulations.
3. Present configs and active simulations with their status (Running, Paused, Stopped).

### Create a Simulation

1. Gather configuration from the user:
   - **Name**: A descriptive name for the simulation
   - **Target stream**: Which telemetry stream to send data to (list available streams with `list_telemetry_streams`, which returns each stream's exact name and type)
   - **Target twin ID**: Optional twin to associate with
   - **Data type**: Double, Float, Integer, Long, Bool, or String
   - **Pattern**: Random, Sine, Constant, Ramp, or CsvReplay
   - **Pattern config**: Depends on the pattern type:
     - Random: `{"min": 0.0, "max": 100.0}`
     - Sine: `{"amplitude": 50.0, "frequency_hz": 0.0167, "vertical_offset": 50.0}`
     - Constant: `{"value": 42.0}`
     - Ramp: `{"start_value": 0.0, "end_value": 100.0, "steps": 100}`

2. Confirm the parameters with `get_reducer_info` (`name: "CreateSimulationConfig"`), then call `call_reducer` with:
   - `reducerName`: `"CreateSimulationConfig"`
   - `params`: `{ "name": "...", "description": "...", "target_stream_name": "...", "target_twin_id": "...", "data_type": "Double", "pattern_type": "Sine", "pattern_config_json": "{...}", "use_event_time": false, "event_time_start_micros": null, "catchup_factor": 1.0 }`

3. Verify by querying `simulation_config` for the new config.

### Start a Simulation

1. If no config ID given, list configs with `query_table` on `simulation_config` and ask user to pick one.
2. Ask for interval (default: 1000ms) and max iterations (default: 0 = unlimited).
3. Call `call_reducer` with:
   - `reducerName`: `"StartSimulation"`
   - `params`: `{ "config_id": <id>, "interval_ms": <interval>, "max_iterations": <max> }`
4. Confirm the simulation started by querying `active_simulation`.

### Stop/Pause/Resume

- **Pause**: `call_reducer` with `reducerName: "PauseSimulation"`, `params: { "simulation_id": <id> }`
- **Resume**: `call_reducer` with `reducerName: "ResumeSimulation"`, `params: { "simulation_id": <id> }`
- **Stop one**: `call_reducer` with `reducerName: "StopSimulation"`, `params: { "simulation_id": <id> }`
- **Stop all**: `call_reducer` with `reducerName: "StopAllSimulations"`, `params: {}`
- **Clean up stopped**: `call_reducer` with `reducerName: "ClearStoppedSimulations"`, `params: {}`

### Quick Start

1. Ask for minimal info: stream name, pattern type (default: Sine), interval (default: 1000ms).
2. Create the config then immediately start it, combining the Create and Start steps above.
3. Show the user the running simulation and how to view its data with `/tt-telemetry`.
