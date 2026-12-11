# Create, register and deploy a service

A **service** is a non-human identity in your org: an agent, a connector, a
simulator driver, an MCP server, an external reader or your own worker. You
register it to get its token, and you can then run it yourself with that token,
or let the platform run it as a container.

You need to be an **org admin** to register a service. A project admin sees the
**Register Service** button, but has to ask an org admin to register it.

## Register a service

1. In the web client, open org admin and choose **Services** (`/org/services`).
2. Click **Register Service**. The **Add Service** panel opens.
3. Fill in:
    - **Name**: a short id, such as `data-connector`.
    - **Display name** (optional): the name people see.
    - **Type**: what the service is. The type decides what the token can reach,
      so pick the one that matches:
        - **Agent**: an AI agent. Reads twins and telemetry, joins multiplayer,
          keeps its own memory.
        - **Connector**: brings data in from an outside system, into the
          Connector and Telemetry modules.
        - **MCP Server**: exposes the project to an AI client. The same access
          as an Agent.
        - **Simulator driver**: an outside container that generates telemetry
          from the project's simulator settings. A project's own simulator
          module does not need one.
        - **Asset Service**: 3D file conversion. One per org; its token is
          delivered for you.
        - **Server Module**: a SpacetimeDB module you publish and host here
          ([Server Modules](server-modules.md)).
        - **External reader**: a read-only token for one database over HTTP
          SQL, for a notebook, a BI tool or a data job. It expires after 90 days.
        - **Custom**: anything else. Pick the modules it needs.
    - **Project**: the project the service works in.
    - **Target Modules**: the databases the service needs (for example Core and
      Telemetry). A service can write to the multiplayer and agent-memory
      modules only when you pick **Multiplayer** and **AgentMemory**; an agent
      needs both.
    - **Description** (optional).
4. Click **Register**.
5. The **Connection Details** dialog shows the values your service needs:
   `SERVICE_CONFIG_JSON` and a `.env` block. Copy them into your service's
   configuration. You can see the token again later: open the service and click
   **Show Token**. Simulator and Asset Service tokens have no **Show Token**,
   because the platform hands them to the module that uses them.

If you run the service yourself, you are done: start it with those values. How
tokens expire and how to renew them: [Authentication](../authentication.md#service-tokens-headless-apps-and-agents).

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

What your container has to do once it starts (configuration, heartbeat,
health, logs): [Service Containers](service-containers.md).
