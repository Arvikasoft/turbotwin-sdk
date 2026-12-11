/**
 * `decimalIdArg`: a u64/u128 id goes in as a decimal string, never as a JSON number,
 * which JSON.parse has already rounded above 2^53 before any schema runs.
 * undo_edit's editId (the u64 edit_journal.edit_id) is the SDK's own consumer.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { z } from 'zod';
import { decimalIdArg } from './tool-handlers/id-arg';
import { TWIN_TOOL_SCHEMAS, AGENT_UNDO_TOOL_SCHEMAS } from './tool-handlers/twin';

test('decimalIdArg refuses a JSON number with the precision message', () => {
  const res = decimalIdArg.safeParse(JSON.parse('18446744073709551615'));
  assert.equal(res.success, false);
  assert.match(res.error!.issues[0].message, /2\^53/);
  assert.equal(z.toJSONSchema(decimalIdArg, { io: 'input' }).type, 'string');
});

test('undo_edit takes editId as a decimal string only (MCP and agent schema alike)', () => {
  for (const schema of [TWIN_TOOL_SCHEMAS.undo_edit, AGENT_UNDO_TOOL_SCHEMAS.undo_edit]) {
    const props = z.toJSONSchema(schema, { io: 'input' }).properties as Record<string, { type?: unknown }>;
    assert.equal(props.editId.type, 'string');
    const num = schema.safeParse({ editId: JSON.parse('18446744073709551615') });
    assert.equal(num.success, false);
    assert.match(num.error!.issues[0].message, /2\^53/);
    assert.equal(schema.safeParse({ editId: '12abc' }).success, false);
    assert.deepEqual(schema.parse({ editId: ' 42 ' }), { editId: '42' });
  }
});
