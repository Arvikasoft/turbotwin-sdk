/**
 * Computed channel tools — declarative KPI definitions over telemetry
 * streams (KPI engine v1).
 *
 * A computed channel aggregates one input stream into a continuously
 * updated output stream (input + aggregate + tumbling window -> output).
 * Outputs are ordinary Double streams: chartable, alertable, exportable,
 * and visible to the existing telemetry tools with no extra plumbing.
 */

import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { sqlLit } from '@turbotwin/sdk';
import { textResult, safeJson, readTable } from './types.js';

// `AggregateSpec` holds every aggregate in one column,
// so StdDev / DutyCycle are ordinary aggregates set by create/update like any
// other. (`Derive` is declared by the module but rejected at every CRUD boundary
// until the module supports it, so it is not offered here.)
const AGGREGATES = ['Sum', 'Avg', 'Min', 'Max', 'Count', 'Rate', 'Delta', 'StdDev', 'DutyCycle'] as const;
const RATE_UNITS = ['PerSecond', 'PerMinute', 'PerHour'] as const;
const DUTY_PREDICATES = ['GreaterThan', 'LessThan'] as const;
// Note: the TS SDK renders the module's `Shift8h` variant as `Shift8H`.
const WINDOWS = ['Min1', 'Min5', 'Min15', 'Hour1', 'Shift8H', 'Day1'] as const;

// A1: post-aggregate sequence op over the finalized-window series. Still its own
// `sequence_op` column, applied by `set_channel_sequence_op`.
const SEQUENCE_OPS = ['None', 'Ewma', 'Cusum', 'RateOfChangePerWindow'] as const;

/** Human-readable rendering of the stored aggregate enum for summaries. */
function formatAggregate(a: any): string | undefined {
  if (!a?.tag) return undefined;
  if (a.tag === 'Rate') return `Rate(${a.value?.tag})`;
  if (a.tag === 'DutyCycle') {
    const pred = a.value?.tag === 'LessThan' ? '<' : '>';
    return `DutyCycle(${pred}${a.value?.value ?? 0})`;
  }
  if (a.tag === 'Derive') return `Derive(${a.value?.func?.tag ?? '?'})`;
  return a.tag;
}

/** Encode the aggregate arguments into the reducer's tagged union, or an error. */
function encodeAggregate(aggregate: string, rateUnit?: string, dutyPredicate?: string, dutyThreshold?: number): { aggregate: any } | { error: string } {
  if (aggregate === 'Rate') {
    if (!rateUnit) return { error: 'aggregate=Rate requires rateUnit (PerSecond | PerMinute | PerHour).' };
    return { aggregate: { tag: 'Rate', value: { tag: rateUnit } } };
  }
  if (aggregate === 'DutyCycle') {
    if (!dutyPredicate || dutyThreshold === undefined) {
      return { error: 'aggregate=DutyCycle requires dutyPredicate (GreaterThan | LessThan) and dutyThreshold.' };
    }
    return { aggregate: { tag: 'DutyCycle', value: { tag: dutyPredicate, value: dutyThreshold } } };
  }
  return { aggregate: { tag: aggregate } };
}

/** Human-readable rendering of the stored sequence-op enum for summaries. */
function formatSequenceOp(op: any): string | undefined {
  if (!op) return undefined;
  if (op.tag === 'Ewma') return `Ewma(α=${op.value})`;
  if (op.tag === 'Cusum') return `Cusum(k=${op.value?.k ?? 0},h=${op.value?.h ?? 0})`;
  if (op.tag === 'RateOfChangePerWindow') return 'RateOfChangePerWindow';
  return op.tag;
}

