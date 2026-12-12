# Feedback and Bug Reports

Use **Feedback** in the web client to report a bug, ask a question or
request a feature. Your organization receives the report along with
[technical details](#what-is-attached-automatically) that help reproduce the problem.

## Sending a report

1. Open **Feedback** in the header and choose **New**.
2. Under **Kind**, choose **Bug**, **Feature**, **Question** or **Feedback**.
3. Fill in both **Summary** and **Description**. For a bug, describe what you did, what you expected and what happened.
4. Review the [attachments](#attachments), then choose **Submit**.

The report opens so you can follow its status and comments. Return to
**Feedback** for recent reports or choose **View all**. The tooltip
**Feedback: N new** tells you how many reports have updates.

## Attachments

!!! warning "Check for sensitive data before submitting"
    Anyone who can view the report or a linked GitHub issue can see its
    attachments. The session log is on by default.

| Option | What it shares |
|---|---|
| **Attach images** | Up to five PNG, JPEG, WebP or GIF files per report, up to 15 MB each. Use this to show a specific menu or a window on another screen. |
| **Also capture a screenshot of this tab** | One frame of the tab. Off by default. Your browser asks for permission when you submit. |
| **Include session log** | Recent console output and the pages you visited during this session. Turn it off to leave out the log. |

## Report through chat

Ask Turbot to “report this bug” or “file a feature request.” Review the
draft, then choose **Confirm** to submit it under your name without
attachments, or **Cancel** to discard it. Confirmed reports appear in
**My Reports**.

To add a screenshot to a report you've already filed, give Claude Code
with the TurboTwin plugin the file path and ask it to attach the image.
`attach_bug_report_image` verifies the image content and reports the file
name and size. The same upload limits apply.

## What is attached automatically

The web client includes these details with your report.

- Your name and the email address you sign in with, so that the people
  who triage reports can reach you
- Your organization, and the project name and ID when you report from
  inside a project
- The web client build and the page you were on
- Your browser, screen size, CPU count, device memory and graphics
  adapter
- The connection state of each project module (connected, disconnected,
  or failed, and how long ago)

## Reports linked to GitHub

Your organization may link reports to GitHub issues. The issue gets the
report's summary, description and the names of its attachments, plus the
**Build** and **Page** rows. The page is a path only (no server address),
and email addresses and user names in file paths are masked. Everything
else, including who reported it, the organization and project, and the
system details, stays in TurboTwin.

## Bug reports from your own app (for app developers)

Reports from your app go to the reporter's organization. Its administrators
can review them on the **Feedback** page.

Use `@turbotwin/sdk/bug-report` to add context and mask sensitive text.
This example records a match ID and move number and masks email addresses.

```ts
import {
  installSessionLog, setReportContext, setReportRedactor, redactReportText, buildSystemInfoText,
} from '@turbotwin/sdk/bug-report';

installSessionLog({ appName: 'My app', build: APP_VERSION });
setReportContext('Match', () => matchId);           // read when the report is built
setReportContext('Move', () => (moveNo === undefined ? undefined : String(moveNo))); // undefined or '' adds no line
setReportRedactor('emails', (t) => t.replace(/[^\s@]+@[^\s@]+/g, '<email>'));

await conn.reducers.submitBugReport({
  kind: { tag: 'Bug' },
  summary: redactReportText(summary),
  description: redactReportText(description),
  systemInfo: buildSystemInfoText(),                // built-in lines, then Match and Move, redacted
  // ...the remaining fields
});
```

- TurboTwin uses the email from sign-in and ignores `reporterEmail`. Set `reporterDisplayName` to the person's name. Email addresses are invalid in that field.
- Custom context stays in TurboTwin. Of the system details, only **Build** and **Page** reach a linked GitHub issue. `setReportContext` throws for reserved names such as `Build` and `URL`.
- Each value occupies one line. Newlines become spaces and values stop at 2,000 characters. Reuse a name to replace its value or pass `null` to remove it.
- Redaction runs automatically on the session log and system details. Call `redactReportText` on the summary and description yourself.
- If a provider throws, the report includes `<context provider failed: …>`. If a redactor throws, the entire affected text becomes `[redaction failed: <name>]`.

## Related

- [Getting Access](../getting-access.md)
