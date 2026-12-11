# Feedback and Bug Reports

Found a bug, missing a feature, or stuck on a question? Send a report
straight from the webclient. It reaches the people who triage reports for
your organization, together with the technical details they need to
reproduce the problem, so you don't have to collect them yourself.

## Sending a report

1. Click the **Feedback** button in the header. Its tooltip reads
   **Feedback**, or **Feedback: N new** when your reports have updates you
   haven't seen.
2. In the popover, click **New**. The **New report** dialog opens.
3. Pick a **Kind**: **Bug**, **Feature**, **Question** or **Feedback**.
4. Write a short **Summary** and a **Description** (what happened, and
   what you expected to happen). Both are required.
5. Add attachments if they help (see below), then click **Submit**.

After submitting you land on the report, where you can follow its status
and comments. The popover lists your recent reports, and **View all**
opens the full list.

You can also ask Turbot in chat ("report this bug", "file a feature
request"). It drafts the report and shows you the exact text with
**Confirm** and **Cancel**. Only when you click **Confirm** is the report
filed, as you, with no attachments. It then shows under **My Reports**
like any other.

From Claude Code with the TurboTwin plugin, ask Claude to attach a
screenshot to a report you filed and give it the file's path. The
`attach_bug_report_image` tool adds up to 5 images per report (PNG,
JPEG, WebP or GIF, up to 15 MB each), the same as **Attach images**. It
checks that the file really is an image, whatever its name, and tells
you the file name and size it attached.

## Attachments

- **Attach images**: add your own screenshots. This is usually the
  clearest option, since you can capture the exact window or menu, across
  screens.
- **Also capture a screenshot of this tab**: off by default. When you
  submit, your browser asks for permission to share the tab, and one frame
  of it is attached.
- **Include session log**: on by default. Attaches the webclient's recent
  console output and the pages you visited in this session.

!!! warning "Attachments can contain sensitive data"
    Images and logs can contain sensitive project data, and they are
    visible to anyone who can see the report, including anyone who can see
    a GitHub issue linked to it. Check what you attach.

## What is attached automatically

Every report carries some context so it can be reproduced without a round
of follow-up questions:

- Your name and the email address you sign in with, so that the people
  who triage reports can reach you
- Your organization, and the project name and ID when you report from
  inside a project
- The webclient build and the page you were on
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

The TypeScript SDK holds the bug-report bindings, so your own web app can
file reports. A report belongs to the reporter's organization: the
organization's admins see and triage it on the Feedback page, as for a
report sent from TurboTwin itself.

A web app that files reports through `@turbotwin/sdk/bug-report` can add
its own lines to the system details, and mask text before it is sent:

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

- The report takes the reporter's email address from their sign-in, so
  `reporterEmail` is ignored. Pass their name in `reporterDisplayName`; an
  email address is not accepted there.
- Your lines stay in TurboTwin. A linked GitHub issue gets only the
  **Build** and **Page** rows, and the built-in names (such as `Build`
  and `URL`) are reserved: `setReportContext` throws on them.
- Each line is one line: newlines in a value become spaces, and a long
  value is cut at 2000 characters. Setting a name again replaces it;
  passing `null` removes it.
- The session log and the system details are redacted for you. Pass the
  summary and the description through `redactReportText` yourself.
- A provider that throws is noted in the report as
  `<context provider failed: …>`, and the report still goes out. A
  redactor that throws replaces that whole text with
  `[redaction failed: <name>]`, so unredacted text is never sent.

## Related

- [Getting Access](../getting-access.md)
