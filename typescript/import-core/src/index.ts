export {
  MappingSpecSchema,
  EntityMappingSchema,
  PropertyMappingSchema,
  RelationshipMappingSchema,
  EntityTargetSchema,
  DerivedColumnSchema,
  CollectMappingSchema,
  CoerceTypeSchema,
  ProvenanceSchema,
  coerceTypeForPrimitive,
} from './spec';
export type {
  MappingSpec,
  MappingSpecInput,
  EntityMapping,
  DerivedColumn,
  CollectMapping,
  PropertyMapping,
  RelationshipMapping,
  CoerceType,
  SourceKind,
  InferredType,
  ColumnProfile,
  SheetProfile,
  SourceProfile,
} from './spec';

export {
  mergeSources,
  parseSource,
  parseSourceAsync,
  registerSourceAdapter,
  sniffKind,
  sourceAdapters,
  XLSX_MAX_BYTES,
} from './adapters';
export type { ParsedSource, ParsedSheet, ParseSourceInput, SourceAdapter } from './adapters';
export {
  IFC_MAX_BYTES,
  IFC_PSET_ELEMENT_CAP,
  IFC_PSET_COLUMN_CAP,
  ifcSourceFromExtracted,
  ensureIfcHierarchy,
} from './ifc';
export type { ParseIfcOptions } from './ifc';
export { hierarchySourceFromExtracted, isMappableHierarchy } from './hierarchy';

export { parseGeoJson, geoJsonSourceFromValue, looksLikeGeoJsonRoot } from './geojson';

export { parseParquet, PARQUET_MAX_BYTES } from './parquet';

export { normalizeDtdlPnp, dtdlModelsFromNormalized } from './dtdl-pnp';
export type {
  NormalizedSchema,
  NormalizedProperty,
  NormalizedTelemetry,
  NormalizedComponent,
  NormalizedRelationship,
  NormalizedInterface,
  NormalizeDtdlPnpResult,
} from './dtdl-pnp';

export { profileSource, fingerprintSource } from './profile';
export type { ProfileOptions } from './profile';

export {
  transformSource,
  slugifyTwinId,
  coerceCell,
  numericCell,
  supportedUnitConversions,
  linkLossLines,
} from './transform';
export type {
  TransformResult,
  TransformCounts,
  TransformOptions,
  RowResult,
  SpecIssue,
  ValidationContext,
  ModelInfo,
  ModelPropertyAdd,
} from './transform';

export {
  COLLECTED_ROWS_MARKER,
  collectedRowsDigest,
  collectedSheetOf,
  isCollectedRowsDescription,
  parseCollectedRows,
} from './collected';
export type { CollectedRows } from './collected';

export { validateMapping, reportFromTransform, buildImportReportCsv, createdTwinIds } from './validate';
export type { ValidationReport } from './validate';

export { runCampaign, CampaignSchema, CampaignStepSchema, PostStepSchema } from './campaign';
export type {
  Campaign,
  CampaignInput,
  CampaignStep,
  CampaignCallbacks,
  CampaignResult,
  CampaignRunReceipt,
  CampaignStepResult,
  CampaignStepStatus,
  PostStep,
  RelationshipRef,
  RelinkResult,
  RunCampaignOptions,
} from './campaign';

export { applyTransform, boundedIdsJson, modelPropertyAdder, ROW_CONFIRM_THRESHOLD } from './apply';
export type { ApplyStage, ApplyProgress, ApplyCallbacks, ApplyOutcome } from './apply';

export {
  draftModelFromSheet,
  modelInfoFromDraft,
  modelInfosFromTables,
  propertyNameForColumn,
  dtdlSchemaForInferredType,
} from './draft';
export type { ModelTables } from './draft';
export type { DraftModelOptions } from './draft';
