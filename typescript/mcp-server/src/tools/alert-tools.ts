/**
 * Alert-rule tools — the agent-facing surface over the telemetry module's
 * alert-rule engine.
 *
 * Mirrors the web app's alert-rule dialog:
 * one `condition` column per rule, holding any of ThresholdExceeds /
 * ThresholdBelow / NoDataFor / ValueEquals / StuckValue / OutsideRange.
 *
 * Every condition is stored by the ordinary create/update reducer, so a rule is
 * created in one call.
 */

import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, safeJson, readTable } from './types.js';

import { TABLE_TO_STREAM_TYPE, NUMERIC_TELEMETRY_STREAM_TYPES as NUMERIC_STREAM_TYPES } from '@turbotwin/sdk';

const STREAM_TYPES = Object.values(TABLE_TO_STREAM_TYPE) as [string, ...string[]];

const SEVERITIES = ['Info', 'Warning', 'Critical'] as const;

const CONDITION_KINDS = ['threshold_exceeds', 'threshold_below', 'no_data_for', 'value_equals', 'stuck_value', 'outside_range'] as const;
type ConditionKind = (typeof CONDITION_KINDS)[number];

const conditionSchema = z.object({
  kind: z
    .enum(CONDITION_KINDS)
    .describe(
      'threshold_exceeds/threshold_below (numeric streams only, needs "threshold"); ' +
        'no_data_for (any stream, needs "seconds"); value_equals (String/Bool streams only, needs "equals"); ' +
        'stuck_value (any stream, needs "seconds" — no change for this long); ' +
        'outside_range (numeric streams only, needs "min"+"max").',
    ),
  threshold: z.number().optional().describe('Required for threshold_exceeds / threshold_below'),
  seconds: z.number().optional().describe('Required for no_data_for / stuck_value. Integer, >= 1.'),
  equals: z.string().optional().describe('Required for value_equals'),
  min: z.number().optional().describe('Required for outside_range'),
  max: z.number().optional().describe('Required for outside_range'),
});
type ConditionInput = z.infer<typeof conditionSchema>;

/**
 * Resolve a discriminated condition input into the encoded `AlertCondition`,
 * validated against the rule's stream type.
 */
function resolveCondition(input: ConditionInput, streamType: string): { condition: any } | { error: string } {
  const numeric = NUMERIC_STREAM_TYPES.has(streamType);
  const kind: ConditionKind = input.kind;
  switch (kind) {
    case 'threshold_exceeds':
    case 'threshold_below': {
      if (!numeric) return { error: `${kind} requires a numeric stream type (got ${streamType}).` };
      if (input.threshold === undefined || !Number.isFinite(input.threshold)) {
        return { error: `${kind} requires a finite "threshold".` };
      }
      return { condition: { tag: kind === 'threshold_exceeds' ? 'ThresholdExceeds' : 'ThresholdBelow', value: input.threshold } };
    }
    case 'no_data_for': {
      if (input.seconds === undefined || !Number.isInteger(input.seconds) || input.seconds < 1) {
        return { error: 'no_data_for requires an integer "seconds" >= 1.' };
      }
      return { condition: { tag: 'NoDataFor', value: BigInt(input.seconds) } };
    }
    case 'value_equals': {
      if (streamType !== 'String' && streamType !== 'Bool') {
        return { error: `value_equals requires a String or Bool stream type (got ${streamType}).` };
      }
      if (!input.equals || !input.equals.trim()) return { error: 'value_equals requires a non-empty "equals" value.' };
      return { condition: { tag: 'ValueEquals', value: input.equals } };
    }
    case 'stuck_value': {
      if (input.seconds === undefined || !Number.isInteger(input.seconds) || input.seconds < 1) {
        return { error: 'stuck_value requires an integer "seconds" >= 1.' };
      }
      return { condition: { tag: 'StuckValue', value: BigInt(input.seconds) } };
    }
    case 'outside_range': {
      if (!numeric) return { error: `outside_range requires a numeric stream type (got ${streamType}).` };
      if (input.min === undefined || input.max === undefined || !Number.isFinite(input.min) || !Number.isFinite(input.max) || input.min > input.max) {
        return { error: 'outside_range requires finite "min" <= "max".' };
      }
      return { condition: { tag: 'OutsideRange', value: { min: input.min, max: input.max } } };
    }
  }
}

