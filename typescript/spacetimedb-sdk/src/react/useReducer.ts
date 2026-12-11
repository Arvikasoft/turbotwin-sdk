import { getByAccessorPath } from '../lib/accessor_path.ts';
import { useCallback, useEffect, useRef } from 'react';
import type { UntypedReducerDef } from '../sdk/reducers.ts';
import { useSpacetimeDB } from './useSpacetimeDB.ts';
import type { ParamsType } from '../sdk/index.ts';

// fork: kept apart from upstream's imports so upstream edits merge cleanly
import type { ConnectionState } from './connection_state.ts';

/**
 * React hook returning a reducer-call function.
 *
 * - `useReducer(reducerDef)` — reads from the nearest `<SpacetimeDBProvider>`.
 * - `useReducer(key, reducerDef)` — reads the connection labelled `key` from
 *   the nearest `<SpacetimeDBMultiProvider>`.
 *
 * Returns `(...args) => Promise<void>`. Calls made before the connection is
 * live are queued and flushed on `onApplied`.
 */
export function useReducer<ReducerDef extends UntypedReducerDef>(
  reducerDef: ReducerDef
): (...params: ParamsType<ReducerDef>) => Promise<void>;
export function useReducer<ReducerDef extends UntypedReducerDef>(
  key: string,
  reducerDef: ReducerDef
): (...params: ParamsType<ReducerDef>) => Promise<void>;
export function useReducer<ReducerDef extends UntypedReducerDef>(
  keyOrDef: string | ReducerDef,
  maybeDef?: ReducerDef
): (...params: ParamsType<ReducerDef>) => Promise<void> {
  const keyed = typeof keyOrDef === 'string';
  const key: string | undefined = keyed ? (keyOrDef as string) : undefined;
  const reducerDef: ReducerDef = keyed
    ? (maybeDef as ReducerDef)
    : (keyOrDef as ReducerDef);

  const connectionState: ConnectionState = useSpacetimeDB(key);
  return useReducerInternal<ReducerDef>(connectionState, reducerDef);
}

function useReducerInternal<ReducerDef extends UntypedReducerDef>(
  connectionState: ConnectionState,
  reducerDef: ReducerDef
): (...params: ParamsType<ReducerDef>) => Promise<void> {
  const { getConnection, isActive } = connectionState;
  const reducerName = reducerDef.accessorName;

  // Holds calls made before the connection exists
  const queueRef = useRef<
    {
      params: ParamsType<ReducerDef>;
      resolve: () => void;
      reject: (err: unknown) => void;
    }[]
  >([]);

  // Flush when we finally have a connection
  useEffect(() => {
    const conn = getConnection();
    if (!conn) {
      return;
    }
    const fn = getByAccessorPath(conn.reducers, reducerName) as (
      ...p: ParamsType<ReducerDef>
    ) => Promise<void>;
    if (queueRef.current.length) {
      const pending = queueRef.current.splice(0);
      for (const item of pending) {
        fn(...item.params).then(item.resolve, item.reject);
      }
    }
  }, [getConnection, reducerName, isActive]);

  return useCallback(
    (...params: ParamsType<ReducerDef>) => {
      const conn = getConnection();
      if (!conn) {
        return new Promise<void>((resolve, reject) => {
          queueRef.current.push({ params, resolve, reject });
        });
      }
      const fn = getByAccessorPath(conn.reducers, reducerName) as (
        ...p: ParamsType<ReducerDef>
      ) => Promise<void>;
      return fn(...params);
    },
    [getConnection, reducerName]
  );
}
