# Quickstart

TurboTwin in about 10 minutes — from logging in to exploring a live twin graph
in 3D. This is the web-client path; developers building apps should also see the
[TypeScript SDK](typescript/getting-started.md), [MCP
Server](mcp-server/setup.md), or [Unreal
Plugin](unreal-plugin/integration-guide.md) tracks.

## What TurboTwin is

TurboTwin models physical things — buildings, factories, mines, vehicles — as a
**graph of digital twins** with live telemetry. Each twin is an instance of a
[DTDL](concepts.md) model, twins connect through named relationships, and
sensor data streams in as time-series telemetry you can query, replay, and
visualize on a map or in real-time 3D.

## Before you start

You need an account and an organization. Access is granted by your org admin —
see [Getting Access](getting-access.md) for the invite flow and how to find
your org and project. Once you can log in to the web client, you're ready.

## The shape of things

Three levels, top to bottom:

| Level | What it is |
|-------|-----------|
| **Platform** | Your platform account: the TurboTwin you sign in to, at your instance URL (the web address you sign in at, e.g. `app.your-instance.turbotwin.cloud`) |
| **Organization** | Your company or team, with its own users and projects |
| **Project** | A set of digital twins — this is where you actually work |

You'll spend your time inside a **project**. Full definitions are in [Core
Concepts](concepts.md).

## Your first 10 minutes

1. **Sign in** at your instance URL. You land in your organization's dashboard.
2. **Open or create a project.** Pick one from the project selector, or create a
   new empty project to experiment in.
3. **Load some data.** The fastest way to see TurboTwin working is to import the
   ready-made [Riverside HQ example](example/README.md) — a small smart building.
   Open **Import** in the project's left menu (Writer role) and drag on
   [`smart-building.json`](example/smart-building.json); native graph JSON
   imports directly, no mapping. (Prefer to build it yourself? Follow [Create
   your first twin](first-twin.md) instead.)
4. **Explore what you imported:**
     - **Digital Twins** — the list of everything in the project; click a twin to see its
       properties.
     - **Graph** — the twins and their relationships as a network (Riverside HQ →
       Floors → Rooms → Thermostats).
     - **Map** and **3D viewer** — every twin has a real position, so it shows up
       geographically and in 3D right away.
     - **Telemetry** — where sensor streams live once data starts flowing. It is
       in the menu for the Writer role, and only when the project has the
       telemetry module.

That's a working digital twin. From here you can send telemetry, add your own
models, and wire in real data sources.

## Where to go next

| You want to... | Start here |
|----------------|-----------|
| Build your first twin by hand, step by step | [Create your first twin](first-twin.md) |
| Understand the core terms and data model | [Core Concepts](concepts.md) |
| Import your own spreadsheets / CSV / IFC | [Import Studio](guides/import-studio.md) |
| Import a CAD drawing or a survey surface (DXF, STL) | [CAD & Survey Import](guides/cad-survey-import.md) |
| Send and query telemetry | [Telemetry guide](guides/telemetry.md) |
| Build an app on the platform | [TypeScript SDK](typescript/getting-started.md) |
| Give Claude/AI access to your twins | [Claude Plugin](claude-plugin/installation.md) |
| Visualize in Unreal Engine | [Unreal Plugin](unreal-plugin/integration-guide.md) |
