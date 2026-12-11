/**
 * PostMessage protocol between this host and the bevy-client WASM guest.
 *
 * The canonical types live in the SDK so every host shares one contract; this
 * file re-exports them so the package's own imports stay local.
 */
export * from '@turbotwin/sdk/viewer-protocol';