export function createChannelTools(ctx: ToolContext): McpToolDef[] {
  const tools: McpToolDef[] = [];

  const getTelemetry = () => {
    const tel = ctx.connections.telemetry;
    if (!tel) throw new Error('Telemetry module not connected');
    return tel;
  };

  /** Resolve a computed_channel row by id (preferred) or output stream name, read one-off. */
  const findChannel = async (channelId?: string, outputStreamName?: string): Promise<any> => {
    if (channelId ? !/^\d+$/.test(channelId) : outputStreamName === undefined) return undefined;
    const channels = await readTable(getTelemetry(), 'computed_channel', channelId ? `id = ${channelId}` : `output_stream_name = ${sqlLit(outputStreamName!)}`);
    return channels ? Array.from(channels.iter())[0] : undefined;
  };

  const channelSummary = (c: any) => ({
    id: c.id?.toString(),
    name: c.name,
    description: c.description,
    inputStreamName: c.inputStreamName,
    inputStreamType: c.inputStreamType?.tag,
    aggregate: formatAggregate(c.aggregate),
    window: c.window?.tag,
    anchorOffsetMinutes: c.anchorOffsetMinutes,
    outputStreamName: c.outputStreamName,
    enabled: c.enabled,
    droppedLateSamples: c.droppedLateSamples?.toString(),
    // Omitted from the summary when unset.
    sequenceOp: formatSequenceOp(c.sequenceOp),
  });

  tools.push({
    name: 'create_computed_channel',
    description:
      'Create a computed telemetry channel (KPI): aggregate an input stream over a tumbling window into a new output stream. ' +
      'The output is an ordinary Double stream emitted once per window — chartable, alertable, and time-travelable. ' +
      'Non-numeric input streams support only Count and Rate. Late/backfilled telemetry is folded in and the affected window re-emits a corrected value. ' +
      'For a sequence op (EWMA / CUSUM / rate-of-change) on top of the aggregate, create the channel first, then call set_computed_channel_function.',
    inputSchema: z.object({
      name: z.string().describe('Human-readable channel name, e.g. "Crusher throughput per hour"'),
      inputStreamName: z.string().describe('Existing telemetry stream to aggregate'),
      aggregate: z.enum(AGGREGATES).describe('Aggregate function. Count/Rate work on any stream type; the rest require numeric streams.'),
      dutyPredicate: z.enum(DUTY_PREDICATES).optional().describe('Required when aggregate=DutyCycle: match values Greater/Less than the threshold'),
      dutyThreshold: z.number().optional().describe('Required when aggregate=DutyCycle: the comparison threshold'),
      window: z.enum(WINDOWS).describe('Tumbling window size (Shift8H = 8-hour shift)'),
      outputStreamName: z.string().describe('Name for the new output stream (must not collide with an existing stream)'),
      description: z.string().optional().describe('Optional description'),
      rateUnit: z.enum(RATE_UNITS).optional().describe('Required when aggregate=Rate: the time base for the rate'),
      anchorOffsetMinutes: z
        .number()
        .int()
        .min(-1440)
        .max(1440)
        .optional()
        .describe('Shift alignment: offsets window boundaries from UTC midnight, e.g. 360 starts 8h/24h windows at 06:00 UTC. Default 0.'),
      enabled: z.boolean().optional().describe('Start enabled (default true)'),
      projectId: z
        .number()
        .int()
        .optional()
        .describe('Project id used to scope the webclient channel list (default 1; the telemetry database is per-project regardless)'),
    }),
    handler: async (args) => {
      const a = args as {
        name: string;
        inputStreamName: string;
        aggregate: string;
        window: string;
        outputStreamName: string;
        description?: string;
        rateUnit?: string;
        dutyPredicate?: string;
        dutyThreshold?: number;
        anchorOffsetMinutes?: number;
        enabled?: boolean;
        projectId?: number;
      };
      try {
        const encoded = encodeAggregate(a.aggregate, a.rateUnit, a.dutyPredicate, a.dutyThreshold);
        if ('error' in encoded) return textResult(encoded.error);
        const projectId = a.projectId ?? 1;
        await (getTelemetry().reducers as any).createComputedChannel({
          projectId,
          name: a.name,
          description: a.description ?? '',
          inputStreamName: a.inputStreamName,
          aggregate: encoded.aggregate,
          window: { tag: a.window },
          anchorOffsetMinutes: a.anchorOffsetMinutes ?? 0,
          outputStreamName: a.outputStreamName,
          enabled: a.enabled ?? true,
        });
        return textResult(
          `Computed channel "${a.name}" created: ${formatAggregate(encoded.aggregate)} of "${a.inputStreamName}" per ${a.window} -> "${a.outputStreamName}". ` +
            `The output stream exists now; the first value emits when the current window closes.`,
        );
      } catch (err) {
        return textResult(`Failed to create computed channel: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'list_computed_channels',
    description: 'List computed telemetry channels (KPI definitions): input stream, aggregate, window, output stream, enabled state, and late-sample drops.',
    inputSchema: z.object({
      limit: z.number().optional().describe('Maximum number of channels to return (default 50)'),
    }),
    handler: async (args) => {
      const { limit } = args as { limit?: number };
      try {
        const table = await readTable(getTelemetry(), 'computed_channel', null);
        if (!table?.iter) {
          return textResult('This telemetry module does not have the computed-channel schema yet (republish required).');
        }
        const channels = Array.from(table.iter()) as any[];
        const limited = channels.slice(0, limit ?? 50);
        return textResult(
          safeJson({
            totalCount: channels.length,
            returned: limited.length,
            channels: limited.map(channelSummary),
          }),
        );
      } catch (err) {
        return textResult(`Error listing computed channels: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'delete_computed_channel',
    description:
      'Delete a computed channel by id or output stream name. The output stream and its history remain queryable. ' +
      'Warns about alert rules watching the output stream — they would evaluate a frozen value forever; disable or retarget them.',
    inputSchema: z.object({
      channelId: z.string().optional().describe('Channel id (from list_computed_channels)'),
      outputStreamName: z.string().optional().describe("Alternative lookup: the channel's output stream name"),
    }),
    handler: async (args) => {
      const { channelId, outputStreamName } = args as { channelId?: string; outputStreamName?: string };
      try {
        const channel = await findChannel(channelId, outputStreamName);
        if (!channel) {
          return textResult('Channel not found. Pass channelId from list_computed_channels or its outputStreamName.');
        }
        const watching = await readTable(getTelemetry(), 'alert_rule', `stream_name = ${sqlLit(channel.outputStreamName)}`);
        const dependentRules = Array.from(watching?.iter() ?? []);

        await (getTelemetry().reducers as any).deleteComputedChannel({ channelId: channel.id });

        let message = `Computed channel "${channel.name}" deleted. Output stream "${channel.outputStreamName}" and its history remain queryable.`;
        if (dependentRules.length > 0) {
          message +=
            ` WARNING: ${dependentRules.length} alert rule(s) still watch that output stream and will evaluate a frozen value: ` +
            dependentRules.map((r: any) => `"${r.name}"`).join(', ') +
            '. Disable or retarget them.';
        }
        return textResult(message);
      } catch (err) {
        return textResult(`Failed to delete computed channel: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'set_computed_channel_function',
    description:
      "Change an existing computed channel's aggregate and/or its sequence op (EWMA / CUSUM / rate-of-change, " +
      'which runs on each finalized window value). Pass aggregate and/or sequenceOp; sequenceOp="None" clears it. ' +
      'Everything but Count and Rate requires a numeric input stream. ' +
      "Changing either resets the channel's accumulation and sequence state (emitted history is unaffected).",
    inputSchema: z.object({
      channelId: z.string().optional().describe('Channel id (from list_computed_channels)'),
      outputStreamName: z.string().optional().describe("Alternative lookup: the channel's output stream name"),
      aggregate: z.enum(AGGREGATES).optional().describe('New aggregate function for the channel'),
      rateUnit: z.enum(RATE_UNITS).optional().describe('Required when aggregate=Rate: the time base for the rate'),
      dutyPredicate: z.enum(DUTY_PREDICATES).optional().describe('Required when aggregate=DutyCycle: match values Greater/Less than the threshold'),
      dutyThreshold: z.number().optional().describe('Required when aggregate=DutyCycle: the comparison threshold'),
      sequenceOp: z.enum(SEQUENCE_OPS).optional().describe('Post-aggregate sequence op. None clears it.'),
      ewmaAlpha: z.number().optional().describe('Required when sequenceOp=Ewma: smoothing factor in (0, 1]'),
      cusumK: z.number().optional().describe('Required when sequenceOp=Cusum: slack allowance (≥ 0)'),
      cusumH: z.number().optional().describe('Required when sequenceOp=Cusum: alarm threshold (> 0)'),
    }),
    handler: async (args) => {
      const a = args as {
        channelId?: string;
        outputStreamName?: string;
        aggregate?: string;
        rateUnit?: string;
        dutyPredicate?: string;
        dutyThreshold?: number;
        sequenceOp?: string;
        ewmaAlpha?: number;
        cusumK?: number;
        cusumH?: number;
      };
      try {
        if (a.aggregate === undefined && a.sequenceOp === undefined) {
          return textResult('Pass aggregate and/or sequenceOp to change. Nothing to do.');
        }
        const reducers = getTelemetry().reducers as any;
        const channel = await findChannel(a.channelId, a.outputStreamName);
        if (!channel) {
          return textResult('Channel not found. Pass channelId from list_computed_channels or its outputStreamName.');
        }

        const applied: string[] = [];

        if (a.aggregate !== undefined) {
          const encoded = encodeAggregate(a.aggregate, a.rateUnit, a.dutyPredicate, a.dutyThreshold);
          if ('error' in encoded) return textResult(encoded.error);
          // The aggregate is an ordinary column: `update_computed_channel`
          // rewrites the whole definition, so carry the fields we are not changing.
          await reducers.updateComputedChannel({
            channelId: channel.id,
            name: channel.name,
            description: channel.description ?? '',
            aggregate: encoded.aggregate,
            window: channel.window,
            anchorOffsetMinutes: channel.anchorOffsetMinutes ?? 0,
          });
          applied.push(`aggregate=${formatAggregate(encoded.aggregate)}`);
        }

        if (a.sequenceOp !== undefined) {
          let sequenceOp: any;
          if (a.sequenceOp === 'Ewma') {
            if (a.ewmaAlpha === undefined || !(a.ewmaAlpha > 0 && a.ewmaAlpha <= 1)) {
              return textResult('sequenceOp=Ewma requires ewmaAlpha in (0, 1].');
            }
            sequenceOp = { tag: 'Ewma', value: a.ewmaAlpha };
          } else if (a.sequenceOp === 'Cusum') {
            if (a.cusumK === undefined || a.cusumK < 0 || a.cusumH === undefined || !(a.cusumH > 0)) {
              return textResult('sequenceOp=Cusum requires cusumK (≥ 0) and cusumH (> 0).');
            }
            sequenceOp = { tag: 'Cusum', value: { k: a.cusumK, h: a.cusumH } };
          } else if (a.sequenceOp === 'RateOfChangePerWindow') {
            sequenceOp = { tag: 'RateOfChangePerWindow' };
          } else {
            sequenceOp = undefined; // None → clear (SDK option encoder maps nullish → None)
          }
          await reducers.setChannelSequenceOp({ channelId: channel.id, sequenceOp });
          applied.push(`sequenceOp=${formatSequenceOp(sequenceOp) ?? 'None'}`);
        }

        return textResult(
          `Updated channel "${channel.name}" (output "${channel.outputStreamName}"): ${applied.join(', ')}. ` +
            `Accumulation/sequence state reset; the corrected value emits when the current window closes.`,
        );
      } catch (err) {
        return textResult(`Failed to set channel function: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  return tools;
}
