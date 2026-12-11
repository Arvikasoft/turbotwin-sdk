import { stdbLogger } from './logger.ts';

export const V2_WS_PROTOCOL = 'v2.bsatn.spacetimedb';
export const V3_WS_PROTOCOL = 'v3.bsatn.spacetimedb';
export const PREFERRED_WS_PROTOCOLS = [V3_WS_PROTOCOL, V2_WS_PROTOCOL] as const;

// TurboTwin: replay connections use their own subprotocols. Every message is
// wrapped in the `TtClientMessage` / `TtServerMessage` envelope
// (`Std` = tag 0, `Replay` = tag 1); framing matches v2 / v3.
export const TT_V2_WS_PROTOCOL = 'v2.bsatn.turbotwin';
export const TT_V3_WS_PROTOCOL = 'v3.bsatn.turbotwin';
export const TURBOTWIN_WS_PROTOCOLS = [
  TT_V3_WS_PROTOCOL,
  TT_V2_WS_PROTOCOL,
] as const;

export type NegotiatedWsProtocol =
  | typeof V2_WS_PROTOCOL
  | typeof V3_WS_PROTOCOL
  | typeof TT_V2_WS_PROTOCOL
  | typeof TT_V3_WS_PROTOCOL;

/** v3 framing: one websocket payload may hold several messages. */
export function isV3Framing(protocol: NegotiatedWsProtocol): boolean {
  return protocol === V3_WS_PROTOCOL || protocol === TT_V3_WS_PROTOCOL;
}

export function normalizeWsProtocol(protocol: string): NegotiatedWsProtocol {
  if (
    protocol === V3_WS_PROTOCOL ||
    protocol === TT_V3_WS_PROTOCOL ||
    protocol === TT_V2_WS_PROTOCOL
  ) {
    return protocol;
  }
  // We treat an empty negotiated subprotocol as legacy v2 for compatibility.
  if (protocol === '' || protocol === V2_WS_PROTOCOL) {
    return V2_WS_PROTOCOL;
  }

  stdbLogger(
    'warn',
    `Unexpected websocket subprotocol "${protocol}", falling back to ${V2_WS_PROTOCOL}.`
  );
  return V2_WS_PROTOCOL;
}
