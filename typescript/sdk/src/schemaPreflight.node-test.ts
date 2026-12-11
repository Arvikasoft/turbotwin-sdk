/**
 * Unit test for parseSchemaV10 — views must be folded into tablesByRef.
 *
 * Regression: the parser read only the `Tables` section, so every `my_*`/`org_*`
 * VIEW the bindings expect was absent from the live map and falsely reported
 * "missing on server" (views live in their own `Views` section). Shapes below
 * mirror a real `GET /v1/database/{db}/schema?version=10` response.
 * Run: `npm test`.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { parseSchemaV10 } from './schemaPreflight.js';

const doc = {
  sections: [
    { Typespace: { types: [{ Product: { elements: [] } }, { Product: { elements: [] } }] } },
    { Tables: [{ source_name: 'project', product_type_ref: 0 }] },
    {
      Views: [
        { source_name: 'my_projects', index: 0, return_type: { Array: { Ref: 1 } } },
        { source_name: 'my_project_users', index: 1, return_type: { Array: { Ref: 1 } } },
      ],
    },
    { ViewPrimaryKeys: [{ view_source_name: 'my_projects', columns: ['id'] }] },
  ],
};

test('parseSchemaV10 folds Views into tablesByRef (not just Tables)', () => {
  const { tablesByRef } = parseSchemaV10(doc);
  assert.equal(tablesByRef.get('project'), 0, 'table parsed');
  // The regression: these were missing → false "missing on server" for every view.
  assert.equal(tablesByRef.get('my_projects'), 1, 'view ref = return_type.Array.Ref');
  assert.equal(tablesByRef.get('my_project_users'), 1, 'view parsed');
  assert.equal(tablesByRef.size, 3, 'table + 2 views, no phantom entries');
});

test('parseSchemaV10 folds Option<T> single-row views (my_app_status & friends)', () => {
  // Shape from a live /schema?version=10 response (first seen on the multiplayer
  // module's since-dropped `my_settings`; launcher `my_app_status` is the same shape).
  // An `Option<T>` view, not `Array<T>` — reading only `return_type.Array.Ref`
  // dropped it, so the manifest seatbelt reported `missing on server=[...]`
  // against a module that was in sync (three lines above "subscriptions applied").
  const optionView = {
    sections: [
      { Typespace: { types: [{ Product: { elements: [] } }, { Product: { elements: [] } }] } },
      { Tables: [{ source_name: 'app_status', product_type_ref: 1 }] },
      {
        Views: [
          { source_name: 'my_commands', return_type: { Array: { Ref: 0 } } },
          {
            source_name: 'my_app_status',
            return_type: {
              Sum: {
                variants: [
                  { name: { some: 'some' }, algebraic_type: { Ref: 1 } },
                  { name: { some: 'none' }, algebraic_type: { Product: { elements: [] } } },
                ],
              },
            },
          },
        ],
      },
    ],
  };
  const { tablesByRef } = parseSchemaV10(optionView);
  assert.equal(tablesByRef.get('my_app_status'), 1, 'Option view ref = the `some` variant');
  // Same ref as its backing table — so skew comparison behaves identically to a table's.
  assert.equal(tablesByRef.get('my_app_status'), tablesByRef.get('app_status'));
  assert.equal(tablesByRef.get('my_commands'), 0, 'Array views still work');
});

test('parseSchemaV10 skips a view whose return type is neither Array nor Option', () => {
  // Unknown shape → omitted, not guessed at. It then reads as "missing on server",
  // which is the conservative direction for a shape we cannot interpret.
  const weird = {
    sections: [
      { Typespace: { types: [{ Product: { elements: [] } }] } },
      { Tables: [] },
      { Views: [{ source_name: 'my_mystery', return_type: { U32: [] } }] },
    ],
  };
  assert.equal(parseSchemaV10(weird).tablesByRef.size, 0);
});

test('parseSchemaV10 tolerates a missing Views section', () => {
  const noViews = { sections: [{ Typespace: { types: [] } }, { Tables: [{ source_name: 't', product_type_ref: 0 }] }] };
  const { tablesByRef } = parseSchemaV10(noViews);
  assert.equal(tablesByRef.size, 1);
});
