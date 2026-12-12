---
name: turbotwin-app
description: Build or test a custom app using TurboTwin SDKs, including TypeScript dashboards, Python clients and React apps with the TurboTwin 3D viewer. Use when the deliverable is an app or integration.
---

# Build a TurboTwin app

Ask what decision the app should support. Pick one interaction to test, such as selecting a zone or filtering pumps by pressure.

- Check the intended account, instance and project with TurboTwin MCP. Use `get_connection_status`, `switch_project` for the named project and `get_project_config`. Never read stored credentials or put a token in chat, source or a web bundle. The person signs in, accepts terms and creates a Free project when needed. Keep development invitations separate from production signup.
- Call `read_guide` with topic `build-app`. Use the installed package's public exports and pin compatible versions. For graph changes follow the turbotwin skill. A read-only dashboard needs no writes. Keep local fixture tests available without a login and identify sample data on screen.
- For TypeScript use the browser SDK entry and typed queries where available. Start with Core and only connect to additional modules that exist. Use the instance's registered sign-in origin and redirects. A console session does not grant a new app browser access. Treat missing app registration as a blocker for live mode.
- For 3D confirm matching published versions of `@turbotwin/sdk` and `@turbotwin/viewer-react` at 0.15.0 or later. Use the instance's same-origin viewer through ViewerHostProvider and ViewerPage. Verify selection against a real bound asset. Never present custom graphics as the TurboTwin viewer.
- Verify IDs, values, units and timestamps against Core and test an empty project, a threshold crossing and disconnection. Never silently replace a failed live connection with sample data. Report which commands passed, what was verified on the hosted project and any remaining setup. Ask before deploying or enabling paid services.