/** Human-readable rendering of an AlertCondition. */
function formatCondition(c: any): string {
  switch (c?.tag) {
    case 'ThresholdExceeds':
      return `value > ${c.value}`;
    case 'ThresholdBelow':
      return `value < ${c.value}`;
    case 'NoDataFor': {
      const secs = Number(c.value ?? 0);
      if (secs >= 3600) return `no data for ${(secs / 3600).toFixed(1)}h`;
      if (secs >= 60) return `no data for ${(secs / 60).toFixed(0)}m`;
      return `no data for ${secs}s`;
    }
    case 'ValueEquals':
      return `value = "${c.value}"`;
    case 'StuckValue': {
      const secs = Number(c.value ?? 0);
      if (secs >= 3600) return `no change for ${(secs / 3600).toFixed(1)}h`;
      if (secs >= 60) return `no change for ${(secs / 60).toFixed(0)}m`;
      return `no change for ${secs}s`;
    }
    case 'OutsideRange': {
      const v = c.value ?? {};
      return `value outside [${v.min ?? '?'}, ${v.max ?? '?'}]`;
    }
    default:
      return c?.tag ?? 'unknown';
  }
}

/** Structural compare of a decoded row condition against a freshly-encoded one.
 *  The SDK decodes unit variants as `{ tag, value: {} }` and integer payloads as
 *  bigint, so both sides are normalized before comparing. */
function conditionEqual(a: any, b: any): boolean {
  if (a?.tag !== b?.tag) return false;
  switch (b?.tag) {
    case 'ThresholdExceeds':
    case 'ThresholdBelow':
    case 'NoDataFor':
    case 'StuckValue':
      return Number(a?.value ?? 0) === Number(b?.value ?? 0);
    case 'ValueEquals':
      return String(a?.value ?? '') === String(b?.value ?? '');
    case 'OutsideRange':
      return Number(a?.value?.min ?? 0) === Number(b?.value?.min ?? 0) && Number(a?.value?.max ?? 0) === Number(b?.value?.max ?? 0);
    default:
      return false;
  }
}

// ── Delivery targets ────────────────────────────────────────────────────────
// `AlertDeliveryTarget` stays a private table. The only read path is the
// `list_alert_targets` reducer, which reports its
// result through an `alert_target_list_event` row using the same
// request_id/requested_by correlation as the web app's `awaitExport` /
// `export_result_event` pattern. There is
// no shared mcp-server helper for that shape yet, so `awaitAlertTargetList`
// below is modeled on it (and on this file's neighbor `awaitAssetEvent` in
// asset-tools.ts, which does the same request/response dance for the asset
// module's `*_event` tables).

function randomU128(): bigint {
  const buf = new BigUint64Array(2);
  globalThis.crypto.getRandomValues(buf);
  return (buf[1] << 64n) | buf[0];
}

const ALERT_TARGET_EVENT_TIMEOUT_MS = 30_000;

/** A row from `list_alert_targets`'s JSON payload. `destination` is REDACTED by the server. */
interface AlertTargetSummary {
  id: string;
  ruleId: string;
  kind: 'Notification' | 'Webhook' | 'Email';
  destination: string;
  enabled: boolean;
}

/**
 * Call `list_alert_targets` and await its `alert_target_list_event` row.
 * Opens a per-call subscription filtered by `request_id AND requested_by`,
 * checks for an already-cached row (may land before the handler attaches on
 * a shared/manager subscription), and tears everything down on settle.
 */
