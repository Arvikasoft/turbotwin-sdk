# Explore a sample building

Import Riverside HQ, then follow a room to the thermostat that controls its temperature. You can do this in the web app without installing an SDK.

## Before you start

Sign in at the address in your invitation. Open a **new practice project** where you have the **Writer** role. The sample sets the project origin to Stockholm and clears any Unreal startup map. If you have read-only access, ask a Writer to import the sample. You can then follow along from step 3.

[Get access](getting-access.md) · [Create a twin by hand](first-twin.md) · [Use a coding agent](guides/coding-agent.md)

## Your first 10 minutes

1. **Save the sample.** Download [smart-building.json](example/smart-building.json). If your browser displays the JSON, save the file with its `.json` extension.
2. **Import the graph.** Check the organization and project in the sidebar. Open **Import** and drop the file onto the page. TurboTwin recognizes the graph, so you can skip column mapping. Choose **Fail if anything exists** and select **Import graph**.
3. **Find the lobby.** Open **Graph** and follow the path from Riverside HQ to Floor 1, then to the lobby and its thermostat.
4. **Check the settings.** Open **Digital Twins** and select `thermostat-101`. Its target temperature (`setpoint`) is `21` and its `mode` is `auto`.

![Riverside HQ contains two floors. The lobby on Floor 1 connects to thermostat-101, which has a setpoint of 21.](assets/riverside.svg)

An empty project now has **4 models, 11 twins and 10 relationships**. The [sample guide](example/README.md) lists the rooms and explains how to remove the sample.

## What TurboTwin is

The thermostat is a **twin**. Its **model** defines the properties you can set and the readings it can send. A **relationship** connects it to the lobby. Together, the twins and their relationships form a **graph**.

A target of 21 is a setting. It tells you nothing about the room’s current temperature. To see the difference, [send a reading of 22.5](first-twin.md#5-send-telemetry). That step requires the Telemetry module.

## The shape of things

Your **platform account** is the instance you sign in to. Your **organization** is the team that grants access. Your **project** holds this building and its graph. If you see a different building, check the selected organization and project before importing again.

Will the project run in the Unreal desktop app? Set its location and startup map
first: [Set Up a Project for the Unreal App](guides/unreal-app-project-setup.md).

## Where to go next

- [Place a CAD drawing](guides/cad-survey-import.md) or [import a spreadsheet](guides/import-studio.md).
- [Connect your first TypeScript app](typescript/getting-started.md) or [read the graph in Python](python/getting-started.md).
- [Troubleshoot a missing project or Import menu](getting-access.md).
