# Get access to TurboTwin

Use the instance URL and email address from your invitation. If you don’t have an invitation, contact the person onboarding your team.

## Getting an account

1. Ask your organization administrator to open **People → Invite people** and select your project and role. A project administrator can grant Reader or Writer access to their own project.
2. **New account** — follow the invitation email and create your account. **Existing account** — sign in with the invited address. You may already have access without a new email. If you received a link, open it while signed in with that address.
3. Select the organization and project in the web app. Open your user menu to check your [role](concepts.md#roles-and-permissions).

If the project is missing, check the email address and organization first. If you can open a project but cannot see **Import**, ask for Writer access. The platform team creates new organizations and invites the first administrator.

## While access is by invitation

Development access requires an invitation. Each person reviews the development terms in the web console on their next visit and again if the terms change. Development is free, with no service-level agreement. The environment can change or reset at any time. Keep your own backups.

Use only data you have the right to share. Check permissions and agreements before uploading personal or restricted data. For sign-in problems or data removal, contact the person who onboarded your team.

Development can move ahead of the SDK you installed. Check the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK) for breaking changes. If you use Claude Code, [enable automatic plugin updates](claude-plugin/installation.md#install).

## Platform structure

| Scope | Example | What it identifies |
| --- | --- | --- |
| Platform account | `https://app.your-instance.turbotwin.cloud` | Where you sign in |
| Organization | `mycompany` | Your team and its shared services |
| Project | `factory` | The graph you want to open |

## Finding your values

**Using the web app?** You can [open the sample project](quickstart.md) without any connection settings.

**Developing a client?** Ask an administrator to confirm the organization and project slugs under **Organization → Projects**. Use these exact identifiers in your configuration. For a browser app, [register the origin and redirects](typescript/browser-client.md) before testing sign-in.

**Running a service?** Open **Organization → Services** and choose the registered service. [Connection Details](authentication.md#connection-details) provides a configuration block for that service. It contains a secret. Keep it out of source control, browser code, chat and screenshots.

## Server URI

The web app uses an HTTPS address. An SDK connects to the database server at `STDB_URI`. Copy the value from Connection Details or ask your administrator. Cloud connections use `wss://`. A local server might use `ws://localhost:3000`.

## Database naming convention

Project databases use `{org}-{project}-{type}`. Organization databases use `{org}-{type}`. For the example above, a client might use these names.

| SDK configuration | Database | Scope |
| --- | --- | --- |
| `STDB_CORE_MODULE` | `mycompany-factory-core` | Project |
| `STDB_TELEMETRY_MODULE` | `mycompany-factory-telemetry` | Project, once deployed |
| `STDB_MULTIPLAYER_MODULE` | `mycompany-mp` | Organization |
| `STDB_MEMORY_MODULE` | `mycompany-agents` | Organization, agent memory only |

Every organization also has `mycompany-org` and the asset database `mycompany-assets`. A name alone doesn’t tell you whether the module is available. A new project has only Core; an org admin adds Telemetry from **Projects → ⋮ → Deploy Modules** (or **Deploy Modules** on the project's page).

## Next steps

Choose [interactive or service authentication](authentication.md), [install the SDK](typescript/packages.md) or [connect an MCP client](mcp-server/setup.md).
