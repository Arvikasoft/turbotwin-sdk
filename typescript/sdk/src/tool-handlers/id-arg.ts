/**
 * The one tool-argument schema for a u64/u128 id (undo_edit's editId; the asset, rendition,
 * version and request ids of the MCP asset tools). Ids are decimal strings on the way in:
 * JSON.parse rounds a number above 2^53 before any schema runs, and a schema that also offers
 * `number` invites the client to send the id as one.
 */
import { z } from 'zod';

const PRECISION =
  'send the id as a decimal string such as "18446744073709551615": a JSON number loses precision above 2^53 (9007199254740991) and then matches the wrong row or none';

// The `error` function only changes the message for a number; the advertised JSON Schema stays
// type "string" (z.preprocess would make the input schema unrepresentable).
export const decimalIdArg = z
  .string({ error: (iss) => (typeof iss.input === 'number' || typeof iss.input === 'bigint' ? PRECISION : undefined) })
  .trim()
  .regex(/^\d+$/, PRECISION);
