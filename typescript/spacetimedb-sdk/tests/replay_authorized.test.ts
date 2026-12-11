import { describe, expect, test } from 'vitest';
import {
  BinaryReader,
  BinaryWriter,
  DbConnectionBuilder,
  DbConnectionImpl,
  procedureSchema,
  procedures,
  reducers,
  schema,
  t,
  table,
  type DbConnectionConfig,
} from '../src';
import WebsocketTestAdapter from '../src/sdk/websocket_test_adapter';
import {
  ReplayServerMessage,
  TtServerMessage,
} from '../src/sdk/client_api/types';

// A minimal remote module with one procedure whose declared return type is the
// well-known `Spacetimedb::ReplayGrant` shape and one procedure that returns
// something else — exactly what the generated `index.ts` of a module using
// replay-authorizing procedures produces.
const tablesSchema = schema({
  reading: table({ name: 'reading', public: true }, { value: t.i64() }),
});

const reducersSchema = reducers();

const proceduresSchema = procedures(
  procedureSchema(
    'grant_reading_replay',
    { tsMinMicros: t.i64(), tsMaxMicros: t.i64() },
    t.object('ReplayGrant', {
      table: t.string(),
      tsMinMicros: t.i64(),
      tsMaxMicros: t.i64(),
    })
  ),
  procedureSchema('not_a_grant', { minRows: t.u32() }, t.u32())
);

const REMOTE_MODULE = {
  versionInfo: {
    cliVersion: '2.6.0' as const,
  },
  tables: tablesSchema.schemaType.tables,
  reducers: reducersSchema.reducersType.reducers,
  ...proceduresSchema,
};

class TestConnection extends DbConnectionImpl<typeof REMOTE_MODULE> {
  static builder = (): DbConnectionBuilder<TestConnection> =>
    new DbConnectionBuilder(
      REMOTE_MODULE,
      (config: DbConnectionConfig<typeof REMOTE_MODULE>) =>
        new TestConnection(config)
    );
}

async function connect(replay = true): Promise<{
  client: TestConnection;
  wsAdapter: WebsocketTestAdapter;
}> {
  const wsAdapter = new WebsocketTestAdapter();
  const client = TestConnection.builder()
    .withUri('ws://127.0.0.1:1234')
    .withDatabaseName('db')
    .withWSFn(wsAdapter.openWebSocket)
    .withReplay(replay)
    .build();
  await client['wsPromise'];
  wsAdapter.acceptConnection();
  return { client, wsAdapter };
}

describe('startReplayAuthorized', () => {
  test('sends StartReplayPrecise with the procedure name and BSATN args', async () => {
    const { client, wsAdapter } = await connect();

    void client.startReplayAuthorized(
      'grantReadingReplay',
      { tsMinMicros: 5n, tsMaxMicros: 99n },
      { fromMicros: 42, speed: 0 }
    );
    await Promise.resolve();

    const message = wsAdapter.outgoingMessages.find(
      m => m.tag === 'StartReplayPrecise'
    );
    if (message?.tag !== 'StartReplayPrecise') {
      throw new Error('No StartReplayPrecise message sent');
    }
    expect(message.value.fromMicros).toEqual(42n);
    expect(message.value.procedure).toBeDefined();
    expect(message.value.procedure!.procedure).toEqual('grant_reading_replay');
    const args = new BinaryReader(message.value.procedure!.args);
    expect(args.readI64()).toEqual(5n);
    expect(args.readI64()).toEqual(99n);
  });

  test('throws on an accessor name the module def does not know', async () => {
    const { client } = await connect();
    expect(() =>
      (client as any).startReplayAuthorized(
        'noSuchProcedure',
        {},
        { fromMicros: 0 }
      )
    ).toThrow(/No procedure with accessor name/);
  });

  test('rejects non-ReplayGrant procedures and bad params at the type level', async () => {
    const { client } = await connect();
    void client.replay; // keep `client` used even if the assertions compile away

    const nonGrant = () =>
      client.startReplayAuthorized(
        // @ts-expect-error not_a_grant's declared return type is not ReplayGrant-shaped
        'notAGrant',
        { minRows: 3 },
        { fromMicros: 0 }
      );
    const badParams = () =>
      client.startReplayAuthorized(
        'grantReadingReplay',
        // @ts-expect-error params must match the procedure's schema
        { tsMinMicros: 'not a bigint', tsMaxMicros: 99n },
        { fromMicros: 0 }
      );
    void nonGrant;
    void badParams;
  });
});