async function awaitAlertTargetList(conn: any, call: (requestId: bigint) => Promise<unknown> | void): Promise<AlertTargetSummary[]> {
  const requestId = randomU128();
  const identityHex: string | undefined = conn.identity?.toHexString?.();
  const table = conn.db?.alert_target_list_event ?? conn.db?.alertTargetListEvent;
  if (!table) {
    throw new Error('This telemetry module does not have the alert_target_list_event schema yet (republish required).');
  }

  return new Promise<AlertTargetSummary[]>((resolve, reject) => {
    let settled = false;
    let timer: ReturnType<typeof setTimeout> | null = null;
    let subscription: any = null;

    const finish = (action: () => void) => {
      if (settled) return;
      settled = true;
      if (timer) clearTimeout(timer);
      try {
        table.removeOnInsert?.(handler);
      } catch {
        /* already torn down */
      }
      try {
        subscription?.unsubscribe?.();
      } catch {
        /* already unsubscribed */
      }
      action();
    };

    const handler = (_ctx: unknown, row: any) => {
      if (row.requestId !== requestId) return;
      finish(() => {
        if (!row.success) {
          reject(new Error(row.error ?? 'list_alert_targets failed'));
          return;
        }
        try {
          resolve(JSON.parse(row.payload) as AlertTargetSummary[]);
        } catch (err) {
          reject(new Error(`alert_target_list_event payload was not valid JSON: ${err instanceof Error ? err.message : String(err)}`));
        }
      });
    };

    timer = setTimeout(() => finish(() => reject(new Error('Timed out waiting for alert_target_list_event'))), ALERT_TARGET_EVENT_TIMEOUT_MS);

    try {
      table.onInsert?.(handler);
      const fire = () => {
        if (settled) return;
        const fired = call(requestId);
        if (fired && typeof (fired as Promise<unknown>).then === 'function') {
          (fired as Promise<unknown>).catch((err) => finish(() => reject(err instanceof Error ? err : new Error(String(err)))));
        }
        // A row may already be cached if it landed between the reducer call and
        // handler registration on a shared (manager) subscription.
        const existing = Array.from(table.iter?.() ?? []) as any[];
        const match = existing.find((r) => r.requestId === requestId);
        if (match) handler(undefined, match);
      };
      if (identityHex && conn.subscriptionBuilder) {
        // The reducer runs once the per-call subscription applied: a row it emits earlier never reaches
        // a client with no standing subscription of the table.
        subscription = conn
          .subscriptionBuilder()
          .onApplied(() => {
            try {
              fire();
            } catch (err) {
              finish(() => reject(err instanceof Error ? err : new Error(String(err))));
            }
          })
          .onError((_c: unknown, err: unknown) =>
            finish(() => reject(new Error(`alert_target_list_event not subscribed: ${err instanceof Error ? err.message : String(err)}`))),
          )
          .subscribe([`SELECT * FROM alert_target_list_event WHERE request_id = ${requestId.toString()} AND requested_by = x'${identityHex}'`]);
      } else {
        fire();
      }
    } catch (err) {
      finish(() => reject(err instanceof Error ? err : new Error(String(err))));
    }
  });
}

