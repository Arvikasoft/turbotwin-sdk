import BinaryReader from '../lib/binary_reader.ts';
import BinaryWriter from '../lib/binary_writer.ts';
import { ClientMessage, ServerMessage } from './client_api/types.ts';
import type {
  WebSocketAdapter,
  WebSocketArgs,
  WebSocketFactory,
} from './ws.ts';
import {
  PREFERRED_WS_PROTOCOLS,
  V3_WS_PROTOCOL,
} from './websocket_protocols.ts';
import {
  decodeClientMessagesV3,
  encodeServerMessagesV3,
} from './websocket_v3_frames.ts';

// fork: kept apart from upstream's imports so upstream edits merge cleanly
import {
  ReplayClientMessage,
  TtClientMessage,
  TtServerMessage,
} from './client_api/types.ts';
import {
  TT_V2_WS_PROTOCOL,
  TT_V3_WS_PROTOCOL,
  TURBOTWIN_WS_PROTOCOLS,
} from './websocket_protocols.ts';

class WebsocketTestAdapter implements WebSocketAdapter {
  protocol: string = '';

  /** The arguments the connection passed to `openWebSocket`, for assertions. */
  connectArgs?: WebSocketArgs;

  // WebSocket.CLOSED (3) / WebSocket.OPEN (1). Uses literals rather than the
  // `WebSocket` global, which is not defined when these tests run under Node.
  get readyState(): number {
    return this.closed ? 3 : 1;
  }

  messageQueue: Uint8Array<ArrayBuffer>[];
  /** TurboTwin: on a replay connection, envelopes are unwrapped (`Std` and `Replay` tags do not overlap). */
  outgoingMessages: (ClientMessage | ReplayClientMessage)[];
  closed: boolean;
  supportedProtocols: string[];

  #onclose: (ev: CloseEvent) => void = () => {};
  #onopen: () => void = () => {};
  #onmessage: (msg: { data: Uint8Array }) => void = () => {};
  #onerror: (msg: ErrorEvent) => void = () => {};

  constructor() {
    this.messageQueue = [];
    this.outgoingMessages = [];
    this.closed = false;
    this.supportedProtocols = [
      ...TURBOTWIN_WS_PROTOCOLS,
      ...PREFERRED_WS_PROTOCOLS,
    ];
  }

  set onclose(handler: (ev: CloseEvent) => void) {
    this.#onclose = handler;
  }

  set onopen(handler: () => void) {
    this.#onopen = handler;
  }

  set onmessage(handler: (msg: { data: Uint8Array }) => void) {
    this.#onmessage = handler;
  }

  set onerror(handler: (msg: ErrorEvent) => void) {
    this.#onerror = handler;
  }