// TurboTwin: replay runs on its own subprotocol, outside upstream's v2 tags.
describe('replay subprotocol', () => {
  test('replay connections negotiate v3.bsatn.turbotwin and send Replay-tagged envelopes', async () => {
    const { client, wsAdapter } = await connect();
    expect(wsAdapter.protocol).toEqual('v3.bsatn.turbotwin');

    const started = client.replay.start({ fromMicros: 7, speed: 1 });
    await Promise.resolve();
    const raw = wsAdapter.messageQueue.at(-1)!;
    expect(raw[0]).toEqual(1); // TtClientMessage::Replay
    expect(raw[1]).toEqual(6); // ReplayClientMessage::StartReplayPrecise
    const sent = wsAdapter.outgoingMessages.at(-1);
    if (sent?.tag !== 'StartReplayPrecise') {
      throw new Error('No StartReplayPrecise message sent');
    }

    wsAdapter.sendReplayToClient(
      TtServerMessage.Replay(
        ReplayServerMessage.ReplayStarted({
          requestId: sent.value.requestId,
          fromMicros: 7n,
          speed: 1,
          forward: true,
        })
      ) as TtServerMessage & { tag: 'Replay' }
    );
    await started;
    expect(client.replay.status).toEqual('replaying');
  });

  test('live connections stay on upstream subprotocols and refuse replay', async () => {
    const { client, wsAdapter } = await connect(false);
    expect(wsAdapter.protocol).toEqual('v3.bsatn.spacetimedb');
    await expect(client.replay.setSpeed(2)).rejects.toThrow(/withReplay/);
    // A start that never left the client does not strand the status at 'connecting'.
    await expect(client.replay.start({ fromMicros: 1 })).rejects.toThrow(
      /withReplay/
    );
    expect(client.replay.status).toEqual('idle');
  });

  test('ReplayTimestampedUpdate rows reach onInsert with their own timestamps', async () => {
    const { client, wsAdapter } = await connect();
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

    const seen: Array<[bigint, bigint | undefined]> = [];
    client.db.reading.onInsert((ctx, row) => {
      seen.push([row.value, ctx.replayTimestamp?.microsSinceUnixEpoch]);
    });

    // Two rows, `[i64 LE __system_time__][i64 value]` each.
    const w = new BinaryWriter(32);
    w.writeI64(100n);
    w.writeI64(5n);
    w.writeI64(200n);
    w.writeI64(6n);
    wsAdapter.sendReplayToClient(
      TtServerMessage.Replay(
        ReplayServerMessage.ReplayTimestampedUpdate({
          tables: [
            {
              tableName: 'reading',
              inserts: {
                sizeHint: { tag: 'FixedSize', value: 16 },
                rowsData: w.getBuffer(),
              },
              deletes: {
                sizeHint: { tag: 'RowOffsets', value: [] },
                rowsData: new Uint8Array(),
              },
            },
          ],
        })
      ) as TtServerMessage & { tag: 'Replay' }
    );
    await new Promise(r => setTimeout(r, 0));
    expect(seen).toEqual([
      [5n, 100n],
      [6n, 200n],
    ]);
  });
  test('an undecodable envelope disconnects with a reason instead of skipping the payload', async () => {
    const wsAdapter = new WebsocketTestAdapter();
    let disconnectError: Error | undefined;
    const client = TestConnection.builder()
      .withUri('ws://127.0.0.1:1234')
      .withDatabaseName('db')
      .withWSFn(wsAdapter.openWebSocket)
      .withReplay(true)
      .onDisconnect((_ctx, err) => {
        disconnectError = err;
      })
      .build();
    await client['wsPromise'];
    wsAdapter.acceptConnection();

    // TtServerMessage::Replay with a ReplayServerMessage tag this SDK does not know.
    wsAdapter.sendRawToClient(new Uint8Array([1, 250]));
    await new Promise(r => setTimeout(r, 0));
    expect(wsAdapter.closed).toBe(true);
    expect(disconnectError?.message).toMatch(/newer replay protocol/);
  });
});
