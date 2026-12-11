import { afterEach, describe, expect, test, vi } from 'vitest';
import {
  BinaryWriter,
  ConnectionId,
  DbConnectionBuilder,
  DbConnectionImpl,
  reducers,
  schema,
  t,
  table,
  type DbConnectionConfig,
} from '../src';
import WebsocketTestAdapter from '../src/sdk/websocket_test_adapter';
import {
  ReplayServerMessage,
  ServerMessage,
  TableUpdateRows,
  TtServerMessage,
  type RowSizeHint,
} from '../src/sdk/client_api/types';
import { anIdentity } from './utils';

// The bindings of this client predate a column the module appended: the
// server sends `item` rows as `{a, b, extra: Option<Vec<String>>}` and
// `fixed` rows as `{a, extra: u32}`. Each row must still decode from its own
// slice, and the bytes past the known columns are ignored.
const tablesSchema = schema({
  item: table({ name: 'item', public: true }, { a: t.u32(), b: t.string() }),
  fixed: table({ name: 'fixed', public: true }, { a: t.u32() }),
});

const REMOTE_MODULE = {
  versionInfo: { cliVersion: '2.6.0' as const },
  tables: tablesSchema.schemaType.tables,
  reducers: reducers().reducersType.reducers,
  procedures: [],
};

class TestConnection extends DbConnectionImpl<typeof REMOTE_MODULE> {
  static builder = (): DbConnectionBuilder<TestConnection> =>
    new DbConnectionBuilder(
      REMOTE_MODULE,
      (config: DbConnectionConfig<typeof REMOTE_MODULE>) =>
        new TestConnection(config)
    );
}

async function connect(replay = false) {
  const wsAdapter = new WebsocketTestAdapter();
  let disconnectError: Error | undefined;
  const client = TestConnection.builder()
    .withUri('ws://127.0.0.1:1234')
    .withDatabaseName('db')
    .withWSFn(wsAdapter.openWebSocket)
    .withReplay(replay)
    .onDisconnect((_ctx, err) => {
      disconnectError = err;
    })
    .build();
  await client['wsPromise'];
  wsAdapter.acceptConnection();
  if (!replay) {
    wsAdapter.sendToClient(
      ServerMessage.InitialConnection({
        identity: anIdentity,
        token: 'a-token',
        connectionId: ConnectionId.random(),
      })
    );
  }
  return { client, wsAdapter, disconnectError: () => disconnectError };
}

const tick = () => new Promise(r => setTimeout(r, 0));

type Row = { ts?: bigint; bytes: Uint8Array };

// `{a, b}` plus the appended `Option<Vec<String>>`, optionally after an
// i64 `__system_time__` prefix.
function itemRow(a: number, b: string, extra?: string[], ts?: bigint): Row {
  const w = new BinaryWriter(64);
  w.writeU32(a);
  w.writeString(b);
  if (extra) {
    w.writeU8(0); // Some
    w.writeU32(extra.length);
    for (const s of extra) w.writeString(s);
  } else {
    w.writeU8(1); // None
  }
  return { ts, bytes: w.getBuffer().slice() };
}

function rowList(rows: Row[], fixed?: number) {
  const w = new BinaryWriter(256);
  const offsets: bigint[] = [];
  for (const r of rows) {
    offsets.push(BigInt(w.offset));
    if (r.ts !== undefined) w.writeI64(r.ts);
    w.writeBytes(r.bytes);
  }
  const sizeHint: RowSizeHint =
    fixed !== undefined
      ? { tag: 'FixedSize', value: fixed }
      : { tag: 'RowOffsets', value: offsets };
  return { sizeHint, rowsData: w.getBuffer().slice() };
}

const emptyList = () => ({
  sizeHint: { tag: 'RowOffsets', value: [] } as RowSizeHint,
  rowsData: new Uint8Array(),
});

function transactionUpdate(
  tableName: string,
  inserts: ReturnType<typeof rowList>
) {
  return ServerMessage.TransactionUpdate({
    querySets: [
      {
        querySetId: { id: 0 },
        tables: [
          {
            tableName,
            rows: [
              TableUpdateRows.PersistentTable({
                inserts,
                deletes: emptyList(),
              }),
            ],
          },
        ],
      },
    ],
  });
}

function trailingWarnings(spy: ReturnType<typeof vi.spyOn>): number {
  return spy.mock.calls.filter(c =>
    String(c[0]).includes('past the known columns')
  ).length;
}

afterEach(() => vi.restoreAllMocks());