export function createAlertTools(ctx: ToolContext): McpToolDef[] {
  const tools: McpToolDef[] = [];

  const getTelemetry = () => {
    const tel = ctx.connections.telemetry;
    if (!tel) throw new Error('Telemetry module not connected');
    return tel;
  };

  /** Resolve an alert_rule row by id. */
  const findRule = async (ruleId: string): Promise<any> => {
    if (!/^\d+$/.test(ruleId)) return undefined;
    const rules = await readTable(getTelemetry(), 'alert_rule', `id = ${ruleId}`);
    return rules ? Array.from(rules.iter())[0] : undefined;
  };

  const ruleSummary = (r: any) => ({
    id: r.id?.toString(),
    name: r.name,
    description: r.description,
    streamName: r.streamName,
    streamType: r.streamType?.tag,
    twinId: r.twinId ?? null,
    condition: formatCondition(r.condition),
    severity: r.severity?.tag,
    enabled: r.enabled,
    lastState: r.lastState?.tag,
    lastFiredAt: r.lastFiredAt,
    lastEvaluatedAt: r.lastEvaluatedAt,
  });

  tools.push({
    name: 'list_alert_rules',
    description:
      'List alert rules for a project: name, watched stream, the effective condition rendered human-readably ' +
      'severity, enabled state, and last-fired state.',
    inputSchema: z.object({
      projectId: z.number().int().describe('Project id to list rules for'),
    }),
    handler: async (args) => {
      const { projectId } = args as { projectId: number };
      try {
        const table = await readTable(getTelemetry(), 'alert_rule', `project_id = ${projectId}`);
        if (!table?.iter) {
          return textResult('This telemetry module does not have the alert_rule schema yet (republish required).');
        }
        const rules = (Array.from(table.iter()) as any[]).filter((r) => r.projectId === projectId);
        return textResult(
          safeJson({
            projectId,
            totalCount: rules.length,
            rules: rules.map(ruleSummary),
          }),
        );
      } catch (err) {
        return textResult(`Error listing alert rules: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'create_alert_rule',
    description:
      'Create an alert rule watching a telemetry stream. Every condition kind ' +
      '(threshold_exceeds / threshold_below / no_data_for / value_equals / stuck_value / outside_range) is stored ' +
      'directly on the rule. threshold_* and outside_range require a numeric stream; value_equals a String or Bool one.',
    inputSchema: z.object({
      projectId: z.number().int().describe('Project id to scope the rule to'),
      streamName: z.string().describe('Telemetry stream this rule watches'),
      streamType: z
        .enum(STREAM_TYPES)
        .optional()
        .describe('Must match the actual stream type — default Double. Numeric-only conditions are validated against it.'),
      condition: conditionSchema,
      severity: z.enum(SEVERITIES).optional().describe('Default Warning'),
      name: z.string().describe('Rule name'),
      description: z.string().optional(),
      twinId: z.string().optional().describe('Display label only — not used at evaluation time'),
      enabled: z.boolean().optional().describe('Default true'),
    }),
    handler: async (args) => {
      const a = args as {
        projectId: number;
        streamName: string;
        streamType?: string;
        condition: ConditionInput;
        severity?: string;
        name: string;
        description?: string;
        twinId?: string;
        enabled?: boolean;
      };
      try {
        const streamType = a.streamType ?? 'Double';
        const resolved = resolveCondition(a.condition, streamType);
        if ('error' in resolved) return textResult(`Invalid condition: ${resolved.error}`);

        const reducers = getTelemetry().reducers as any;
        await reducers.createAlertRule({
          projectId: a.projectId,
          twinId: a.twinId ?? null,
          streamName: a.streamName,
          streamType: { tag: streamType },
          condition: resolved.condition,
          severity: { tag: a.severity ?? 'Warning' },
          name: a.name,
          description: a.description ?? '',
          enabled: a.enabled ?? true,
        });
        return textResult(`Alert rule "${a.name}" created on "${a.streamName}": ${formatCondition(resolved.condition)}.`);
      } catch (err) {
        return textResult(`Failed to create alert rule: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'set_alert_condition',
    description:
      "Change an existing alert rule's condition (any kind — the rule holds exactly one). " +
      'Skipped automatically when the condition is unchanged, since an edit resets server-side ' +
      'tracking (e.g. stuck-value change detection) on every call.',
    inputSchema: z.object({
      ruleId: z.string().describe('Rule id from list_alert_rules'),
      condition: conditionSchema,
    }),
    handler: async (args) => {
      const { ruleId, condition } = args as { ruleId: string; condition: ConditionInput };
      try {
        const rule = await findRule(ruleId);
        if (!rule) return textResult(`Alert rule ${ruleId} not found.`);
        const streamType = rule.streamType?.tag ?? 'Double';
        const resolved = resolveCondition(condition, streamType);
        if ('error' in resolved) return textResult(`Invalid condition: ${resolved.error}`);

        if (conditionEqual(rule.condition, resolved.condition)) {
          return textResult(`Alert rule "${rule.name}" condition is already ${formatCondition(resolved.condition)} — no change made.`);
        }

        const reducers = getTelemetry().reducers as any;
        await reducers.updateAlertRule({
          ruleId: BigInt(ruleId),
          twinId: rule.twinId,
          streamName: rule.streamName,
          streamType: rule.streamType,
          condition: resolved.condition,
          severity: rule.severity,
          name: rule.name,
          description: rule.description,
          enabled: rule.enabled,
        });
        return textResult(`Alert rule "${rule.name}" condition set to: ${formatCondition(resolved.condition)}.`);
      } catch (err) {
        return textResult(`Failed to set alert condition: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'set_alert_rule_enabled',
    description: 'Enable or disable an alert rule. The evaluator skips disabled rules entirely.',
    inputSchema: z.object({
      ruleId: z.string().describe('Rule id from list_alert_rules'),
      enabled: z.boolean(),
    }),
    handler: async (args) => {
      const { ruleId, enabled } = args as { ruleId: string; enabled: boolean };
      try {
        const rule = await findRule(ruleId);
        if (!rule) return textResult(`Alert rule ${ruleId} not found.`);
        // toggle_alert_rule flips ONLY the enabled flag (clearing the Firing
        // latch on disable). Don't use update_alert_rule here — it resets the
        // rule's StuckValue change-tracking on every call.
        await (getTelemetry().reducers as any).toggleAlertRule({ ruleId: BigInt(ruleId), enabled });
        return textResult(`Alert rule "${rule.name}" ${enabled ? 'enabled' : 'disabled'}.`);
      } catch (err) {
        return textResult(`Failed to set alert rule enabled state: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'delete_alert_rule',
    description: 'Delete an alert rule by id. Its fired history in alert_event is unaffected.',
    inputSchema: z.object({
      ruleId: z.string().describe('Rule id from list_alert_rules'),
    }),
    handler: async (args) => {
      const { ruleId } = args as { ruleId: string };
      try {
        const rule = await findRule(ruleId);
        if (!rule) return textResult(`Alert rule ${ruleId} not found.`);
        await (getTelemetry().reducers as any).deleteAlertRule({ ruleId: BigInt(ruleId) });
        return textResult(`Alert rule "${rule.name}" deleted.`);
      } catch (err) {
        return textResult(`Failed to delete alert rule: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'list_alert_events',
    description: 'List fired alert events for a project, newest first by firedAt. Optionally filter to one rule or to unresolved events only.',
    inputSchema: z.object({
      projectId: z.number().int().describe('Project id to list events for'),
      ruleId: z.string().optional().describe('Restrict to events fired by this rule'),
      unresolvedOnly: z.boolean().optional().describe('Only events with no resolvedAt yet (default false)'),
      limit: z.number().int().optional().describe('Maximum events to return (default 20)'),
    }),
    handler: async (args) => {
      const { projectId, ruleId, unresolvedOnly, limit } = args as {
        projectId: number;
        ruleId?: string;
        unresolvedOnly?: boolean;
        limit?: number;
      };
      try {
        const byRule = ruleId !== undefined && /^\d+$/.test(ruleId) ? ` AND rule_id = ${ruleId}` : '';
        const table = await readTable(getTelemetry(), 'alert_event', `project_id = ${projectId}${byRule}`);
        if (!table?.iter) {
          return textResult('This telemetry module does not have the alert_event schema yet (republish required).');
        }
        let events = (Array.from(table.iter()) as any[]).filter((e) => e.projectId === projectId);
        if (ruleId !== undefined) {
          const ruleIdBig = BigInt(ruleId);
          events = events.filter((e) => e.ruleId === ruleIdBig);
        }
        if (unresolvedOnly) {
          events = events.filter((e) => e.resolvedAt === null || e.resolvedAt === undefined);
        }
        events.sort((a, b) => {
          const at: bigint = a.firedAt?.__timestamp_micros_since_unix_epoch__ ?? 0n;
          const bt: bigint = b.firedAt?.__timestamp_micros_since_unix_epoch__ ?? 0n;
          return bt > at ? 1 : bt < at ? -1 : 0;
        });
        const limited = events.slice(0, limit ?? 20);
        return textResult(
          safeJson({
            projectId,
            totalCount: events.length,
            returned: limited.length,
            events: limited.map((e) => ({
              id: e.id?.toString(),
              ruleId: e.ruleId?.toString(),
              firedAt: e.firedAt,
              value: e.value,
              resolvedAt: e.resolvedAt,
              acknowledgedAt: e.acknowledgedAt,
            })),
          }),
        );
      } catch (err) {
        return textResult(`Error listing alert events: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'acknowledge_alert_event',
    description: 'Acknowledge a fired alert event by id (from list_alert_events).',
    inputSchema: z.object({
      eventId: z.string().describe('Event id from list_alert_events'),
    }),
    handler: async (args) => {
      const { eventId } = args as { eventId: string };
      try {
        await (getTelemetry().reducers as any).acknowledgeAlertEvent({ eventId: BigInt(eventId) });
        return textResult(`Alert event ${eventId} acknowledged.`);
      } catch (err) {
        return textResult(`Failed to acknowledge alert event: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'list_alert_targets',
    description:
      "List delivery targets for alert rules in this project's telemetry module: kind, redacted destination, and " +
      'enabled state. Destinations are REDACTED BY DESIGN — AlertDeliveryTarget is a private table, and the server ' +
      'never returns a full URL/address after creation, only a masked form (e.g. "https://hooks.slack.com/…9Z8y").',
    inputSchema: z.object({
      ruleId: z.string().optional().describe('Restrict to targets on this rule (id from list_alert_rules). Omit to list every target in the module.'),
    }),
    handler: async (args) => {
      const { ruleId } = args as { ruleId?: string };
      try {
        const tel = getTelemetry();
        const reducers = tel.reducers as any;
        const targets = await awaitAlertTargetList(tel, (requestId) =>
          reducers.listAlertTargets({ requestId, ruleId: ruleId !== undefined ? BigInt(ruleId) : null }),
        );
        return textResult(safeJson({ totalCount: targets.length, targets }));
      } catch (err) {
        return textResult(`Error listing alert targets: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'add_alert_target',
    description:
      "Attach a webhook delivery target to an alert rule — every firing POSTs the rule's event as JSON to this URL. " +
      'Webhook is the only kind this tool accepts today; Email comes ' +
      'once there is a transport that can actually send it. The destination is stored once at creation and ' +
      'will never be readable back in full afterward — list_alert_targets only ever returns a redacted form.',
    inputSchema: z.object({
      ruleId: z.string().describe('Rule id from list_alert_rules'),
      destination: z.string().describe('Webhook URL — must start with http:// or https://'),
      enabled: z.boolean().optional().describe('Default true'),
    }),
    handler: async (args) => {
      const { ruleId, destination, enabled } = args as { ruleId: string; destination: string; enabled?: boolean };
      try {
        if (!/^https?:\/\//i.test(destination)) {
          return textResult('Invalid destination: must start with http:// or https://.');
        }
        const rule = await findRule(ruleId);
        if (!rule) return textResult(`Alert rule ${ruleId} not found.`);
        await (getTelemetry().reducers as any).addAlertTarget({
          ruleId: BigInt(ruleId),
          kind: { tag: 'Webhook' },
          destination,
          enabled: enabled ?? true,
        });
        return textResult(`Webhook target added to alert rule "${rule.name}".`);
      } catch (err) {
        return textResult(`Failed to add alert target: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'remove_alert_target',
    description: 'Remove a delivery target by id (from list_alert_targets). Its pending outbox deliveries, if any, are cascade-cleaned.',
    inputSchema: z.object({
      targetId: z.string().describe('Target id from list_alert_targets'),
    }),
    handler: async (args) => {
      const { targetId } = args as { targetId: string };
      try {
        await (getTelemetry().reducers as any).removeAlertTarget({ targetId: BigInt(targetId) });
        return textResult(`Alert target ${targetId} removed.`);
      } catch (err) {
        return textResult(`Failed to remove alert target: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  return tools;
}
