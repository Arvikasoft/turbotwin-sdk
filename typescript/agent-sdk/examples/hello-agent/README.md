# Hello Agent Example

Minimal TurboTwin agent using the Agent SDK's `AgentRunner`.

## Quick Start

1. Copy `turbotwin-agent.json` and fill in your credentials
2. Install dependencies: `npm install` (Node.js `^22.18 || ^24.11 || >=26`: `npm run build` uses Vite+)
3. Run in dev mode: `npm run dev`

## Config File

Edit `turbotwin-agent.json` before the first run: set `connection.uri` to your
instance URL (for example `wss://twin.example.com`), and fill in your org, service
token and API keys.
See the [Agent SDK docs](../../README.md) for the full config schema.

## Docker

The image is built from the SDK packages that `package.json` links with `file:`
paths: `@turbotwin/agent-sdk` (two directories up), `@turbotwin/sdk` and the
SpacetimeDB SDK that `@turbotwin/sdk` links. `docker-compose.yml` passes each one
as a build context. Build them first, so that each has its `dist/` (in the two
TurboTwin packages `npm install` does that), then:

```bash
docker compose up --build
```

## What This Agent Does

- Connects to SpacetimeDB modules (core, telemetry, memory, multiplayer)
- Joins the multiplayer session as "Hello Agent"
- Listens for chat messages and responds using GPT-4o
- Exposes a `/health` endpoint on port 3000
