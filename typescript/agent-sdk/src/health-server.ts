/**
 * Health Server — re-exported from `@turbotwin/sdk/service`.
 *
 * The implementation is shared with non-agent containers (simulators, connectors)
 * so it can't drift. Only the agent-shaped `HealthStatus` payload lives here;
 * AgentRunner exposes only status and timestamp over HTTP; detailed health
 * travels in the service heartbeat.
 */

import type { AgentStatus } from './base-agent.js';

export { HealthServer, type HealthRoutes } from '@turbotwin/sdk/service';

/**
 * Detailed health status sent in the service heartbeat.
 */
export interface HealthStatus {
  status: string;
  timestamp: string;
  service: {
    name: string;
    presenceId: string | null;
    projectId: string | undefined;
    online: boolean;
  };
  connections: Record<string, string>;
  agents: AgentStatus[];
}
