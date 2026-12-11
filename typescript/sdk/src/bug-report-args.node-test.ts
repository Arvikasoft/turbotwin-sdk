/**
 * `submitBugReportArgs`: the positional array HTTP `/call` sends to the
 * bug-report module's `submit_bug_report`. A reordered or inserted reducer
 * param shifts every value, so the order is pinned to the generated binding.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { submitBugReportArgs } from './tool-handlers/bug-report-args';
import submitBugReportReducer from './generated/bugReport/submit_bug_report_reducer';

const ctx = {
  systemInfo: 'App: Turbot chat\nURL: /project/1/twins',
  displayName: 'Ada',
  email: 'ada@example.com',
  orgName: 'iss-demo',
  projectName: 'demo-project',
  projectId: '1',
};

test('exact positional array, camelCase kind, no attachments', () => {
  assert.deepEqual(submitBugReportArgs({ kind: 'FeatureRequest', summary: 's', description: 'd' }, ctx), [
    { featureRequest: [] },
    's',
    'd',
    'App: Turbot chat\nURL: /project/1/twins',
    false,
    false,
    'Ada',
    'ada@example.com',
    'iss-demo',
    'demo-project',
    '1',
  ]);
  assert.deepEqual(submitBugReportArgs({ kind: 'Bug', summary: 's', description: 'd' }, ctx)[0], { bug: [] });
});

test('slot order matches the generated submit_bug_report reducer', () => {
  assert.deepEqual(Object.keys(submitBugReportReducer), [
    'kind',
    'summary',
    'description',
    'systemInfo',
    'includeScreenshot',
    'includeLog',
    'reporterDisplayName',
    'reporterEmail',
    'reporterOrgName',
    'reporterProjectName',
    'reporterProjectId',
  ]);
  assert.equal(
    submitBugReportArgs({ kind: 'Bug', summary: 's', description: 'd' }, ctx).length,
    Object.keys(submitBugReportReducer).length,
  );
});
