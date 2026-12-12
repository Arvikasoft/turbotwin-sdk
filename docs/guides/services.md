# Register and run a service

A service gives a connector, bot or other program its own identity in
your organization. You can run it on your own infrastructure with its
token or deploy a container on TurboTwin.

You need an **organization administrator** to register a service. Project
administrators can see **Register Service** but need an organization
administrator to complete the registration.

## Choose a service type

The type determines what the token can access.

| Type | When to use it |
|---|---|
| **Agent** | An AI agent that reads twins and telemetry, joins multiplayer and keeps its own memory. |
| **Connector** | A program that sends external data to the Connector and Telemetry modules. |
| **MCP Server** | An AI client needs access to a project. The server has the same access as an Agent. |
| **Simulator driver** | An external container generates telemetry from the project's simulator settings. The built-in simulator module works without a driver. |
| **Asset Service** | Convert 3D files. Each organization can have one Asset Service. |
| **Server Module** | [Publish and host a Spacetime module](server-modules.md). |
| **External reader** | A notebook, BI tool or data job needs read-only HTTP SQL access to one database. The token expires after 90 days. |
| **Custom** | Choose individual modules for other workloads. |

## Register a service

1. In the web client, open **Organization → Services** (`/org/services`).
2. Choose **Register Service** to open **Add Service**.
3. Enter a short **Name** such as `data-connector`. Optionally add a **Display name** and **Description**.
4. Choose the **Type** and **Project**.
5. Under **Target Modules**, select the databases your service needs. For an agent, include **Multiplayer** and **AgentMemory** so it can write to both.
6. Click **Register**.

## Run it yourself

Copy `SERVICE_CONFIG_JSON` and the `.env` block from **Connection Details**
into your service configuration, then start the service. To retrieve a
token later, open the service and choose **Show Token**.

TurboTwin delivers Simulator and Asset Service tokens directly to their
modules, so these services have no **Show Token** button. For expiration
and renewal, see [service tokens](../authentication.md#service-tokens-headless-apps-and-agents).

## Let the platform run it as a container

1. On the **Services** page, open the **Container Images** tab.
2. Click **Register Image** and give the image a **Name** and **Tag**.
3. In the image's row menu, choose **Push Token**. The dialog gives you the
   **Docker Login**, **Tag** and **Push** commands. Run them to push your image.
4. In the image's row menu, choose **Deploy**. In the **Deploy Service** dialog,
   pick the **Image** and the **Service** you registered, add any
   **Environment Variables**, and click **Deploy**.
5. On the **Services** tab, the service's **Deployment** column goes from
   Requested and Deploying to **Running**.
6. To read its logs, open the service and choose its **Deployment** tab
   (**Service Logs**).

See [Service containers](service-containers.md) to configure startup,
heartbeats, health checks and logging.