describe('row lists with a column appended after the bindings', () => {
  test('RowOffsets: every row decodes, and the drift warns once per table', async () => {
    const log = vi.spyOn(console, 'log');
    const { client, wsAdapter } = await connect();
    const seen: Array<[number, string]> = [];
    client.db.item.onInsert((_ctx, row) => seen.push([row.a, row.b]));

    wsAdapter.sendToClient(
      transactionUpdate(
        'item',
        rowList([itemRow(1, 'first', ['x', 'y']), itemRow(2, 'second')])
      )
    );
    wsAdapter.sendToClient(
      transactionUpdate('item', rowList([itemRow(3, 'third', ['z'])]))
    );
    await tick();

    expect(seen).toEqual([
      [1, 'first'],
      [2, 'second'],
      [3, 'third'],
    ]);
    expect(wsAdapter.closed).toBe(false);
    expect(trailingWarnings(log)).toBe(1);
  });

  test('FixedSize: the server row size wins over the binding size', async () => {
    const { client, wsAdapter } = await connect();
    const seen: number[] = [];
    client.db.fixed.onInsert((_ctx, row) => seen.push(row.a));

    const row = (a: number) => {
      const w = new BinaryWriter(8);
      w.writeU32(a);
      w.writeU32(0xdead); // the appended u32
      return { bytes: w.getBuffer().slice() };
    };
    wsAdapter.sendToClient(
      transactionUpdate('fixed', rowList([row(7), row(8), row(9)], 8))
    );
    await tick();

    expect(seen).toEqual([7, 8, 9]);
    expect(wsAdapter.closed).toBe(false);
  });

  test('two rows that differ only in the appended column keep their own row ids', async () => {
    const { client, wsAdapter } = await connect();
    wsAdapter.sendToClient(
      transactionUpdate(
        'item',
        rowList([itemRow(1, 'same', ['x']), itemRow(1, 'same', ['y'])])
      )
    );
    await tick();
    expect(client.db.item.count()).toBe(2n);
  });

  test('a replay row list decodes past the appended column', async () => {
    const { client, wsAdapter } = await connect(true);
    const started = client.replay.start({ fromMicros: 1 });
    await Promise.resolve();
    const sent = wsAdapter.outgoingMessages.at(-1);
    if (sent?.tag !== 'StartReplayPrecise') {
      throw new Error('No StartReplayPrecise message sent');
    }
    wsAdapter.sendReplayToClient(
      TtServerMessage.Replay(
        ReplayServerMessage.ReplayStarted({
          requestId: sent.value.requestId,
          fromMicros: 1n,
          speed: 1,
          forward: true,
        })
      ) as TtServerMessage & { tag: 'Replay' }
    );
    await started;

    const seen: Array<[number, string, bigint | undefined]> = [];
    client.db.item.onInsert((ctx, row) =>
      seen.push([row.a, row.b, ctx.replayTimestamp?.microsSinceUnixEpoch])
    );
    wsAdapter.sendReplayToClient(
      TtServerMessage.Replay(
        ReplayServerMessage.ReplayTimestampedUpdate({
          tables: [
            {
              tableName: 'item',
              inserts: rowList([
                itemRow(1, 'first', ['x'], 100n),
                itemRow(2, 'second', undefined, 200n),
              ]),
              deletes: emptyList(),
            },
          ],
        })
      ) as TtServerMessage & { tag: 'Replay' }
    );
    await tick();

    expect(seen).toEqual([
      [1, 'first', 100n],
      [2, 'second', 200n],
    ]);
    expect(wsAdapter.closed).toBe(false);
  });

  test.each([false, true])(
    'a OneOffQuery result decodes past the appended column (temporal=%s)',
    async temporal => {
      const { client, wsAdapter } = await connect();
      const pending = temporal
        ? client.sqlTemporal('SELECT * FROM item ALL')
        : client.sql('SELECT * FROM item');
      await tick();
      const sent = wsAdapter.outgoingMessages.at(-1);
      if (sent?.tag !== 'OneOffQuery') throw new Error('No OneOffQuery sent');
      const ts = temporal ? 100n : undefined;
      wsAdapter.sendToClient(
        ServerMessage.OneOffQueryResult({
          requestId: sent.value.requestId,
          result: {
            ok: {
              tables: [
                {
                  table: 'item',
                  rows: rowList([
                    itemRow(1, 'first', ['x'], ts),
                    itemRow(2, 'second', undefined, ts),
                  ]),
                },
              ],
            },
          } as any,
        })
      );
      const result = await pending;
      const rows = result.tables[0].rows as Array<Record<string, unknown>>;
      expect(rows.map(r => [r.a, r.b])).toEqual([
        [1, 'first'],
        [2, 'second'],
      ]);
      if (temporal) {
        expect(
          rows.map(r => (r.__system_time__ as any).microsSinceUnixEpoch)
        ).toEqual([100n, 100n]);
      }
    }
  );

  test('a row shorter than the known columns still disconnects', async () => {
    const { wsAdapter, disconnectError } = await connect();
    const w = new BinaryWriter(8);
    w.writeU32(1); // `a` only: `b` is missing
    const short = { bytes: w.getBuffer().slice() };
    wsAdapter.sendToClient(
      transactionUpdate('item', rowList([short, itemRow(2, 'second')]))
    );
    await tick();
    expect(wsAdapter.closed).toBe(true);
    expect(disconnectError()?.message).toMatch(
      /Failed to decode a row of 'item'/
    );
  });
});
