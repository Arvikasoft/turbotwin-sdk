import type { ParamsObj } from '../lib/reducers.ts';
import type {
  Infer,
  InferTypeOfParams,
  TypeBuilder,
} from '../lib/type_builders.ts';
import type { CamelCase, NestAccessors } from '../lib/type_util.ts';
import { coerceParams, toCamelCase, type CoerceParams } from '../lib/util.ts';
import type { UntypedRemoteModule } from './spacetime_module.ts';

// Utility: detect 'any'
type IfAny<T, Y, N> = 0 extends 1 & T ? Y : N;

// Loose shape that allows all three families even when key names are unknown.
type ProceduresViewLoose = { readonly [k: string]: any };

export type ProceduresView<RemoteModule> = IfAny<
  RemoteModule,
  ProceduresViewLoose,
  RemoteModule extends UntypedRemoteModule
    ? NestAccessors<{
        [K in RemoteModule['procedures'][number] as K['accessorName']]: (
          params: InferTypeOfParams<K['params']>
        ) => Promise<Infer<K['returnType']>>;
      }>
    : never
>;

/**
 * The client-side shape of the well-known `Spacetimedb::ReplayGrant` type: one
 * table plus an inclusive time window, as returned by a replay-authorizing
 * procedure.
 */
type ReplayGrantShape = {
  table: string;
  tsMinMicros: bigint;
  tsMaxMicros: bigint;
};

/**
 * The parameters of the module's procedures whose declared return type is the
 * well-known `Spacetimedb::ReplayGrant`, keyed by procedure accessor name —
 * the procedures usable as replay-session authorization via
 * `DbConnectionImpl.startReplayAuthorized`.
 *
 * The filter is structural at the type level only; the host verifies the
 * declared return type by qualified name AND structure at session start and
 * fails closed, so a same-shaped impostor type-checks here but is denied there.
 */
export type ReplayGrantProcedures<RemoteModule> = IfAny<
  RemoteModule,
  { [k: string]: any },
  RemoteModule extends UntypedRemoteModule
    ? {
        [K in RemoteModule['procedures'][number] as Infer<
          K['returnType']
        > extends ReplayGrantShape
          ? K['accessorName']
          : never]: InferTypeOfParams<K['params']>;
      }
    : never
>;

export type UntypedProcedureDef = {
  name: string;
  accessorName: string;
  params: CoerceParams<ParamsObj>;
  returnType: TypeBuilder<any, any>;
};

export type UntypedProceduresDef = {
  procedures: readonly UntypedProcedureDef[];
};

export function procedures<const H extends readonly UntypedProcedureDef[]>(
  ...handles: H
): { procedures: H };

export function procedures<const H extends readonly UntypedProcedureDef[]>(
  handles: H
): { procedures: H };

export function procedures<const H extends readonly UntypedProcedureDef[]>(
  ...args: [H] | H
): { procedures: H } {
  const procedures = (
    args.length === 1 && Array.isArray(args[0]) ? args[0] : args
  ) as H;
  return { procedures };
}

type ProcedureDef<
  Name extends string,
  Params extends ParamsObj,
  ReturnType extends TypeBuilder<any, any>,
  AccessorName extends string = CamelCase<Name>,
> = {
  name: Name;
  accessorName: AccessorName;
  params: CoerceParams<Params>;
  returnType: ReturnType;
};

export function procedureSchema<
  ProcedureName extends string,
  Params extends ParamsObj,
  ReturnType extends TypeBuilder<any, any>,
  AccessorName extends string = CamelCase<ProcedureName>,
>(
  name: ProcedureName,
  params: Params,
  returnType: ReturnType,
  accessorName?: AccessorName
): ProcedureDef<ProcedureName, Params, ReturnType, AccessorName> {
  return {
    name,
    accessorName: accessorName ?? (toCamelCase(name) as AccessorName),
    params: coerceParams(params),
    returnType,
  };
}
