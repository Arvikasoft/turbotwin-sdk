/**
 * The write-target guard: a chat agent writes only to a twin the person named or
 * selected. Prompt lines are soft: "set the purpose on the hole", in a project of
 * 521 holes, wrote to a hole the model picked by itself.
 *
 * A write's target counts as named or selected when it is
 *  - focused or selected in the asker's viewer;
 *  - in what the person wrote in the last turns, by id or display name, or in the
 *    agent's last reply (the "which one?" they then answered);
 *  - the only hit of a search_twins for words the person used to name it ("the
 *    chiller"), not the words of the value being written;
 *  - created in those turns.
 * Anything else comes back to the model as a refusal it must turn into a question.
 * Confirming a name in a reply is the way through, so the guard costs one round
 * trip at most.
 *
 * The guard covers twins only, and only update_twin_property and call_reducer, the
 * tools that change a twin's data, where a project holds many lookalike targets. An
 * alert rule or a stream has no such check. To guard another kind, add its id params
 * to TARGET_PARAM.
 */
import type { BaseMessage } from '@langchain/core/messages';

/** A tool call, as an AIMessage carries it. */
interface WriteCall {
  name: string;
  args: Record<string, unknown>;
}

/** Turns of the thread, counting the one in progress, in which a name still counts. */
const NAMED_TURNS = 3;

/** Reducer params naming an existing twin: twin_id, sourceTwinId, new_target_twin_id. */
const TARGET_PARAM = /^((source|target|new_?target)_?)?twin_?id$/i;
const TARGET_LIST_PARAM = /^twin_?ids$/i;
/** A create names a new twin, not a target. AddTwinGeometryBinding is not one: it changes an existing twin. */
const ADD_TWIN = /^(\w+:)?add_?twins?(_?complete|_?with_?metadata|_?from_?json)?$/i;

const textOf = (m: BaseMessage): string => (typeof m.content === 'string' ? m.content : JSON.stringify(m.content ?? ''));
const typeOf = (m: BaseMessage): string => m.getType();
const reducerParams = (call: WriteCall): Record<string, unknown> => {
  const params = call.args.params;
  if (typeof params !== 'string') return (params ?? {}) as Record<string, unknown>;
  try {
    return (JSON.parse(params) ?? {}) as Record<string, unknown>;
  } catch {
    return {};
  }
};

/** The existing twins this call would change; empty when it is not a twin write. */
export function writeTargets(call: WriteCall): string[] {
  if (call.name === 'update_twin_property') return [String(call.args.twinId)];
  if (call.name !== 'call_reducer' || ADD_TWIN.test(String(call.args.reducerName ?? ''))) return [];
  return Object.entries(reducerParams(call)).flatMap(([key, value]) =>
    TARGET_PARAM.test(key) && typeof value === 'string'
      ? [value]
      : TARGET_LIST_PARAM.test(key) && Array.isArray(value)
        ? value.map(String)
        : [],
  );
}

/** `term` as a whole word of `text`: any case, and "dh 2001" for "DH-2001", but not the "dh-1" of "dh-1-a". */
function mentions(text: string, term: string): boolean {
  const flexible = term
    .trim()
    .replace(/[.*+?^${}()|[\]\\]/g, '\\$&')
    .replace(/[\s_-]+/g, '[\\s_-]*');
  return flexible !== '' && new RegExp(`(?<![a-z0-9]|[a-z0-9][-_])${flexible}(?![a-z0-9]|[-_][a-z0-9])`, 'i').test(text);
}

/** The twin's display name, from a search_twins, list_twins or get_twin_info result. */
function displayNameIn(toolText: string, twinId: string): string | null {
  const id = JSON.stringify(twinId).replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
  const row = toolText.match(new RegExp(`\\{[^{}]*"twinId":\\s*${id}[^{}]*`))?.[0];
  return row?.match(/"(?:twinD|d)isplayName":\s*"([^"]+)"/)?.[1] ?? null;
}

/** What a call writes, without its targets: a word of this is the value, not a name ("set the purpose to infill"). */
function writtenText(call: WriteCall): string {
  const args = call.name === 'call_reducer' ? reducerParams(call) : call.args;
  const written = Object.entries(args).filter(([key]) => !TARGET_PARAM.test(key) && !TARGET_LIST_PARAM.test(key));
  return JSON.stringify(written.map(([, value]) => value));
}

/** Whether a search_twins of the person's own words, other than what `write` writes, found this twin and no other. */
function soleSearchHit(window: BaseMessage[], said: string, write: WriteCall, twinId: string): boolean {
  const calls = window.flatMap((m) => (m as { tool_calls?: Array<WriteCall & { id?: string }> }).tool_calls ?? []);
  return calls.some((call) => {
    const query = String(call.args.query ?? '');
    if (call.name !== 'search_twins' || !mentions(said, query) || mentions(writtenText(write), query)) return false;
    const result = window.find((m) => (m as { tool_call_id?: string }).tool_call_id === call.id);
    try {
      const { twins, matched } = JSON.parse(result ? textOf(result) : '') as {
        twins?: Array<{ twinId?: string }>;
        matched?: number;
      };
      return matched === 1 && twins?.[0]?.twinId === twinId;
    } catch {
      return false; // a miss answers in text
    }
  });
}

/**
 * The refusal for a write whose target the person has not named or selected, or
 * null to let it run. `messages` is the thread with this call's AIMessage last.
 */
export function writeTargetRefusal(call: WriteCall, messages: BaseMessage[], selected: string[]): string | null {
  const humans = messages.flatMap((m, i) => (typeOf(m) === 'human' ? [i] : []));
  const turnStart = humans[humans.length - 1] ?? 0;
  const window = messages.slice(humans[humans.length - NAMED_TURNS] ?? 0);
  // The agent's last reply before this turn, not this turn's narration: "I'll pick
  // DH-2001" is the pick, not a name from the person.
  const lastReply = messages
    .slice(0, turnStart)
    .filter((m) => typeOf(m) === 'ai' && textOf(m) !== '')
    .pop();
  const said = [...window.filter((m) => typeOf(m) === 'human'), ...(lastReply ? [lastReply] : [])].map(textOf).join('\n');
  const toolText = window
    .filter((m) => typeOf(m) === 'tool')
    .map(textOf)
    .join('\n');
  const created = (twinId: string) =>
    window
      .flatMap((m) => (m as { tool_calls?: WriteCall[] }).tool_calls ?? [])
      .some(
        (c) =>
          c.name === 'call_reducer' &&
          ADD_TWIN.test(String(c.args.reducerName ?? '')) &&
          JSON.stringify(reducerParams(c)).includes(JSON.stringify(twinId)),
      );

  const unnamed = writeTargets(call).filter((twinId) => {
    if (selected.includes(twinId) || mentions(said, twinId) || created(twinId)) return false;
    const name = displayNameIn(toolText, twinId);
    return !(name && mentions(said, name)) && !soleSearchHit(window, said, call, twinId);
  });
  if (unnamed.length === 0) return null;
  return (
    `Not written: the user has not named or selected ${unnamed.map((t) => `"${t}"`).join(', ')}, so nothing was changed. ` +
    'Do not pick a twin for them. Say how many twins could match, name a few by display name and ask which one; write after they answer.'
  );
}