  error(error: Error): void {
    this.#onerror(
      Object.assign(new Event('error'), {
        error,
        message: error.message,
        filename: '',
        lineno: 0,
        colno: 0,
      })
    );
  }

  send(message: Uint8Array<ArrayBuffer>): void {
    const rawMessage = message.slice();
    if (this.#isTurbotwin()) {
      const reader = new BinaryReader(rawMessage);
      do {
        this.outgoingMessages.push(TtClientMessage.deserialize(reader).value);
      } while (reader.remaining > 0);
      this.messageQueue.push(rawMessage);
      return;
    }
    const outgoingMessages =
      this.protocol === V3_WS_PROTOCOL
        ? decodeClientMessagesV3(rawMessage)
        : [rawMessage];

    for (const outgoingMessage of outgoingMessages) {
      this.outgoingMessages.push(
        ClientMessage.deserialize(new BinaryReader(outgoingMessage))
      );
    }
    this.messageQueue.push(rawMessage);
  }

  close(): void {
    this.serverClose(1000, 'normal closure', true);
  }

  /**
   * Simulate a close initiated by the server or the network, with an
   * arbitrary close code (e.g. an abnormal closure or an
   * application-specific code such as session-expired).
   */
  serverClose(
    code: number,
    reason: string = '',
    wasClean: boolean = false
  ): void {
    this.closed = true;
    this.#onclose(
      Object.assign(new Event('close'), { code, reason, wasClean })
    );
  }

  /**
   * Mark the socket as closed without delivering any event, simulating a
   * socket that died while the page was suspended (a "zombie" socket).
   */
  dieSilently(): void {
    this.closed = true;
  }

  acceptConnection(): void {
    this.#onopen();
  }

  #isTurbotwin(): boolean {
    return (
      this.protocol === TT_V2_WS_PROTOCOL || this.protocol === TT_V3_WS_PROTOCOL
    );
  }

  /** On a replay connection, `message` is wrapped as `TtServerMessage.Std`. */
  sendToClient(message: ServerMessage): void {
    this.#sendTtToClient(TtServerMessage.Std(message));
  }

  /** TurboTwin: a replay event (envelope tag 1). Replay connections only. */
  sendReplayToClient(message: TtServerMessage & { tag: 'Replay' }): void {
    this.#sendTtToClient(message);
  }

  #sendTtToClient(message: TtServerMessage): void {
    const writer = new BinaryWriter(1024);
    if (this.#isTurbotwin()) {
      TtServerMessage.serialize(writer, message);
    } else if (message.tag === 'Std') {
      ServerMessage.serialize(writer, message.value);
    } else {
      throw new Error('replay event on a non-replay test connection');
    }
    this.sendRawToClient(writer.getBuffer().slice());
  }

  /** Delivers already-encoded message bytes, framed for the negotiated protocol. */
  sendRawToClient(rawBytes: Uint8Array<ArrayBuffer>): void {
    const writer = new BinaryWriter(1024);
    // The brotli library's `compress` is somehow broken: it returns `null` for some inputs.
    // See https://github.com/foliojs/brotli.js/issues/36, which is closed but not actually fixed.
    // So we send the uncompressed data here, and in `spacetimedb.ts`,
    // if compression fails, we treat the raw message as having been uncompressed all along.
    // const data = compress(rawBytes);
    const outboundData =
      this.protocol === V3_WS_PROTOCOL || this.protocol === TT_V3_WS_PROTOCOL
        ? encodeServerMessagesV3(writer, [rawBytes]).slice()
        : rawBytes;
    this.#onmessage({ data: outboundData });
  }

  openWebSocket: WebSocketFactory = async args => {
    const negotiatedProtocol = args.wsProtocol.find(protocol =>
      this.supportedProtocols.includes(protocol)
    );
    if (!negotiatedProtocol) {
      throw new Error('No compatible websocket protocol');
    }
    this.protocol = negotiatedProtocol;
    this.connectArgs = args;
    return this;
  };
}

/**
 * A websocket factory that hands out a fresh {@link WebsocketTestAdapter} per
 * connection attempt and records them all. Used to test automatic
 * reconnection, where each attempt opens a new socket.
 */
export class WebsocketTestAdapterFactory {
  /** Every adapter created so far, in creation order. */
  sockets: WebsocketTestAdapter[] = [];
  /**
   * When set, the next `openWebSocket` calls reject with this error instead
   * of producing a socket (simulating an unreachable server or a failed
   * token exchange).
   */
  connectError?: Error;

  /** The most recently created adapter. */
  get current(): WebsocketTestAdapter {
    const socket = this.sockets[this.sockets.length - 1];
    if (!socket) {
      throw new Error('No websocket has been opened yet');
    }
    return socket;
  }

  openWebSocket: WebSocketFactory = async args => {
    if (this.connectError) {
      throw this.connectError;
    }
    const adapter = new WebsocketTestAdapter();
    await adapter.openWebSocket(args);
    this.sockets.push(adapter);
    return adapter;
  };
}

export default WebsocketTestAdapter;
