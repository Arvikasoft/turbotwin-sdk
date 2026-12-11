/**
 * SATS-JSON positional args for the bug-report module's `submit_bug_report`,
 * for a caller that files over HTTP `/call` (an agent filing as the asking
 * user with their relayed token). Node-safe: the browser report dialog calls
 * the reducer through the generated bindings instead. The order is pinned to
 * the generated reducer by bug-report-args.node-test.ts; enum variants go over
 * `/call` in camelCase (`featureRequest`), as for `createAnnotationArgs`.
 */
export type BugReportKind = 'Bug' | 'FeatureRequest' | 'Question' | 'Feedback';

export interface BugReportDraft {
  kind: BugReportKind;
  summary: string;
  description: string;
}

/** Who files it and from where. The module takes the email, the org and the platform account from the token, never from these. */
export interface BugReportContext {
  systemInfo: string;
  displayName: string;
  email: string;
  orgName: string;
  projectName: string;
  projectId: string;
}

export function submitBugReportArgs(r: BugReportDraft, ctx: BugReportContext): unknown[] {
  return [
    { [r.kind[0].toLowerCase() + r.kind.slice(1)]: [] }, // kind
    r.summary,
    r.description,
    ctx.systemInfo,
    false, // includeScreenshot
    false, // includeLog
    ctx.displayName,
    ctx.email,
    ctx.orgName,
    ctx.projectName,
    ctx.projectId,
  ];
}
